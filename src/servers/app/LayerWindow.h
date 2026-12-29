/*
 * Prototype: transparent ("layer") windows for the stateless V\OS app_server.
 *
 * A window made with kLayerWindowFlag (B_TRANSPARENT_WINDOW in hDesktop) draws into a bitmap of its own, with an
 * alpha channel, instead of into the shared back buffer. The desktop does not take the window's area away from the
 * windows below it, and the screen compositor blends the bitmap over the desktop, inside the part of the window
 * that no window above covers.
 *
 * On when the vos-compositor package put this app_server in place; VOS_COMPOSITE=0 or /etc/vos/composite.off turns it off.
 */
#ifndef LAYER_WINDOW_H
#define LAYER_WINDOW_H


#include <memory>

#include <Region.h>

#include "BitmapHWInterface.h"
#include "RenderingBuffer.h"
#include "Window.h"


// window flag, as hDesktop's B_TRANSPARENT_WINDOW (RenkuOS value)
static const uint32 kLayerWindowFlag = 0x80000000;

bool layer_windows_enabled();

// Says to clients that this app_server composites: /run/user/<uid>/vos-composite (else /tmp/vos-composite-<uid>)
// holds its process id (hDesktop and the vos-compositor shim read it; a stale file names a process that is gone).
void composite_announce();

// Optional performance log (VOS_COMPOSITE_LOG=1 or the file /etc/vos/composite.log): one line to
// stderr (the journal) every 10 s while there is activity. Costs nothing when off.
bool composite_stats_enabled();
enum composite_stat {
	kStatBlend,			// one _BlendLayers pass: value = microseconds
	kStatCursor,		// one _BlendCursor pass: value = microseconds
	kStatPixels,		// pixels written by a blend pass
	kStatLayers,		// layers published (value = count)
	kStatInvalidate,	// layer invalidation: value = pixels
	kStatRealloc,		// layer store reallocated: value = bytes
	kStatHeld			// a screen update found a window cleared and not drawn again yet
};
void composite_stats_add(composite_stat what, uint64 value);

struct CompositeTimer {
	CompositeTimer(composite_stat what);
	~CompositeTimer();
	composite_stat	fWhat;
	bigtime_t		fStart;
};


// The pixels of one layer window, twice: the client draws into bits, and only what it has finished is copied to shown,
// which the screen compositor reads. (A row cleared but not yet drawn again would flicker.)
struct LayerStore {
								LayerStore(int32 width, int32 height);
								~LayerStore();

			void				TakeFrom(const LayerStore& old);

			// Clears rect (store coordinates) for the client to draw again. It is not shown until Release().
			void				Clear(const clipping_rect& rect);
			void				Release(const BRegion& region);

			uint8*				bits;
			uint8*				shown;
			int32				width;
			int32				height;
			uint32				stride;

			// cleared and not drawn again (store coordinates), and until when that is waited for
			BRegion				held;
			bigtime_t			heldUntil;
};


// The store as the drawing engine sees it: coordinates are screen coordinates, so Bits() is the address the pixel
// (0, 0) of the SCREEN would have. Only pixels inside the window are ever touched.
class LayerBuffer : public RenderingBuffer {
public:
								LayerBuffer(std::shared_ptr<LayerStore> store,
									int32 left, int32 top);

			void				Set(std::shared_ptr<LayerStore> store,
									int32 left, int32 top);
			bool				IsAt(const std::shared_ptr<LayerStore>& store,
									int32 left, int32 top) const
									{ return fStore == store && fLeft == left
										&& fTop == top; }

	virtual	status_t			InitCheck() const { return B_OK; }
	virtual	color_space			ColorSpace() const { return B_RGBA32; }
	virtual	void*				Bits() const;
	virtual	uint32				BytesPerRow() const { return fStore->stride; }
	virtual	uint32				Width() const;
	virtual	uint32				Height() const;

			// copies what was drawn in region (screen coordinates) to shown
			void				Publish(const BRegion& region);
	virtual						~LayerBuffer();

private:
			std::shared_ptr<LayerStore> fStore;
			int32				fLeft;
			int32				fTop;
};


// Gives the drawing engine of a layer window somewhere to draw, and passes what was drawn on to the screen.
class LayerHWInterface : public BitmapHWInterface {
public:
								LayerHWInterface(HWInterface* screen,
									LayerBuffer* buffer);

	virtual	status_t			Initialize();
	virtual	RenderingBuffer*	FrontBuffer() const { return fBuffer; }
	virtual	RenderingBuffer*	BackBuffer() const { return NULL; }
	virtual	bool				IsDoubleBuffered() const { return false; }

	virtual	status_t			InvalidateRegion(const BRegion& region);
	virtual	status_t			Invalidate(const BRect& frame);

private:
			HWInterface*		fScreen;
			LayerBuffer*		fBuffer;
};


// The screen is about to show frame: every layer's drawing there becomes visible.
void composite_publish(const BRect& frame);


// What a transparent window has: its own pixels and the engine drawing into them. The engine is
// handed to the Window, which owns it from then on.
struct LayerSurface {
								LayerSurface(HWInterface* screen,
									const BRect& frame);

			std::shared_ptr<LayerStore> store;
			LayerBuffer			buffer;
			LayerHWInterface	hardware;
			DrawingEngine*		engine;
			// how far the layer reaches beyond the window's frame
			float				outLeft = 0, outTop = 0, outRight = 0, outBottom = 0;

			BRect				RectFor(const BRect& frame) const
									{ return BRect(frame.left - outLeft, frame.top - outTop,
										frame.right + outRight, frame.bottom + outBottom); }
};


#endif	// LAYER_WINDOW_H
