/*
 * Prototype: transparent ("layer") windows for the stateless V\OS app_server. See LayerWindow.h.
 */


#include <pthread.h>
#include <vector>
#include "LayerWindow.h"
#include "ServerBitmap.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <execinfo.h>
#include <signal.h>

#include <new>

#include "BitmapDrawingEngine.h"
#include "Decorator.h"
#include "DrawingEngine.h"
#include "Effects.h"
#include "ServerWindow.h"
#include "View.h"
#include <WindowPrivate.h>

#include "Desktop.h"


// A crash leaves nothing in the journal: say which signal and where.
static void
composite_crash_handler(int sig)
{
	static const char kHead[] = "[composite] app_server caught a fatal signal, backtrace:\n";
	write(2, kHead, sizeof(kHead) - 1);
	void* frames[48];
	const int n = backtrace(frames, 48);
	backtrace_symbols_fd(frames, n, 2);
	signal(sig, SIG_DFL);
	raise(sig);
}


// On when this app_server is installed on purpose (the vos-compositor package), off with VOS_COMPOSITE=0 or the file
// /etc/vos/composite.off: then it works as the stock app_server.
bool
layer_windows_enabled()
{
	static int enabled = -1;
	if (enabled < 0) {
		const char* env = getenv("VOS_COMPOSITE");
		const bool off = (env != NULL && env[0] == '0')
			|| access("/etc/vos/composite.off", F_OK) == 0;
		enabled = off ? 0 : 1;
		if (enabled == 1) {
			signal(SIGSEGV, composite_crash_handler);
			signal(SIGBUS, composite_crash_handler);
			signal(SIGABRT, composite_crash_handler);
			signal(SIGFPE, composite_crash_handler);
		}
		fprintf(stderr, "[composite] transparent windows %s\n",
			enabled == 1 ? "enabled" : "disabled");
	}
	return enabled == 1;
}


static char sAnnouncePath[96];


static void
composite_unannounce()
{
	if (sAnnouncePath[0] != '\0')
		unlink(sAnnouncePath);
}


void
composite_announce()
{
	if (!layer_windows_enabled())
		return;
	// the session's own runtime folder (app_server runs as the logged-in user), else /tmp
	char path[96];
	snprintf(path, sizeof(path), "/run/user/%d/vos-composite", (int)getuid());
	FILE* f = fopen(path, "w");
	if (f == NULL) {
		snprintf(path, sizeof(path), "/tmp/vos-composite-%d", (int)getuid());
		f = fopen(path, "w");
	}
	if (f == NULL)
		return;
	fprintf(f, "%d\n", (int)getpid());
	fclose(f);
	strlcpy(sAnnouncePath, path, sizeof(sAnnouncePath));
	atexit(composite_unannounce);
}


// #pragma mark - performance log


#include <atomic>
#include <OS.h>

namespace {

struct Stat {
	std::atomic<uint64> count{0}, total{0}, max{0}, slow{0};
	void Add(uint64 v, uint64 slowAbove)
	{
		count++;
		total += v;
		uint64 m = max.load();
		while (v > m && !max.compare_exchange_weak(m, v)) {}
		if (v > slowAbove)
			slow++;
	}
};

Stat sBlend, sCursor, sPixels, sInval;
std::atomic<uint64> sLayersMax{0}, sLayersNow{0}, sRealloc{0}, sReallocBytes{0};
std::atomic<uint64> sHeld{0};
std::atomic<bigtime_t> sLastReport{0};

uint64
rss_mb()
{
	FILE* f = fopen("/proc/self/statm", "r");
	if (f == NULL)
		return 0;
	unsigned long size = 0, res = 0;
	if (fscanf(f, "%lu %lu", &size, &res) != 2)
		res = 0;
	fclose(f);
	return (uint64)res * 4096 / (1024 * 1024);
}

void
report(bigtime_t now, bigtime_t span)
{
	const uint64 bn = sBlend.count.exchange(0), bt = sBlend.total.exchange(0);
	const uint64 bm = sBlend.max.exchange(0), bs = sBlend.slow.exchange(0);
	const uint64 cn = sCursor.count.exchange(0), ct = sCursor.total.exchange(0);
	const uint64 cm = sCursor.max.exchange(0), cs = sCursor.slow.exchange(0);
	const uint64 pn = sPixels.count.exchange(0), pt = sPixels.total.exchange(0);
	const uint64 in = sInval.count.exchange(0), it = sInval.total.exchange(0);
	const uint64 rn = sRealloc.exchange(0), rb = sReallocBytes.exchange(0);
	const uint64 lm = sLayersMax.exchange(0);
	const uint64 hn = sHeld.exchange(0);
	if (bn + cn + in + rn == 0)
		return;
	const double secs = span / 1000000.0;
	fprintf(stderr, "[composite] stats %.0fs: blend %llu/s avg %lluus max %lluus slow(>4ms) %llu"
		" | px/blend avg %llu | cursor %llu/s avg %lluus max %lluus slow(>2ms) %llu"
		" | layers %llu (max %llu) | invalidations %llu/s avg %llu px | store reallocs %llu (%llu KB)"
		" | held back %llu | rss %lluMB\n",
		secs, (unsigned long long)(bn / secs), (unsigned long long)(bn ? bt / bn : 0),
		(unsigned long long)bm, (unsigned long long)bs, (unsigned long long)(pn ? pt / pn : 0),
		(unsigned long long)(cn / secs), (unsigned long long)(cn ? ct / cn : 0), (unsigned long long)cm,
		(unsigned long long)cs, (unsigned long long)sLayersNow.load(), (unsigned long long)lm,
		(unsigned long long)(in / secs), (unsigned long long)(in ? it / in : 0),
		(unsigned long long)rn, (unsigned long long)(rb / 1024), (unsigned long long)hn, (unsigned long long)rss_mb());
	(void)now;
}

}	// namespace


