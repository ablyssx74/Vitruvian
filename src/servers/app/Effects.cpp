#include "Effects.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <new>
#include <stdio.h>
#include <string.h>

#include <FindDirectory.h>
#include <OS.h>
#include <Path.h>

#include "BitmapManager.h"
#include "DrawingEngine.h"
#include "Desktop.h"
#include "HWInterface.h"
#include "LayerMesh.h"
#include "LayerWindow.h"
#include "ServerBitmap.h"
#include "ServerWindow.h"
#include "Window.h"


// (guarded by the all window lock of the desktop it belongs to)
static struct {
	const Desktop*		desktop;
	const Window*		window;
	uint8				opacity;
} sGhost;

// the wobbly grid's cells, each way
static const int kWobbleCells = 8;
static const int kWobblePoints = (kWobbleCells + 1) * (kWobbleCells + 1);


// (the same lock) the grid of a wobbling window: how far each corner is from where it would be, and how fast it goes
static struct {
	bool				on;
	bool				released;
	uint32				generation;
	BRect				frame;		// the window's, when last looked at
	BPoint				grab;		// held by the pointer, from the frame's left top
	BPoint				offset[kWobblePoints];
	BPoint				speed[kWobblePoints];
	BRect				rect;		// the layer's, as last published
	std::vector<std::pair<int, int> > spans;
	BRegion				drawn;
	bigtime_t			last;
	float				spring, cohesion, friction;	// as set for this run
} sWobble;


// how hard a corner pulls back, how hard it follows its neighbours, and how soon it calms down (per second)
static const float kSpring = 160.0f;
static const float kCohesion = 420.0f;
static const float kFriction = 11.0f;
static const float kMaxOffset = 220.0f;


// The settings file is read each time an effect starts: a change in Appearance counts at once.
static int
effect_value(const char* name, int standard, int lowest, int highest)
{
	BPath path;
	if (find_directory(B_USER_SETTINGS_DIRECTORY, &path) != B_OK || path.Append("vos_composite_effects") != B_OK)
		return standard;
	FILE* file = fopen(path.Path(), "r");
	if (file == NULL)
		return standard;
	const size_t length = strlen(name);
	char line[128];
	int value = standard;
	while (fgets(line, sizeof(line), file) != NULL) {
		if (strncmp(line, name, length) == 0 && line[length] == '=')
			value = atoi(line + length + 1);
	}
	fclose(file);
	return std::max(lowest, std::min(highest, value));
}


static bool
effect_enabled(const char* name)
{
	return effect_value(name, 0, 0, 1) == 1;
}


// a slider's 0 to 100 as a factor around 1: a third to three times
static float
slider_factor(const char* name)
{
	return powf(3.0f, (effect_value(name, 50, 0, 100) - 50) / 50.0f);
}


static BPoint
rest_point(int i, const BRect& rect)
{
	const int column = i % (kWobbleCells + 1), row = i / (kWobbleCells + 1);
	return BPoint(rect.left + (rect.Width() + 1) * column / kWobbleCells,
		rect.top + (rect.Height() + 1) * row / kWobbleCells);
}


// The window moved: every corner stays where it was on the screen, the more so the further it is from the grab.
static void
follow(const BRect& frame)
{
	const BPoint moved = frame.LeftTop() - sWobble.frame.LeftTop();
	sWobble.frame = frame;
	if (moved.x == 0 && moved.y == 0)
		return;
	const float reach = std::max(1.0f, (float)hypot(frame.Width(), frame.Height()) * 0.75f);
	const BPoint grab = frame.LeftTop() + sWobble.grab;
	for (int i = 0; i < kWobblePoints; i++) {
		const BPoint at = rest_point(i, frame) - grab;
		const float share = std::min(1.0f, (float)hypot(at.x, at.y) / reach);
		sWobble.offset[i].x = std::max(-kMaxOffset, std::min(kMaxOffset, sWobble.offset[i].x - moved.x * share));
		sWobble.offset[i].y = std::max(-kMaxOffset, std::min(kMaxOffset, sWobble.offset[i].y - moved.y * share));
	}
}


