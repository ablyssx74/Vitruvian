/*
 * Window effects of the compositing app_server, switched on in Appearance's Effects tab.
 *
 * See-through dragging: while a window is moved by its tab or border it is a layer (see LayerWindow.h): it draws
 * into pixels of its own, which are blended partly over the desktop, so what is under it shows and is drawn, and
 * what moves inside it goes on moving.
 *
 * Nothing here adds a member to a class: decorator add-ons know the layout of Desktop and Window.
 */
#ifndef EFFECTS_H
#define EFFECTS_H


#include <memory>

#include <Point.h>
#include <Region.h>


class Desktop;
class HWInterface;
class Window;
class Decorator;
struct CompositeLayer;


struct LayerMesh;




// defined by the DRM driver: whether it can blend layers on this screen
bool composite_blends_on(HWInterface* interface);

// the window that is dragged see-through now
bool effects_is_ghost(const Window* window);
// (themes redraw their window on their own, e.g. after a move)
bool	effects_is_ghost_decorator(const Decorator* decorator);
// while set, that decorator draws: into a picture, not the screen
void	effects_set_painting_ghost(bool painting);
// that window, if it is on desktop, or NULL
Window* effects_ghost(const Desktop* desktop);

// All windows of desktop must be locked for writing. Begin returns whether window became a layer for the drag
// (grabbed at where), end whether it was one; end adds to drawn what the effect drew outside the window.
bool effects_begin_drag(Desktop* desktop, Window* window, const BRegion& screen, BPoint where);
bool effects_end_drag(Window* window, BRegion& drawn);
// window is part of an effect now: what it shows has to go through its drawing engine, not to a plane of its own
bool effects_holds(const Window* window);

// how the dragged window is shown
uint8 effects_opacity();

// Wobbly windows: a window that is let go goes on settling (returns whether it does). A thread moves the grid
// and has the desktop publish it; the desktop ends the effect when it has come to rest.
bool effects_release(Window* window);
bool effects_grab_again(Window* window, BPoint where);
// the grid as it is now for the layer of window, or NULL if it does not wobble
std::shared_ptr<const LayerMesh> effects_mesh(const Window* window, const BRect& layerRect);
// what was drawn bent the last time, replaced by drawn
void effects_swap_drawn(BRegion& drawn);


// Magic lamp: a minimized window pours into a point of the screen and out of it again, as a picture drawn over
// everything. All windows locked for all of these. Capture takes the picture (false: no effect for this one),
// start animates it (the window is hidden meanwhile).
bool effects_lamp_capture(Desktop* desktop, Window* window, const BRegion& screen);
bool effects_lamp_start(Desktop* desktop, Window* window, BPoint target, bool restoring);
// the window being animated on desktop, or NULL
Window* effects_lamp_window(const Desktop* desktop, bool* _restoring);
// the movement is over
bool effects_lamp_arrived();
// ends the animation; drawn is what has to be shown anew
void effects_lamp_stop(BRegion& drawn);
void effects_lamp_forget(const Window* window);
// the picture as a layer, as it is now; then 'visible' is for the desktop to set
bool effects_lamp_layer(const Desktop* desktop, CompositeLayer& layer);
void effects_lamp_swap_drawn(BRegion& drawn);


#endif	// EFFECTS_H