bool
composite_stats_enabled()
{
	static int enabled = -1;
	if (enabled < 0) {
		const char* env = getenv("VOS_COMPOSITE_LOG");
		enabled = ((env != NULL && env[0] == '1') || access("/etc/vos/composite.log", F_OK) == 0)
			? 1 : 0;
		if (enabled == 1)
			fprintf(stderr, "[composite] performance log on (every 10 s while busy)\n");
	}
	return enabled == 1;
}


void
composite_stats_add(composite_stat what, uint64 value)
{
	if (!composite_stats_enabled())
		return;
	switch (what) {
		case kStatBlend:	sBlend.Add(value, 4000); break;
		case kStatCursor:	sCursor.Add(value, 2000); break;
		case kStatPixels:	sPixels.Add(value, ~0ULL); break;
		case kStatInvalidate: sInval.Add(value, ~0ULL); break;
		case kStatRealloc:	sRealloc++; sReallocBytes += value; break;
		case kStatHeld:		sHeld += value; break;
		case kStatLayers:
		{
			sLayersNow = value;
			uint64 m = sLayersMax.load();
			while (value > m && !sLayersMax.compare_exchange_weak(m, value)) {}
			break;
		}
	}
	const bigtime_t now = system_time();
	bigtime_t last = sLastReport.load();
	if (last == 0) {
		sLastReport.compare_exchange_strong(last, now);
		return;
	}
	if (now - last >= 10000000 && sLastReport.compare_exchange_strong(last, now))
		report(now, now - last);
}


CompositeTimer::CompositeTimer(composite_stat what)
	:
	fWhat(what),
	fStart(composite_stats_enabled() ? system_time() : 0)
{
}


CompositeTimer::~CompositeTimer()
{
	if (fStart != 0)
		composite_stats_add(fWhat, (uint64)(system_time() - fStart));
}


// #pragma mark - LayerStore


LayerStore::LayerStore(int32 width, int32 height)
	:
	bits(NULL),
	width(width > 0 ? width : 1),
	height(height > 0 ? height : 1),
	stride((uint32)(this->width * 4)),
	heldUntil(0)
{
	bits = (uint8*)calloc(stride, (size_t)this->height);
	shown = (uint8*)calloc(stride, (size_t)this->height);
}


LayerStore::~LayerStore()
{
	free(bits);
	free(shown);
}


// A resized window keeps what it showed (from its top left corner) until the client has drawn again.
void
LayerStore::TakeFrom(const LayerStore& old)
{
	const size_t row = (size_t)(width < old.width ? width : old.width) * 4;
	const int32 rows = height < old.height ? height : old.height;
	for (int32 y = 0; y < rows; y++) {
		memcpy(bits + (size_t)y * stride, old.bits + (size_t)y * old.stride, row);
		memcpy(shown + (size_t)y * stride, old.shown + (size_t)y * old.stride, row);
	}
}


// #pragma mark - LayerBuffer


// every layer window's buffer, for composite_publish()
static pthread_mutex_t sBuffersLock = PTHREAD_MUTEX_INITIALIZER;


// A client that never draws again must not freeze its window: after this long the area is shown as it is.
static const bigtime_t kHoldTimeout = 200000;


void
LayerStore::Clear(const clipping_rect& rect)
{
	pthread_mutex_lock(&sBuffersLock);
	for (int32 y = rect.top; y <= rect.bottom; y++) {
		memset(bits + (size_t)y * stride + (size_t)rect.left * 4, 0,
			(size_t)(rect.right - rect.left + 1) * 4);
	}
	held.Include(rect);
	heldUntil = system_time() + kHoldTimeout;
	pthread_mutex_unlock(&sBuffersLock);
}


void
LayerStore::Release(const BRegion& region)
{
	pthread_mutex_lock(&sBuffersLock);
	held.Exclude(&region);
	pthread_mutex_unlock(&sBuffersLock);
}
static std::vector<LayerBuffer*> sBuffers;


void
composite_publish(const BRect& frame)
{
	const BRegion region(frame);
	pthread_mutex_lock(&sBuffersLock);
	for (LayerBuffer* buffer : sBuffers)
		buffer->Publish(region);
	pthread_mutex_unlock(&sBuffersLock);
}


LayerBuffer::~LayerBuffer()
{
	pthread_mutex_lock(&sBuffersLock);
	for (size_t i = 0; i < sBuffers.size(); i++) {
		if (sBuffers[i] == this) {
			sBuffers.erase(sBuffers.begin() + i);
			break;
		}
	}
	pthread_mutex_unlock(&sBuffersLock);
}


LayerBuffer::LayerBuffer(std::shared_ptr<LayerStore> store, int32 left,
	int32 top)
	:
	fStore(store),
	fLeft(left),
	fTop(top)
{
	pthread_mutex_lock(&sBuffersLock);
	sBuffers.push_back(this);
	pthread_mutex_unlock(&sBuffersLock);
}