// returns whether the grid has come to rest
static bool
step(float seconds)
{
	const int side = kWobbleCells + 1;
	bool resting = true;
	BPoint pull[kWobblePoints];
	for (int i = 0; i < kWobblePoints; i++) {
		const int column = i % side, row = i / side;
		BPoint sum(0, 0);
		int count = 0;
		if (column > 0) { sum += sWobble.offset[i - 1]; count++; }
		if (column < side - 1) { sum += sWobble.offset[i + 1]; count++; }
		if (row > 0) { sum += sWobble.offset[i - side]; count++; }
		if (row < side - 1) { sum += sWobble.offset[i + side]; count++; }
		const BPoint& o = sWobble.offset[i];
		const BPoint& v = sWobble.speed[i];
		pull[i].x = -sWobble.spring * o.x + sWobble.cohesion * (sum.x / count - o.x) - sWobble.friction * v.x;
		pull[i].y = -sWobble.spring * o.y + sWobble.cohesion * (sum.y / count - o.y) - sWobble.friction * v.y;
	}
	for (int i = 0; i < kWobblePoints; i++) {
		sWobble.speed[i].x += pull[i].x * seconds;
		sWobble.speed[i].y += pull[i].y * seconds;
		sWobble.offset[i].x += sWobble.speed[i].x * seconds;
		sWobble.offset[i].y += sWobble.speed[i].y * seconds;
		if (fabsf(sWobble.offset[i].x) > 0.6f || fabsf(sWobble.offset[i].y) > 0.6f
			|| fabsf(sWobble.speed[i].x) > 8 || fabsf(sWobble.speed[i].y) > 8)
			resting = false;
	}
	return resting;
}


struct WobbleRun {
	Desktop*	desktop;
	uint32		generation;
};


static int32
wobble_thread(void* data)
{
	WobbleRun run = *(WobbleRun*)data;
	delete (WobbleRun*)data;
	bool more = true;
	bool still = false;
	while (more) {
		snooze(16000);
		if (!run.desktop->LockAllWindows())
			break;
		more = sWobble.on && sWobble.generation == run.generation;
		if (more) {
			const bigtime_t now = system_time();
			const float passed = std::min(0.05f, (now - sWobble.last) / 1000000.0f);
			sWobble.last = now;
			follow(sGhost.window->Frame());
			bool resting = false;
			for (float left = passed; left > 0; left -= 0.004f)
				resting = step(std::min(left, 0.004f));
			// (held still and at rest: nothing to draw again)
			if (!resting || !still || sWobble.released)
				more = run.desktop->StepDragEffect(sWobble.released && resting);
			still = resting;
		}
		run.desktop->UnlockAllWindows();
	}
	return 0;
}


static void
spans_of(const BRegion& full, std::vector<std::pair<int, int> >& spans)
{
	const BRect rect = full.Frame();
	spans.assign(rect.IntegerHeight() + 1, std::pair<int, int>(rect.IntegerWidth() + 1, 0));
	for (int32 i = 0; i < full.CountRects(); i++) {
		const clipping_rect r = full.RectAtInt(i);
		for (int32 y = r.top; y <= r.bottom; y++) {
			std::pair<int, int>& span = spans[y - (int32)rect.top];
			span.first = std::min(span.first, (int)(r.left - (int32)rect.left));
			span.second = std::max(span.second, (int)(r.right - (int32)rect.left) + 1);
		}
	}
}


static void
start_wobbling(Desktop* desktop, Window* window, const BRegion& full, BPoint where)
{
	sWobble.on = true;
	sWobble.released = false;
	sWobble.generation++;
	sWobble.frame = window->Frame();
	sWobble.grab = where - sWobble.frame.LeftTop();
	for (int i = 0; i < kWobblePoints; i++)
		sWobble.offset[i] = sWobble.speed[i] = BPoint(0, 0);
	sWobble.drawn.MakeEmpty();
	sWobble.last = system_time();

	spans_of(full, sWobble.spans);
	const float stiffness = slider_factor("wobbly_stiffness");
	sWobble.spring = kSpring * stiffness;
	sWobble.cohesion = kCohesion * stiffness;
	// (more wobbliness is less friction)
	sWobble.friction = kFriction / slider_factor("wobbly_wobbliness");

	WobbleRun* run = new(std::nothrow) WobbleRun;
	if (run == NULL) {
		sWobble.on = false;
		return;
	}
	run->desktop = desktop;
	run->generation = sWobble.generation;
	const thread_id thread = spawn_thread(wobble_thread, "wobbly window", B_DISPLAY_PRIORITY, run);
	if (thread < 0 || resume_thread(thread) != B_OK) {
		delete run;
		sWobble.on = false;
	}
}


std::shared_ptr<const LayerMesh>
effects_mesh(const Window* window, const BRect& layerRect)
{
	if (!sWobble.on || !effects_is_ghost(window))
		return std::shared_ptr<const LayerMesh>();
	follow(window->Frame());
	sWobble.rect = layerRect;
	std::shared_ptr<LayerMesh> mesh(new(std::nothrow) LayerMesh);
	if (!mesh)
		return mesh;
	mesh->width = layerRect.IntegerWidth() + 1;
	mesh->height = layerRect.IntegerHeight() + 1;
	mesh->left = (int)layerRect.left;
	mesh->top = (int)layerRect.top;
	mesh->spans = sWobble.spans;
	mesh->columns = mesh->rows = kWobbleCells;
	mesh->points.resize(kWobblePoints);
	for (int i = 0; i < kWobblePoints; i++)
		mesh->points[i] = rest_point(i, layerRect) + sWobble.offset[i];
	return mesh;
}


void
effects_swap_drawn(BRegion& drawn)
{
	BRegion before(sWobble.drawn);
	sWobble.drawn = drawn;
	drawn = before;
}


bool
effects_release(Window* window)
{
	if (!sWobble.on || !effects_is_ghost(window))
		return false;
	sWobble.released = true;
	return true;
}


bool
effects_grab_again(Window* window, BPoint where)
{
	if (!sWobble.on || !effects_is_ghost(window))
		return false;
	sWobble.released = false;
	sWobble.grab = where - window->Frame().LeftTop();
	return true;
}


uint8
effects_opacity()
{
	return sGhost.opacity;
}


bool
effects_is_ghost(const Window* window)
{
	return window != NULL && sGhost.window == window;
}


Window*
effects_ghost(const Desktop* desktop)
{
	return sGhost.desktop == desktop ? const_cast<Window*>(sGhost.window) : NULL;
}


// (only changed with all windows locked for writing)
static bool sPaintingGhost = false;


void
effects_set_painting_ghost(bool painting)
{
	sPaintingGhost = painting;
}


bool
effects_is_ghost_decorator(const Decorator* decorator)
{
	return !sPaintingGhost && decorator != NULL && sGhost.window != NULL && sGhost.window->Decorator() == decorator;
}