void
LayerBuffer::Set(std::shared_ptr<LayerStore> store, int32 left, int32 top)
{
	pthread_mutex_lock(&sBuffersLock);
	fStore = store;
	fLeft = left;
	fTop = top;
	pthread_mutex_unlock(&sBuffersLock);
}


void*
LayerBuffer::Bits() const
{
	return fStore->bits - (ptrdiff_t)fTop * fStore->stride
		- (ptrdiff_t)fLeft * 4;
}


uint32
LayerBuffer::Width() const
{
	const int32 width = fLeft + fStore->width;
	return width > 0 ? (uint32)width : 0;
}


uint32
LayerBuffer::Height() const
{
	const int32 height = fTop + fStore->height;
	return height > 0 ? (uint32)height : 0;
}


void
LayerBuffer::Publish(const BRegion& region)
{
	if (fStore == NULL || fStore->bits == NULL || fStore->shown == NULL)
		return;
	BRegion todo(region);
	if (fStore->held.CountRects() > 0) {
		if (system_time() >= fStore->heldUntil)
			fStore->held.MakeEmpty();
		else {
			BRegion waiting(fStore->held);
			waiting.OffsetBy(fLeft, fTop);
			BRegion both(waiting);
			both.IntersectWith(&todo);
			if (both.CountRects() > 0) {
				composite_stats_add(kStatHeld, 1);
				todo.Exclude(&waiting);
			}
		}
	}
	const int32 count = todo.CountRects();
	for (int32 i = 0; i < count; i++) {
		const clipping_rect rect = todo.RectAtInt(i);
		const int32 x0 = rect.left < fLeft ? fLeft : rect.left;
		const int32 y0 = rect.top < fTop ? fTop : rect.top;
		const int32 x1 = rect.right > fLeft + fStore->width - 1
			? fLeft + fStore->width - 1 : rect.right;
		const int32 y1 = rect.bottom > fTop + fStore->height - 1
			? fTop + fStore->height - 1 : rect.bottom;
		if (x1 < x0 || y1 < y0)
			continue;
		for (int32 y = y0; y <= y1; y++) {
			const size_t at = (size_t)(y - fTop) * fStore->stride
				+ (size_t)(x0 - fLeft) * 4;
			memcpy(fStore->shown + at, fStore->bits + at,
				(size_t)(x1 - x0 + 1) * 4);
		}
	}
}


// #pragma mark - LayerHWInterface


LayerHWInterface::LayerHWInterface(HWInterface* screen, LayerBuffer* buffer)
	:
	BitmapHWInterface(NULL),
	fScreen(screen),
	fBuffer(buffer)
{
}


status_t
LayerHWInterface::Initialize()
{
	return HWInterface::Initialize();
}


status_t
LayerHWInterface::InvalidateRegion(const BRegion& region)
{
	if (fScreen == NULL || region.CountRects() == 0)
		return B_OK;
	// Nothing becomes visible here: the screen decides when (it holds back a
	// batch of drawing, and a window that is being redrawn), and then takes
	// what was drawn with composite_publish().
	if (composite_stats_enabled()) {
		const clipping_rect f = region.FrameInt();
		composite_stats_add(kStatInvalidate,
			(uint64)(f.right - f.left + 1) * (uint64)(f.bottom - f.top + 1));
	}
	if (!fScreen->LockParallelAccess())
		return B_ERROR;
	status_t result = fScreen->InvalidateRegion(region);
	fScreen->UnlockParallelAccess();
	return result;
}


status_t
LayerHWInterface::Invalidate(const BRect& frame)
{
	BRegion region(frame);
	return InvalidateRegion(region);
}


// #pragma mark - LayerSurface


LayerSurface::LayerSurface(HWInterface* screen, const BRect& frame)
	:
	store(new(std::nothrow) LayerStore((int32)frame.Width() + 1,
		(int32)frame.Height() + 1)),
	buffer(store, (int32)frame.left, (int32)frame.top),
	hardware(screen, &buffer),
	engine(NULL)
{
	hardware.Initialize();
	engine = new(std::nothrow) DrawingEngine(&hardware);
}


// #pragma mark - Window, as a transparent one


// Clear pixels belong to the window below. Alpha under this counts as clear (a
// soft shadow or glow does not catch the mouse).
static const uint8 kMouseAlphaThreshold = 16;


bool
Window::WantsLayer(uint32 originalFlags, window_look look) const
{
	// (with a border: its content only, see IsBorderedLayer())
	(void)look;
	return (originalFlags & kLayerWindowFlag) != 0
		&& fFeel != kOffscreenWindowFeel
		&& layer_windows_enabled();
}


/*!	Gives the window pixels of its own when its flags and look ask for them, and
	the screen's engine back when they no longer do. Menus do this while they
	are open. The caller holds the window lock for writing (or the window is
	only being made), so no thread is drawing with the engine that goes.
*/
void
Window::_UpdateLayer()
{
	// (while it is dragged see-through, its layer is the effect's)
	if (effects_is_ghost(this))
		return;

	const bool wanted = WantsLayer(fOriginalFlags, fLook);
	if (fWatched) {
		// (a menu opening: the window takes a layer of its own now)
		if (!wanted)
			return;
		EndWatch();
	}
	if (wanted == IsLayerWindow() || fDesktop == NULL)
		return;

	if (wanted) {
		LayerSurface* surface = new(std::nothrow) LayerSurface(
			fDesktop->HWInterface(), fFrame);
		if (surface == NULL || surface->store == NULL
				|| surface->store->bits == NULL || surface->store->shown == NULL
			|| surface->engine == NULL) {
			if (surface != NULL)
				delete surface->engine;
			delete surface;
			return;
		}
		fScreenEngine.SetTo(fDrawingEngine.Detach());
		fDrawingEngine.SetTo(surface->engine);
		fLayer.reset(surface);
		fprintf(stderr, "[composite] layer window \"%s\"\n", Title());
	} else {
		// the layer's engine goes before what it draws into
		fDrawingEngine.SetTo(fScreenEngine.Detach());
		fLayer.reset();
	}

	fContentRegionValid = false;
	fVisibleContentRegionValid = false;
	fEffectiveDrawingRegionValid = false;
}