bool
effects_begin_drag(Desktop* desktop, Window* window, const BRegion& screen, BPoint where)
{
	const bool seeThrough = effect_enabled("drag_transparency");
	const bool wobbly = effect_enabled("wobbly");
	// (a transparent window keeps its own alpha: see-through dragging adds nothing to it)
	const bool layered = window->IsLayerWindow();
	if (sGhost.window != NULL || !layer_windows_enabled() || !composite_blends_on(desktop->HWInterface())
		|| (!seeThrough && !wobbly) || (layered && !wobbly))
		return false;

	BRegion full;
	window->GetFullRegion(&full);
	BRegion onScreen(full);
	onScreen.IntersectWith(&screen);
	if (onScreen.CountRects() == 0)
		return false;
	const BRect rect = full.Frame();
	const BRect bounds = onScreen.Frame();

	// (a BDirectWindow is told nothing: what it shows goes through the app_server too, and a program told to stop
	// direct access stops drawing altogether)
	window->MoveSwapChainsToScreen();

	bool began = false;
	if (layered) {
		// it has pixels of its own already, with their alpha
		sGhost.desktop = desktop;
		sGhost.window = window;
		sGhost.opacity = 0;
		began = window->BeginDragLayer(rect, NULL, 0, bounds);
	} else {
		// what the screen shows of it now, to start with
		UtilityBitmap* picture = new(std::nothrow) UtilityBitmap(bounds.OffsetToCopy(B_ORIGIN), B_RGBA32, 0);
		DrawingEngine* engine = desktop->GetDrawingEngine();
		if (picture != NULL && picture->Bits() != NULL && engine->LockExclusiveAccess()) {
			const status_t status = engine->ReadBitmap(picture, false, bounds);
			engine->UnlockExclusiveAccess();
			if (status == B_OK) {
				sGhost.desktop = desktop;
				sGhost.window = window;
				sGhost.opacity = seeThrough
					? (uint8)(effect_value("drag_opacity", 70, 20, 95) * 255 / 100) : 255;
				began = window->BeginDragLayer(rect, picture->Bits(), picture->BytesPerRow(), bounds);
			}
		}
		if (picture != NULL)
			picture->ReleaseReference();
	}
	if (!began) {
		sGhost.desktop = NULL;
		sGhost.window = NULL;
	}
	if (began) {
		// the screen did not have what was off it
		// (a transparent window has no tab or border in its own pixels: all of it is drawn)
		BRegion offScreen(full);
		if (!layered)
			offScreen.Exclude(&screen);
		if (offScreen.CountRects() > 0)
			window->PaintDragBorder(offScreen);
	}
	if (began && wobbly)
		start_wobbling(desktop, window, full, where);
	return began;
}


bool
effects_end_drag(Window* window, BRegion& drawn)
{
	if (!effects_is_ghost(window))
		return false;
	if (sWobble.on) {
		sWobble.on = false;
		drawn.Include(&sWobble.drawn);
		sWobble.drawn.MakeEmpty();
	}
	sGhost.desktop = NULL;
	sGhost.window = NULL;
	window->EndDragLayer();
	return true;
}


// #pragma mark - magic lamp


// how long it takes at the middle speed
static const bigtime_t kLampTime = 380000;
// a restored window is shown under the picture, which stays this much longer while its program draws it
static const bigtime_t kLampLinger = 200000;
static const int kLampColumns = 8, kLampRows = 24;

// what a window looked like when it was minimized
struct LampPicture {
	std::shared_ptr<std::vector<uint8> >	pixels;
	BRect									rect;
	std::vector<std::pair<int, int> >		spans;
	bool									perPixel;	// of a transparent window: its alpha counts
};

// (guarded by the all window lock)
static std::map<const Window*, LampPicture> sPictures;
static struct {
	Desktop*		desktop;
	Window*			window;		// NULL: nothing is being animated
	bool			restoring;
	uint32			generation;
	LampPicture		picture;
	BPoint			target;
	bigtime_t		start;
	bigtime_t		duration;
	float			mouth;		// how wide the funnel ends
	BRegion			drawn;
} sLamp;


bool
effects_holds(const Window* window)
{
	return window != NULL && (sGhost.window == window || sLamp.window == window);
}