bool
Window::IsBorderedLayer() const
{
	return IsLayerWindow() && (fWatched || fLook != B_NO_BORDER_WINDOW_LOOK)
		&& !effects_is_ghost(this);
}


void
Window::GetOpaqueRegion(BRegion& region)
{
	// (a watched window is as solid as it was)
	if (!IsLayerWindow() || fWatched) {
		region = VisibleRegion();
		return;
	}
	region.MakeEmpty();
	if (IsBorderedLayer()) {
		GetBorderRegion(&region);
		region.IntersectWith(&VisibleRegion());
	}
}


bool
Window::PassesMouseThrough(const BPoint& where) const
{
	if (fLayer == NULL || effects_is_ghost(this) || fWatched)
		return false;
	// the tab and border always take the mouse
	if (IsBorderedLayer()) {
		BRegion opaque;
		const_cast<Window*>(this)->GetOpaqueRegion(opaque);
		if (opaque.Contains(where))
			return false;
	}
	const std::shared_ptr<LayerStore> current = fLayer->store;
	const int32 x = (int32)floorf(where.x) - (int32)fFrame.left;
	const int32 y = (int32)floorf(where.y) - (int32)fFrame.top;
	if (current == NULL || current->shown == NULL || x < 0 || y < 0
			|| x >= current->width || y >= current->height)
		return true;
	return current->shown[(size_t)y * current->stride + (size_t)x * 4 + 3]
		< kMouseAlphaThreshold;
}


void
Window::_SyncLayer()
{
	const BRect rect = fLayer->RectFor(fFrame);
	const int32 width = (int32)rect.Width() + 1;
	const int32 height = (int32)rect.Height() + 1;
	const bool resized = width != fLayer->store->width
		|| height != fLayer->store->height;

	if (!resized && fLayer->buffer.IsAt(fLayer->store, (int32)rect.left,
			(int32)rect.top))
		return;

	// A client thread may be drawing into the current store right now (it holds
	// the engine's parallel lock, and its painter has the old address). So: the
	// swap is made under the exclusive lock, and the old store stays alive until
	// the painter has been attached to the new one (which waits for any draw in
	// progress). A compositor that still reads the old store keeps it as well.
	std::shared_ptr<LayerStore> old = fLayer->store;
	std::shared_ptr<LayerStore> fresh = fLayer->store;
	if (resized) {
		fresh.reset(new(std::nothrow) LayerStore(width, height));
		composite_stats_add(kStatRealloc, (uint64)width * height * 4);
	}
	if (fresh == NULL || fresh->bits == NULL || fresh->shown == NULL)
		return;
	if (fLayer->hardware.LockExclusiveAccess()) {
		if (resized)
			fresh->TakeFrom(*old);
		fLayer->store = fresh;
		fLayer->buffer.Set(fresh, (int32)rect.left, (int32)rect.top);
		fLayer->hardware.UnlockExclusiveAccess();
	}

	if (fDrawingEngine.IsSet())
		fDrawingEngine->FrameBufferChanged();
	old.reset();

	if (resized) {
		BRegion all(fFrame);
		ProcessDirtyRegion(all, all);
	}
}


void
Window::ClearLayerRegion(const BRegion& region)
{
	if (fLayer == NULL)
		return;
	const std::shared_ptr<LayerStore> store = fLayer->store;
	const BRect rect = fLayer->RectFor(fFrame);
	const int32 left = (int32)rect.left, top = (int32)rect.top;
	const int32 count = region.CountRects();
	for (int32 i = 0; i < count; i++) {
		clipping_rect part = region.RectAtInt(i);
		int32 x0 = part.left < left ? left : part.left;
		int32 y0 = part.top < top ? top : part.top;
		int32 x1 = part.right > left + store->width - 1
			? left + store->width - 1 : part.right;
		int32 y1 = part.bottom > top + store->height - 1
			? top + store->height - 1 : part.bottom;
		if (x1 < x0 || y1 < y0)
			continue;
		const clipping_rect local = { x0 - left, y0 - top, x1 - left, y1 - top };
		store->Clear(local);
	}
}


void
Window::DescribeLayer(CompositeLayer& layer)
{
	_SyncLayer();
	// (the address the screen's pixel (0, 0) would have, as LayerBuffer::Bits())
	layer.origin = fLayer->store->shown
		- (ptrdiff_t)(int32)fLayer->RectFor(fFrame).top * fLayer->store->stride
		- (ptrdiff_t)(int32)fLayer->RectFor(fFrame).left * 4;
	layer.stride = fLayer->store->stride;
	layer.visible = VisibleRegion();
	if (IsBorderedLayer() && !effects_is_ghost(this)) {
		BRegion opaque;
		if (fWatched)
			GetBorderRegion(&opaque);
		else
			GetOpaqueRegion(opaque);
		layer.visible.Exclude(&opaque);
	}
	layer.keepAlive = fLayer->store;
	// (the alpha of a watched window's pixels means nothing)
	layer.opacity = effects_is_ghost(this) ? effects_opacity() : fWatched ? 255 : 0;
	layer.mesh = effects_mesh(this, fLayer->RectFor(fFrame));
}


// #pragma mark - a window dragged see-through (Effects.h)


/*!	Gives an ordinary window pixels of its own, tab and border included, for as long as it is dragged. It goes on
	drawing into them. They start as pixels (what the screen shows in pixelsRect), so nothing has to be drawn
	again; the decorator does not draw meanwhile. The caller holds all windows locked.
*/
// A transparent window that is dragged keeps its own layer and engine here, while it has one for all of it, tab
// and border included. (One window at a time; no new member in Window: decorator add-ons know its layout.)
static LayerSurface* sContentSurface = NULL;
static DrawingEngine* sContentEngine = NULL;


// copies the part that two stores have in common; (x, y) is where the small one is in the big one
static void
copy_part(const uint8* from, uint32 fromStride, uint8* to, uint32 toStride, int32 fromWidth, int32 fromHeight,
	int32 toWidth, int32 toHeight, int32 fromX, int32 fromY, int32 toX, int32 toY)
{
	const int32 width = min_c(fromWidth - fromX, toWidth - toX);
	const int32 height = min_c(fromHeight - fromY, toHeight - toY);
	for (int32 line = 0; line < height && width > 0; line++) {
		memcpy(to + (size_t)(toY + line) * toStride + (size_t)toX * 4,
			from + (size_t)(fromY + line) * fromStride + (size_t)fromX * 4, (size_t)width * 4);
	}
}


void
Window::CopyLayerContent(uint8* bits, int32 stride, const BRect& rect)
{
	if (fLayer == NULL)
		return;
	_SyncLayer();
	const std::shared_ptr<LayerStore> store = fLayer->store;
	const BRect own = fLayer->RectFor(fFrame);
	const int32 x = (int32)(own.left - rect.left), y = (int32)(own.top - rect.top);
	copy_part(store->shown, store->stride, bits, stride, store->width, store->height,
		rect.IntegerWidth() + 1, rect.IntegerHeight() + 1, max_c(0, -x), max_c(0, -y), max_c(0, x), max_c(0, y));
}


bool
Window::BeginDragLayer(const BRect& rect, const uint8* pixels, uint32 stride, const BRect& pixelsRect)
{
	const bool layered = IsLayerWindow();
	if (fDesktop == NULL || sContentSurface != NULL)
		return false;
	if (layered)
		_SyncLayer();
	LayerSurface* surface = new(std::nothrow) LayerSurface(fDesktop->HWInterface(), rect);
	if (surface == NULL || surface->store == NULL || surface->store->bits == NULL
			|| surface->store->shown == NULL || surface->engine == NULL) {
		if (surface != NULL)
			delete surface->engine;
		delete surface;
		return false;
	}
	surface->outLeft = fFrame.left - rect.left;
	surface->outTop = fFrame.top - rect.top;
	surface->outRight = rect.right - fFrame.right;
	surface->outBottom = rect.bottom - fFrame.bottom;

	LayerStore& store = *surface->store;
	if (pixels != NULL) {
	const int32 x = (int32)(pixelsRect.left - rect.left), y = (int32)(pixelsRect.top - rect.top);
	const size_t row = (size_t)(pixelsRect.IntegerWidth() + 1) * 4;
	for (int32 line = 0; line <= pixelsRect.IntegerHeight(); line++) {
		const size_t at = (size_t)(y + line) * store.stride + (size_t)x * 4;
		memcpy(store.bits + at, pixels + (size_t)line * stride, row);
		memcpy(store.shown + at, pixels + (size_t)line * stride, row);
	}
	}

	// a plane of its own would be on top of everything
	ReleaseOverlay(false);

	if (layered) {
		const LayerStore& content = *fLayer->store;
		const int32 x = (int32)surface->outLeft, y = (int32)surface->outTop;
		copy_part(content.shown, content.stride, store.bits, store.stride, content.width, content.height,
			store.width, store.height, 0, 0, x, y);
		copy_part(content.shown, content.stride, store.shown, store.stride, content.width, content.height,
			store.width, store.height, 0, 0, x, y);
		sContentEngine = fDrawingEngine.Detach();
		sContentSurface = fLayer.release();
	} else
		fScreenEngine.SetTo(fDrawingEngine.Detach());
	fDrawingEngine.SetTo(surface->engine);
	fLayer.reset(surface);
	fWindow->ResyncDrawState();
	fContentRegionValid = false;
	fVisibleContentRegionValid = false;
	fEffectiveDrawingRegionValid = false;
	return true;
}