bool
effects_lamp_capture(Desktop* desktop, Window* window, const BRegion& screen)
{
	sPictures.erase(window);
	if (!layer_windows_enabled() || !composite_blends_on(desktop->HWInterface()) || !effect_enabled("magic_lamp"))
		return false;

	// (only a window that shows whole: the screen has no picture of what is covered)
	BRegion full;
	window->GetFullRegion(&full);
	BRegion covered(full);
	covered.IntersectWith(&screen);
	covered.Exclude(&window->VisibleRegion());
	if (covered.CountRects() > 0 || window->VisibleRegion().CountRects() == 0)
		return false;

	window->MoveSwapChainsToScreen();

	LampPicture picture;
	picture.perPixel = window->IsLayerWindow();
	picture.rect = full.Frame();
	const BRect bounds = window->VisibleRegion().Frame();
	const int32 width = picture.rect.IntegerWidth() + 1, height = picture.rect.IntegerHeight() + 1;
	UtilityBitmap* shot = new(std::nothrow) UtilityBitmap(bounds.OffsetToCopy(B_ORIGIN), B_RGBA32, 0);
	if (shot == NULL)
		return false;
	bool taken = false;
	DrawingEngine* engine = desktop->GetDrawingEngine();
	if (shot->Bits() != NULL && engine->LockExclusiveAccess()) {
		taken = engine->ReadBitmap(shot, false, bounds) == B_OK;
		engine->UnlockExclusiveAccess();
	}
	if (taken) {
		picture.pixels.reset(new(std::nothrow) std::vector<uint8>((size_t)width * height * 4, 0));
		if (picture.pixels) {
			const int32 x = (int32)(bounds.left - picture.rect.left), y = (int32)(bounds.top - picture.rect.top);
			for (int32 line = 0; line <= bounds.IntegerHeight(); line++) {
				memcpy(&(*picture.pixels)[((size_t)(y + line) * width + x) * 4],
					shot->Bits() + (size_t)line * shot->BytesPerRow(), (size_t)(bounds.IntegerWidth() + 1) * 4);
			}
			if (picture.perPixel) {
				// the tab and border are on the screen and solid, the content is in the window's own pixels
				for (size_t i = 3; i < picture.pixels->size(); i += 4)
					(*picture.pixels)[i] = (*picture.pixels)[i - 3] | (*picture.pixels)[i - 2]
						| (*picture.pixels)[i - 1] ? 255 : 0;
				window->CopyLayerContent(&(*picture.pixels)[0], width * 4, picture.rect);
			}
			spans_of(full, picture.spans);
			sPictures[window] = picture;
		} else
			taken = false;
	}
	shot->ReleaseReference();
	return taken;
}


static int32
lamp_thread(void* data)
{
	WobbleRun run = *(WobbleRun*)data;
	delete (WobbleRun*)data;
	bool more = true;
	while (more) {
		snooze(14000);
		if (!run.desktop->LockAllWindows())
			break;
		more = sLamp.window != NULL && sLamp.generation == run.generation;
		if (more)
			// (a see-through picture over its window would show it twice: it goes at once)
			more = run.desktop->StepLampEffect(system_time() - sLamp.start
				>= sLamp.duration + (sLamp.picture.perPixel ? 30000 : kLampLinger));
		run.desktop->UnlockAllWindows();
	}
	return 0;
}


bool
effects_lamp_start(Desktop* desktop, Window* window, BPoint target, bool restoring)
{
	std::map<const Window*, LampPicture>::iterator found = sPictures.find(window);
	if (found == sPictures.end())
		return false;
	BRegion full;
	window->GetFullRegion(&full);
	const BRect now = full.Frame();
	// (a window resized or moved while it was away: the picture does not fit)
	if (restoring && (!effect_enabled("magic_lamp") || now != found->second.rect))
		return false;

	WobbleRun* run = new(std::nothrow) WobbleRun;
	if (run == NULL)
		return false;
	sLamp.desktop = desktop;
	sLamp.window = window;
	sLamp.restoring = restoring;
	sLamp.generation++;
	sLamp.picture = found->second;
	sLamp.target = target;
	sLamp.start = system_time();
	sLamp.duration = (bigtime_t)(kLampTime / slider_factor("magic_lamp_speed"));
	sLamp.mouth = effect_value("magic_lamp_width", 44, 8, 200);
	sLamp.drawn.MakeEmpty();
	run->desktop = desktop;
	run->generation = sLamp.generation;
	const thread_id thread = spawn_thread(lamp_thread, "magic lamp", B_DISPLAY_PRIORITY, run);
	if (thread < 0 || resume_thread(thread) != B_OK) {
		delete run;
		sLamp.window = NULL;
		return false;
	}
	return true;
}


bool
effects_lamp_arrived()
{
	return sLamp.window != NULL && system_time() - sLamp.start >= sLamp.duration;
}


Window*
effects_lamp_window(const Desktop* desktop, bool* _restoring)
{
	if (sLamp.window == NULL || sLamp.desktop != desktop)
		return NULL;
	if (_restoring != NULL)
		*_restoring = sLamp.restoring;
	return sLamp.window;
}


void
effects_lamp_stop(BRegion& drawn)
{
	sLamp.window = NULL;
	sLamp.picture = LampPicture();
	drawn = sLamp.drawn;
	sLamp.drawn.MakeEmpty();
}


void
effects_lamp_forget(const Window* window)
{
	sPictures.erase(window);
}


static float
smooth(float value)
{
	const float t = std::max(0.0f, std::min(1.0f, value));
	return t * t * (3 - 2 * t);
}


bool
effects_lamp_layer(const Desktop* desktop, CompositeLayer& layer)
{
	if (sLamp.window == NULL || sLamp.desktop != desktop)
		return false;
	std::shared_ptr<LayerMesh> mesh(new(std::nothrow) LayerMesh);
	if (!mesh)
		return false;
	const BRect rect = sLamp.picture.rect;
	const BPoint target = sLamp.target;
	mesh->width = rect.IntegerWidth() + 1;
	mesh->height = rect.IntegerHeight() + 1;
	mesh->left = (int)rect.left;
	mesh->top = (int)rect.top;
	mesh->spans = sLamp.picture.spans;
	mesh->columns = kLampColumns;
	mesh->rows = kLampRows;
	mesh->points.resize((kLampColumns + 1) * (kLampRows + 1));

	// how far gone into the lamp, 0 to 1
	float gone = std::max(0.0f, std::min(1.0f, (system_time() - sLamp.start) / (float)sLamp.duration));
	if (sLamp.restoring)
		gone = 1 - gone;
	const bool down = target.y >= (rect.top + rect.bottom) / 2;
	const float far = down ? rect.top : rect.bottom;
	const float bend = smooth(gone / 0.35f);
	for (int row = 0; row <= kLampRows; row++) {
		const float v = (float)row / kLampRows;
		// the rows nearer to the lamp leave first
		const float start = (rect.top + (rect.Height() + 1) * v);
		const float slid = smooth(gone * 1.7f - (down ? 1 - v : v) * 0.7f);
		const float y = start + (target.y - start) * slid;
		// and the closer to the lamp, the narrower
		const float near = fabsf(target.y - far) < 1 ? 1 : smooth((y - far) / (target.y - far));
		const float share = near * bend;
		for (int column = 0; column <= kLampColumns; column++) {
			const float u = (float)column / kLampColumns;
			const float x = rect.left + (rect.Width() + 1) * u;
			mesh->points[row * (kLampColumns + 1) + column]
				= BPoint(x + (target.x + (u - 0.5f) * sLamp.mouth - x) * share, y);
		}
	}

	layer.stride = mesh->width * 4;
	layer.origin = &(*sLamp.picture.pixels)[0] - (ptrdiff_t)mesh->top * layer.stride - (ptrdiff_t)mesh->left * 4;
	layer.keepAlive = sLamp.picture.pixels;
	layer.opacity = sLamp.picture.perPixel ? 0 : 255;
	layer.mesh = mesh;
	return true;
}


void
effects_lamp_swap_drawn(BRegion& drawn)
{
	BRegion before(sLamp.drawn);
	sLamp.drawn = drawn;
	drawn = before;
}