void
Window::PaintDragBorder(const BRegion& region)
{
	::Decorator* decorator = Decorator();
	if (fLayer == NULL || decorator == NULL)
		return;
	BRegion border;
	GetBorderRegion(&border);
	border.IntersectWith(&region);
	if (border.CountRects() == 0)
		return;

	// The layer cannot be drawn into left of or above the screen: the
	// decorator draws a picture of its own, moved to where that starts.
	const BRect rect = fLayer->RectFor(fFrame);
	const std::shared_ptr<LayerStore> store = fLayer->store;
	BitmapDrawingEngine engine;
	if (engine.SetSize(store->width, store->height) != B_OK)
		return;
	border.OffsetBy(-(int32)rect.left, -(int32)rect.top);

	DrawingEngine* previous = decorator->GetDrawingEngine();
	decorator->SetDrawingEngine(&engine);
	decorator->MoveBy(BPoint(-rect.left, -rect.top));
	if (engine.LockParallelAccess()) {
		engine.ConstrainClippingRegion(&border);
		effects_set_painting_ghost(true);
		decorator->Draw(border.Frame());
		effects_set_painting_ghost(false);
		engine.UnlockParallelAccess();
	}
	decorator->MoveBy(rect.LeftTop());
	decorator->SetDrawingEngine(previous);

	UtilityBitmap* picture = engine.ExportToBitmap(store->width, store->height,
		B_RGB32);
	if (picture == NULL)
		return;
	for (int32 i = 0; i < border.CountRects(); i++) {
		const clipping_rect part = border.RectAtInt(i);
		const int32 left = part.left > 0 ? part.left : 0;
		const int32 right = part.right < store->width - 1
			? part.right : store->width - 1;
		for (int32 y = part.top > 0 ? part.top : 0;
				y <= part.bottom && y < store->height && left <= right; y++) {
			uint8* row = store->bits + (size_t)y * store->stride
				+ (size_t)left * 4;
			memcpy(row, picture->Bits() + (size_t)y * picture->BytesPerRow()
				+ (size_t)left * 4, (size_t)(right - left + 1) * 4);
			for (int32 x = 0; x <= right - left; x++)
				row[x * 4 + 3] = 255;
			memcpy(store->shown + (size_t)y * store->stride + (size_t)left * 4,
				row, (size_t)(right - left + 1) * 4);
		}
	}
	picture->ReleaseReference();
}


void
Window::EndDragLayer()
{
	if (!IsLayerWindow())
		return;
	// The window's own pixels are what it looks like now. They go to the screen's buffer, so that nothing has to be
	// drawn again: until a program has done that, its window would show what was there before.
	const BRect rect = fLayer->RectFor(fFrame);
	const std::shared_ptr<LayerStore> store = fLayer->store;

	if (sContentSurface != NULL) {
		// a transparent window: what it drew meanwhile goes back into its own layer
		_SyncLayer();
		const std::shared_ptr<LayerStore> now = fLayer->store;
		const std::shared_ptr<LayerStore> content = sContentSurface->store;
		const int32 x = (int32)fLayer->outLeft, y = (int32)fLayer->outTop;
		copy_part(now->shown, now->stride, content->bits, content->stride, now->width, now->height,
			content->width, content->height, x, y, 0, 0);
		copy_part(now->shown, now->stride, content->shown, content->stride, now->width, now->height,
			content->width, content->height, x, y, 0, 0);
		// (the engine that goes is deleted before its layer)
		fDrawingEngine.SetTo(sContentEngine);
		fLayer.reset(sContentSurface);
		sContentEngine = NULL;
		sContentSurface = NULL;
		_SyncLayer();
		fWindow->ResyncDrawState();
		fContentRegionValid = false;
		fVisibleContentRegionValid = false;
		fEffectiveDrawingRegionValid = false;
		return;
	}

	fDrawingEngine.SetTo(fScreenEngine.Detach());
	fLayer.reset();

	UtilityBitmap* picture = new(std::nothrow) UtilityBitmap(BRect(0, 0, store->width - 1, store->height - 1),
		B_RGB32, 0);
	if (picture != NULL && picture->Bits() != NULL && fDrawingEngine->LockParallelAccess()) {
		for (int32 y = 0; y < store->height; y++) {
			memcpy(picture->Bits() + (size_t)y * picture->BytesPerRow(), store->shown + (size_t)y * store->stride,
				(size_t)store->width * 4);
		}
		BRegion visible(VisibleRegion());
		const bool copyToFront = fDrawingEngine->CopyToFrontEnabled();
		fDrawingEngine->SetCopyToFrontEnabled(false);
		fDrawingEngine->ConstrainClippingRegion(&visible);
		fDrawingEngine->SetDrawingMode(B_OP_COPY);
		fDrawingEngine->DrawBitmap(picture, picture->Bounds(), rect, 0);
		fDrawingEngine->SetCopyToFrontEnabled(copyToFront);
		fDrawingEngine->CopyToFront(visible);
		fDrawingEngine->UnlockParallelAccess();
	}
	if (picture != NULL)
		picture->ReleaseReference();
	fWindow->ResyncDrawState();
	fContentRegionValid = false;
	fVisibleContentRegionValid = false;
	fEffectiveDrawingRegionValid = false;
}


// #pragma mark - a watched window (live thumbnails)


// how long a window stays watched after the last request for its picture
static const bigtime_t kWatchFor = 2000000;
// A minimized window draws all the time while watched, unless its drawing takes a large part of a core (a
// browser repainting its whole window): then it draws in turns, each beginning with all of it.
static const bigtime_t kWatchDraws = 30000;
static const bigtime_t kWatchRests = 170000;
// (a redraw under way is waited for, but not for ever)
static const bigtime_t kWatchDrawsAtMost = 200000;
// how long the window's thread is timed, and the share of one core that is too much
static const bigtime_t kWatchTimes = 500000;
static const float kWatchCostly = 0.25f;


//!	The processor time a thread of this program has used.
static bigtime_t
thread_time(thread_id thread)
{
	char path[64];
	snprintf(path, sizeof(path), "/proc/self/task/%d/stat", (int)thread);
	FILE* file = fopen(path, "r");
	if (file == NULL)
		return -1;
	char line[512];
	const char* rest = fgets(line, sizeof(line), file) != NULL ? strrchr(line, ')') : NULL;
	fclose(file);
	unsigned long user = 0, system = 0;
	if (rest == NULL || sscanf(rest + 1, " %*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %lu %lu", &user, &system) != 2)
		return -1;
	return (bigtime_t)(user + system) * 1000000 / sysconf(_SC_CLK_TCK);
}


bool
Window::IsCostlyToWatch()
{
	if (fWatchCostly)
		return true;
	const bigtime_t now = system_time();
	if (fWatchTimed != 0 && now - fWatchTimed < kWatchTimes)
		return false;
	const bigtime_t used = thread_time(ServerWindow()->Thread());
	if (fWatchTimed != 0 && used >= 0 && fWatchThreadTime >= 0)
		fWatchCostly = used - fWatchThreadTime > (now - fWatchTimed) * kWatchCostly;
	fWatchTimed = now;
	fWatchThreadTime = used;
	return fWatchCostly;
}


bool
Window::BeginWatch(const uint8* pixels, uint32 stride, const BRect& pixelsRect)
{
	if (!BeginDragLayer(fFrame, pixels, stride, pixelsRect))
		return false;
	fWatched = true;
	fWatchDrawn = false;
	fWatchDrawing = false;
	if (fCurrentWorkspace < 0)
		_ClearVisibleRegion();
	return true;
}


void
Window::SetWatchDrawing(bool drawing)
{
	if (!IsHidden() || !fTopView.IsSet())
		return;
	fTopView->SetHidden(!drawing);
	fEffectiveDrawingRegionValid = false;
	fWatchDrawing = drawing;
	fWatchPhaseAt = system_time();
	if (drawing)
		fWatchTimed = 0;
}


void
Window::EndWatch()
{
	if (!fWatched)
		return;
	SetWatchDrawing(false);
	fWatched = false;
	fWatchUntil = 0;
	fWatchDrawing = false;
	fWatchCostly = false;
	// (on the screen it keeps what it showed; elsewhere nothing is visible to copy)
	EndDragLayer();
}


/*!	The pixels as the client last finished them, scaled down (never up) to fit, each pixel of the result the
	average of up to 4 x 4 of the window. The caller holds all windows locked.
*/
status_t
Window::ReadLayerPixels(uint8* bits, int32 bytesPerRow, int32 maxWidth, int32 maxHeight, int32& width,
	int32& height)
{
	if (fLayer == NULL)
		return B_NOT_SUPPORTED;
	// (a window of another workspace is not described to the compositor, which is what keeps the size right)
	_SyncLayer();
	const std::shared_ptr<LayerStore> store = fLayer->store;
	if (store == NULL || store->shown == NULL || store->width < 1 || store->height < 1)
		return B_NOT_SUPPORTED;

	const float scale = min_c(1.0f, min_c((float)maxWidth / store->width, (float)maxHeight / store->height));
	width = max_c(1, (int32)(store->width * scale));
	height = max_c(1, (int32)(store->height * scale));
	const bool solid = fWatched || effects_is_ghost(this);

	for (int32 y = 0; y < height; y++) {
		const int32 top = (int64)y * store->height / height;
		const int32 bottom = max_c(top + 1, (int32)((int64)(y + 1) * store->height / height));
		const int32 downStep = max_c(1, (bottom - top) / 4);
		uint8* out = bits + (size_t)y * bytesPerRow;
		for (int32 x = 0; x < width; x++) {
			const int32 left = (int64)x * store->width / width;
			const int32 right = max_c(left + 1, (int32)((int64)(x + 1) * store->width / width));
			const int32 acrossStep = max_c(1, (right - left) / 4);
			uint32 sum[4] = {};
			uint32 count = 0;
			for (int32 sy = top; sy < bottom; sy += downStep) {
				for (int32 sx = left; sx < right; sx += acrossStep) {
					const uint8* pixel = store->shown + (size_t)sy * store->stride + (size_t)sx * 4;
					for (int32 c = 0; c < 4; c++)
						sum[c] += pixel[c];
					count++;
				}
			}
			for (int32 c = 0; c < 3; c++)
				out[x * 4 + c] = sum[c] / count;
			out[x * 4 + 3] = solid ? 255 : sum[3] / count;
		}
	}
	return B_OK;
}


bool
Desktop::_StartWatching(Window* window, bool redraw)
{
	WindowStack* stack = window->GetWindowStack();
	if (window->IsOffscreenWindow() || (stack != NULL && stack->CountWindows() > 1)
		|| window->ServerWindow()->IsDirectlyAccessing() || !layer_windows_enabled()
		|| !composite_blends_on(HWInterface())) {
		return false;
	}

	// what the screen shows of it now, to start with
	UtilityBitmap* picture = NULL;
	BRect bounds;
	if (window->CurrentWorkspace() >= 0) {
		BRegion visible(window->VisibleRegion());
		BRegion frame(window->Frame());
		visible.IntersectWith(&frame);
		visible.IntersectWith(&fScreenRegion);
		if (visible.CountRects() > 0) {
			bounds = visible.Frame();
			picture = new(std::nothrow) UtilityBitmap(bounds.OffsetToCopy(B_ORIGIN), B_RGBA32, 0);
		}
	}
	bool seeded = false;
	DrawingEngine* engine = GetDrawingEngine();
	if (picture != NULL && picture->Bits() != NULL && engine->LockExclusiveAccess()) {
		seeded = engine->ReadBitmap(picture, false, bounds) == B_OK;
		engine->UnlockExclusiveAccess();
	}
	const bool began = window->BeginWatch(seeded ? picture->Bits() : NULL,
		seeded ? picture->BytesPerRow() : 0, seeded ? bounds : BRect());
	if (picture != NULL)
		picture->ReleaseReference();
	if (!began)
		return false;

	BRegion background;
	_RebuildClippingForAllWindows(background);
	// all of it, for the parts the screen did not have
	if (redraw) {
		BRegion all(window->Frame());
		window->ProcessDirtyRegion(all, all);
	}
	BRegion shown(window->VisibleRegion());
	_BlendAgain(shown);
	return true;
}


//!	All windows locked.
void
Desktop::_StopWatching(Window* window)
{
	if (!window->IsWatched())
		return;
	window->EndWatch();
	BRegion background;
	_RebuildClippingForAllWindows(background);
	BRegion shown(window->VisibleRegion());
	if (shown.CountRects() > 0) {
		// a redraw that was under way drew into the layer
		window->ProcessDirtyRegion(shown, shown);
		_BlendAgain(shown);
	}
}


status_t
Desktop::_WatchThread(void* data)
{
	Desktop* desktop = (Desktop*)data;
	bigtime_t wait = 100000;
	while (true) {
		snooze(wait);
		wait = 100000;
		if (!desktop->LockAllWindows())
			return B_OK;
		bool watching = false;
		const bigtime_t now = system_time();
		for (Window* window = desktop->fAllWindows.FirstWindow(); window != NULL;
				window = window->NextWindow(kAllWindowList)) {
			if (!window->IsWatched())
				continue;
			if (window->IsHidden()) {
				// minimized: its picture stays, and it draws only while that is asked for
				if (window->WatchedUntil() < now) {
					window->SetWatchDrawing(false);
					continue;
				}
				watching = true;
				if (window->WatchDrawing() && !window->IsCostlyToWatch())
					continue;
				bigtime_t turn = window->WatchDrawing() ? kWatchDraws : kWatchRests;
				if (window->WatchDrawing() && window->IsUpdating())
					turn = kWatchDrawsAtMost;
				if (now - window->WatchPhaseAt() >= turn) {
					const bool draws = !window->WatchDrawing();
					window->SetWatchDrawing(draws);
					if (draws) {
						BRegion all(window->Frame());
						window->ProcessDirtyRegion(all, all);
					}
					turn = draws ? kWatchDraws : kWatchRests;
				} else
					turn -= now - window->WatchPhaseAt();
				wait = max_c(5000, min_c(wait, turn));
				continue;
			}
			if (window->WatchedUntil() < now)
				desktop->_StopWatching(window);
			else
				watching = true;
		}
		if (!watching)
			desktop->fWatchThread = -1;
		desktop->UnlockAllWindows();
		if (!watching)
			return B_OK;
	}
}


status_t
Desktop::ReadWindowPixels(int32 token, uint8* bits, int32 bytesPerRow, int32 maxWidth, int32 maxHeight,
	int32& width, int32& height)
{
	const bigtime_t giveUp = system_time() + 100000;
	// only the request that sets the client drawing waits for it: a program that draws nothing must not
	// make every request slow (the client holds its app_server link meanwhile)
	bool started = false;
	while (true) {
		if (!LockAllWindows())
			return B_NOT_ALLOWED;
		Window* window = fAllWindows.FirstWindow();
		while (window != NULL && window->ServerWindow()->ServerToken() != token)
			window = window->NextWindow(kAllWindowList);

		status_t status = B_OK;
		bool wait = false;
		if (window == NULL)
			status = B_ENTRY_NOT_FOUND;
		else if (window->IsHidden() && (!window->IsMinimized() || !window->IsWatched()))
			status = B_NOT_SUPPORTED;
		else if (!window->IsLayerWindow()) {
			if (_StartWatching(window))
				started = true;
			else
				status = B_NOT_SUPPORTED;
		}

		if (status == B_OK && window->IsWatched()) {
			// a minimized window draws again from here on: all of it, once
			if (window->IsHidden() && window->WatchedUntil() < system_time()) {
				window->SetWatchedUntil(system_time() + kWatchFor);
				window->SetWatchDrawing(true);
				BRegion all(window->Frame());
				window->ProcessDirtyRegion(all, all);
				started = true;
			}
			window->SetWatchedUntil(system_time() + kWatchFor);
			if (fWatchThread < 0) {
				fWatchThread = spawn_thread(&_WatchThread, "watched windows", B_NORMAL_PRIORITY, this);
				if (fWatchThread >= 0)
					resume_thread(fWatchThread);
			}
			// a moment for the client to draw what was not on the screen
			wait = started && !window->WatchDrawn() && system_time() < giveUp;
		}
		if (status == B_OK && !wait)
			status = window->ReadLayerPixels(bits, bytesPerRow, maxWidth, maxHeight, width, height);
		UnlockAllWindows();

		if (!wait)
			return status;
		snooze(10000);
	}
}
