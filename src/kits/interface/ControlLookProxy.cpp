/*
 * Copyright 2026, Dario Casalinuovo. All rights reserved.
 * Distributed under the terms of the MIT License.
 */

/*! Stable be_control_look pointer: forward every call to the current
 * implementation behind an in-flight count so live switches are safe.
 */


#include "ControlLookProxy.h"

#include "HaikuControlLook.h"

#include <Autolock.h>
#include <ObjectList.h>
#include <OS.h>
#include <SupportDefs.h>
#include <image.h>

#include <new>


namespace BPrivate {


ControlLookProxy::ControlLookProxy()
	:
	fCache(new BObjectList<Entry>()),
	fImpl(NULL),
	fGeneration(0),
	fInFlight{0, 0}
{
}


status_t
ControlLookProxy::Initialize()
{
	BAutolock lock(fLock);

	BControlLook* builtin = new (std::nothrow) HaikuControlLook();
	if (builtin == NULL)
		return B_NO_MEMORY;

	Entry* entry = new (std::nothrow) Entry;
	if (entry == NULL) {
		delete builtin;
		return B_NO_MEMORY;
	}

	entry->path = "";
	entry->addon = -1;
	entry->instance = builtin;
	fCache->AddItem(entry);

	fImpl = builtin;
	fCurrentPath = "";
	fGeneration.store(1, std::memory_order_release);
	return B_OK;
}


status_t
ControlLookProxy::SwitchTo(const BString& path)
{
	BAutolock lock(fLock);

	Entry* entry = _Find(path);
	if (entry == NULL) {
		entry = _Load(path);
		if (entry == NULL)
			return B_ERROR;
	}

	BControlLook* newImpl = entry->instance;
	if (newImpl == fImpl)
		return B_OK;

	BControlLook* oldImpl = fImpl;
	uint32 oldGen = fGeneration.load(std::memory_order_acquire);

	// Publish the new implementation, then bump the generation. Callers
	// that still hold the old generation finish before we may free it.
	fImpl = newImpl;
	fCurrentPath = path;
	// The cached outline belongs to the old implementation.
	sSharedWorkspace = -1;
	std::atomic_thread_fence(std::memory_order_release);
	fGeneration.store(oldGen + 1, std::memory_order_release);

	while (fInFlight[oldGen % 2].load(std::memory_order_acquire) != 0)
		snooze(200);

	// Cached instances stay loaded so A, B, A does not load again.
	// Drop only an implementation that never made it into the cache.
	if (oldImpl != NULL) {
		bool stillCached = false;
		for (int32 i = 0; i < fCache->CountItems(); i++) {
			if (fCache->ItemAt(i)->instance == oldImpl) {
				stillCached = true;
				break;
			}
		}
		if (!stillCached)
			delete oldImpl;
	}

	return B_OK;
}


void
ControlLookProxy::Shutdown()
{
	BAutolock lock(fLock);

	while (fInFlight[0].load(std::memory_order_acquire) != 0
			|| fInFlight[1].load(std::memory_order_acquire) != 0)
		snooze(200);

	for (int32 i = 0; i < fCache->CountItems(); i++) {
		Entry* entry = fCache->ItemAt(i);
		if (entry->addon >= 0)
			unload_add_on(entry->addon);
		delete entry->instance;
		delete entry;
	}
	fCache->MakeEmpty();
	fImpl = NULL;
	fCurrentPath = "";
}


BString
ControlLookProxy::CurrentPath() const
{
	BAutolock lock(fLock);
	return fCurrentPath;
}


ControlLookProxy::Entry*
ControlLookProxy::_Find(const BString& path) const
{
	for (int32 i = 0; i < fCache->CountItems(); i++) {
		Entry* entry = fCache->ItemAt(i);
		if (entry->path == path)
			return entry;
	}
	return NULL;
}


ControlLookProxy::Entry*
ControlLookProxy::_Load(const BString& path)
{
	// Path "" is the built-in look, already cached by Initialize().
	if (path.Length() == 0) {
		Entry* builtin = _Find("");
		if (builtin != NULL)
			return builtin;
	}

	BControlLook* (*instantiate)(image_id) = NULL;
	image_id addon = -1;

	if (path.Length() > 0) {
		addon = load_add_on(path.String());
		if (addon < 0)
			return NULL;

		if (get_image_symbol(addon, "instantiate_control_look",
				B_SYMBOL_TYPE_TEXT, (void**)&instantiate) != B_OK
				|| instantiate == NULL) {
			unload_add_on(addon);
			return NULL;
		}
	}

	BControlLook* instance = NULL;
	if (instantiate != NULL)
		instance = instantiate(addon);
	if (instance == NULL) {
		if (addon >= 0)
			unload_add_on(addon);
		return NULL;
	}

	Entry* entry = new (std::nothrow) Entry;
	if (entry == NULL) {
		delete instance;
		if (addon >= 0)
			unload_add_on(addon);
		return NULL;
	}

	entry->path = path;
	entry->addon = addon;
	entry->instance = instance;
	fCache->AddItem(entry);
	return entry;
}


BControlLook*
ControlLookProxy::_Acquire(uint32& generation)
{
	for (;;) {
		generation = fGeneration.load(std::memory_order_acquire);
		fInFlight[generation % 2].fetch_add(1, std::memory_order_acq_rel);
		if (fGeneration.load(std::memory_order_acquire) == generation)
			break;
		fInFlight[generation % 2].fetch_sub(1, std::memory_order_acq_rel);
	}
	return fImpl;
}


void
ControlLookProxy::_Release(uint32 generation)
{
	fInFlight[generation % 2].fetch_sub(1, std::memory_order_acq_rel);
}


#define CONTROL_LOOK_VOID_FORWARD(method, args, callArgs)                 \
	void                                                                \
	ControlLookProxy::method args                                        \
	{                                                                   \
		uint32 generation;                                              \
		BControlLook* impl = _Acquire(generation);                      \
		if (impl != NULL)                                               \
			impl->method callArgs;                                      \
		_Release(generation);                                           \
	}

#define CONTROL_LOOK_VALUE_FORWARD(type, method, args, callArgs)          \
	type                                                                \
	ControlLookProxy::method args                                        \
	{                                                                   \
		uint32 generation;                                              \
		BControlLook* impl = _Acquire(generation);                      \
		type result = type();                                           \
		if (impl != NULL)                                               \
			result = impl->method callArgs;                             \
		_Release(generation);                                           \
		return result;                                                  \
	}


BAlignment
ControlLookProxy::DefaultLabelAlignment() const
{
	// const methods still need the non-const acquire path; cast away the
	// constness of this only for the generation dance.
	ControlLookProxy* self = const_cast<ControlLookProxy*>(this);
	uint32 generation;
	BControlLook* impl = self->_Acquire(generation);
	BAlignment result;
	if (impl != NULL)
		result = impl->DefaultLabelAlignment();
	self->_Release(generation);
	return result;
}


float
ControlLookProxy::DefaultLabelSpacing() const
{
	ControlLookProxy* self = const_cast<ControlLookProxy*>(this);
	uint32 generation;
	BControlLook* impl = self->_Acquire(generation);
	float result = 0.0f;
	if (impl != NULL)
		result = impl->DefaultLabelSpacing();
	self->_Release(generation);
	return result;
}


float
ControlLookProxy::DefaultItemSpacing() const
{
	ControlLookProxy* self = const_cast<ControlLookProxy*>(this);
	uint32 generation;
	BControlLook* impl = self->_Acquire(generation);
	float result = 0.0f;
	if (impl != NULL)
		result = impl->DefaultItemSpacing();
	self->_Release(generation);
	return result;
}


uint32
ControlLookProxy::Flags(BControl* control) const
{
	ControlLookProxy* self = const_cast<ControlLookProxy*>(this);
	uint32 generation;
	BControlLook* impl = self->_Acquire(generation);
	uint32 result = 0;
	if (impl != NULL)
		result = impl->Flags(control);
	self->_Release(generation);
	return result;
}


CONTROL_LOOK_VOID_FORWARD(DrawButtonFrame,
	(BView* view, BRect& rect, const BRect& updateRect, const rgb_color& base,
		const rgb_color& background, uint32 flags, uint32 borders),
	(view, rect, updateRect, base, background, flags, borders))

CONTROL_LOOK_VOID_FORWARD(DrawButtonFrame,
	(BView* view, BRect& rect, const BRect& updateRect, float radius,
		const rgb_color& base, const rgb_color& background, uint32 flags,
		uint32 borders),
	(view, rect, updateRect, radius, base, background, flags, borders))

CONTROL_LOOK_VOID_FORWARD(DrawButtonFrame,
	(BView* view, BRect& rect, const BRect& updateRect, float leftTopRadius,
		float rightTopRadius, float leftBottomRadius, float rightBottomRadius,
		const rgb_color& base, const rgb_color& background, uint32 flags,
		uint32 borders),
	(view, rect, updateRect, leftTopRadius, rightTopRadius, leftBottomRadius,
		rightBottomRadius, base, background, flags, borders))

CONTROL_LOOK_VOID_FORWARD(DrawButtonBackground,
	(BView* view, BRect& rect, const BRect& updateRect, const rgb_color& base,
		uint32 flags, uint32 borders, orientation orientation),
	(view, rect, updateRect, base, flags, borders, orientation))

CONTROL_LOOK_VOID_FORWARD(DrawButtonBackground,
	(BView* view, BRect& rect, const BRect& updateRect, float radius,
		const rgb_color& base, uint32 flags, uint32 borders,
		orientation orientation),
	(view, rect, updateRect, radius, base, flags, borders, orientation))

CONTROL_LOOK_VOID_FORWARD(DrawButtonBackground,
	(BView* view, BRect& rect, const BRect& updateRect, float leftTopRadius,
		float rightTopRadius, float leftBottomRadius, float rightBottomRadius,
		const rgb_color& base, uint32 flags, uint32 borders,
		orientation orientation),
	(view, rect, updateRect, leftTopRadius, rightTopRadius, leftBottomRadius,
		rightBottomRadius, base, flags, borders, orientation))

CONTROL_LOOK_VOID_FORWARD(DrawMenuBarBackground,
	(BView* view, BRect& rect, const BRect& updateRect, const rgb_color& base,
		uint32 flags, uint32 borders),
	(view, rect, updateRect, base, flags, borders))

CONTROL_LOOK_VOID_FORWARD(DrawMenuFieldFrame,
	(BView* view, BRect& rect, const BRect& updateRect, const rgb_color& base,
		const rgb_color& background, uint32 flags, uint32 borders),
	(view, rect, updateRect, base, background, flags, borders))

CONTROL_LOOK_VOID_FORWARD(DrawMenuFieldFrame,
	(BView* view, BRect& rect, const BRect& updateRect, float radius,
		const rgb_color& base, const rgb_color& background, uint32 flags,
		uint32 borders),
	(view, rect, updateRect, radius, base, background, flags, borders))

CONTROL_LOOK_VOID_FORWARD(DrawMenuFieldFrame,
	(BView* view, BRect& rect, const BRect& updateRect, float leftTopRadius,
		float rightTopRadius, float leftBottomRadius, float rightBottomRadius,
		const rgb_color& base, const rgb_color& background, uint32 flags,
		uint32 borders),
	(view, rect, updateRect, leftTopRadius, rightTopRadius, leftBottomRadius,
		rightBottomRadius, base, background, flags, borders))

CONTROL_LOOK_VOID_FORWARD(DrawMenuFieldBackground,
	(BView* view, BRect& rect, const BRect& updateRect, const rgb_color& base,
		bool popupIndicator, uint32 flags),
	(view, rect, updateRect, base, popupIndicator, flags))

CONTROL_LOOK_VOID_FORWARD(DrawMenuFieldBackground,
	(BView* view, BRect& rect, const BRect& updateRect, float radius,
		const rgb_color& base, bool popupIndicator, uint32 flags),
	(view, rect, updateRect, radius, base, popupIndicator, flags))

CONTROL_LOOK_VOID_FORWARD(DrawMenuFieldBackground,
	(BView* view, BRect& rect, const BRect& updateRect, float leftTopRadius,
		float rightTopRadius, float leftBottomRadius, float rightBottomRadius,
		const rgb_color& base, bool popupIndicator, uint32 flags),
	(view, rect, updateRect, leftTopRadius, rightTopRadius, leftBottomRadius,
		rightBottomRadius, base, popupIndicator, flags))

CONTROL_LOOK_VOID_FORWARD(DrawMenuFieldBackground,
	(BView* view, BRect& rect, const BRect& updateRect, const rgb_color& base,
		uint32 flags, uint32 borders),
	(view, rect, updateRect, base, flags, borders))

CONTROL_LOOK_VOID_FORWARD(DrawMenuBackground,
	(BView* view, BRect& rect, const BRect& updateRect, const rgb_color& base,
		uint32 flags, uint32 borders),
	(view, rect, updateRect, base, flags, borders))

CONTROL_LOOK_VOID_FORWARD(DrawMenuItemBackground,
	(BView* view, BRect& rect, const BRect& updateRect, const rgb_color& base,
		uint32 flags, uint32 borders),
	(view, rect, updateRect, base, flags, borders))

CONTROL_LOOK_VOID_FORWARD(DrawStatusBar,
	(BView* view, BRect& rect, const BRect& updateRect, const rgb_color& base,
		const rgb_color& barColor, float progressPosition),
	(view, rect, updateRect, base, barColor, progressPosition))

CONTROL_LOOK_VOID_FORWARD(DrawCheckBox,
	(BView* view, BRect& rect, const BRect& updateRect, const rgb_color& base,
		uint32 flags),
	(view, rect, updateRect, base, flags))

CONTROL_LOOK_VOID_FORWARD(DrawRadioButton,
	(BView* view, BRect& rect, const BRect& updateRect, const rgb_color& base,
		uint32 flags),
	(view, rect, updateRect, base, flags))

CONTROL_LOOK_VOID_FORWARD(DrawScrollBarBackground,
	(BView* view, BRect& rect1, BRect& rect2, const BRect& updateRect,
		const rgb_color& base, uint32 flags, orientation orientation),
	(view, rect1, rect2, updateRect, base, flags, orientation))

CONTROL_LOOK_VOID_FORWARD(DrawScrollBarBackground,
	(BView* view, BRect& rect, const BRect& updateRect, const rgb_color& base,
		uint32 flags, orientation orientation),
	(view, rect, updateRect, base, flags, orientation))

CONTROL_LOOK_VOID_FORWARD(DrawScrollViewFrame,
	(BView* view, BRect& rect, const BRect& updateRect,
		BRect verticalScrollBarFrame, BRect horizontalScrollBarFrame,
		const rgb_color& base, border_style borderStyle, uint32 flags,
		uint32 borders),
	(view, rect, updateRect, verticalScrollBarFrame, horizontalScrollBarFrame,
		base, borderStyle, flags, borders))

CONTROL_LOOK_VOID_FORWARD(DrawArrowShape,
	(BView* view, BRect& rect, const BRect& updateRect, const rgb_color& base,
		uint32 direction, uint32 flags, float tint),
	(view, rect, updateRect, base, direction, flags, tint))

CONTROL_LOOK_VALUE_FORWARD(rgb_color, SliderBarColor,
	(const rgb_color& base), (base))

CONTROL_LOOK_VOID_FORWARD(DrawSliderBar,
	(BView* view, BRect rect, const BRect& updateRect, const rgb_color& base,
		rgb_color leftFillColor, rgb_color rightFillColor, float sliderScale,
		uint32 flags, orientation orientation),
	(view, rect, updateRect, base, leftFillColor, rightFillColor, sliderScale,
		flags, orientation))

CONTROL_LOOK_VOID_FORWARD(DrawSliderBar,
	(BView* view, BRect rect, const BRect& updateRect, const rgb_color& base,
		rgb_color fillColor, uint32 flags, orientation orientation),
	(view, rect, updateRect, base, fillColor, flags, orientation))

CONTROL_LOOK_VOID_FORWARD(DrawSliderThumb,
	(BView* view, BRect& rect, const BRect& updateRect, const rgb_color& base,
		uint32 flags, orientation orientation),
	(view, rect, updateRect, base, flags, orientation))

CONTROL_LOOK_VOID_FORWARD(DrawSliderTriangle,
	(BView* view, BRect& rect, const BRect& updateRect, const rgb_color& base,
		uint32 flags, orientation orientation),
	(view, rect, updateRect, base, flags, orientation))

CONTROL_LOOK_VOID_FORWARD(DrawSliderTriangle,
	(BView* view, BRect& rect, const BRect& updateRect, const rgb_color& base,
		const rgb_color& fill, uint32 flags, orientation orientation),
	(view, rect, updateRect, base, fill, flags, orientation))

CONTROL_LOOK_VOID_FORWARD(DrawSliderHashMarks,
	(BView* view, BRect& rect, const BRect& updateRect, const rgb_color& base,
		int32 count, hash_mark_location location, uint32 flags,
		orientation orientation),
	(view, rect, updateRect, base, count, location, flags, orientation))

CONTROL_LOOK_VOID_FORWARD(DrawActiveTab,
	(BView* view, BRect& rect, const BRect& updateRect, const rgb_color& base,
		uint32 flags, uint32 borders, uint32 side, int32 index,
		int32 selected, int32 first, int32 last),
	(view, rect, updateRect, base, flags, borders, side, index, selected,
		first, last))

CONTROL_LOOK_VOID_FORWARD(DrawInactiveTab,
	(BView* view, BRect& rect, const BRect& updateRect, const rgb_color& base,
		uint32 flags, uint32 borders, uint32 side, int32 index,
		int32 selected, int32 first, int32 last),
	(view, rect, updateRect, base, flags, borders, side, index, selected,
		first, last))

CONTROL_LOOK_VOID_FORWARD(DrawSplitter,
	(BView* view, BRect& rect, const BRect& updateRect, const rgb_color& base,
		orientation orientation, uint32 flags, uint32 borders),
	(view, rect, updateRect, base, orientation, flags, borders))

CONTROL_LOOK_VOID_FORWARD(DrawBorder,
	(BView* view, BRect& rect, const BRect& updateRect, const rgb_color& base,
		border_style borderStyle, uint32 flags, uint32 borders),
	(view, rect, updateRect, base, borderStyle, flags, borders))

CONTROL_LOOK_VOID_FORWARD(DrawRaisedBorder,
	(BView* view, BRect& rect, const BRect& updateRect, const rgb_color& base,
		uint32 flags, uint32 borders),
	(view, rect, updateRect, base, flags, borders))

CONTROL_LOOK_VOID_FORWARD(DrawGroupFrame,
	(BView* view, BRect& rect, const BRect& updateRect, const rgb_color& base,
		uint32 borders),
	(view, rect, updateRect, base, borders))

CONTROL_LOOK_VOID_FORWARD(DrawTextControlBorder,
	(BView* view, BRect& rect, const BRect& updateRect, const rgb_color& base,
		uint32 flags, uint32 borders),
	(view, rect, updateRect, base, flags, borders))

CONTROL_LOOK_VOID_FORWARD(DrawLabel,
	(BView* view, const char* label, BRect rect, const BRect& updateRect,
		const rgb_color& base, uint32 flags, const rgb_color* textColor),
	(view, label, rect, updateRect, base, flags, textColor))

CONTROL_LOOK_VOID_FORWARD(DrawLabel,
	(BView* view, const char* label, BRect rect, const BRect& updateRect,
		const rgb_color& base, uint32 flags, const BAlignment& alignment,
		const rgb_color* textColor),
	(view, label, rect, updateRect, base, flags, alignment, textColor))

CONTROL_LOOK_VOID_FORWARD(DrawLabel,
	(BView* view, const char* label, const rgb_color& base, uint32 flags,
		const BPoint& where, const rgb_color* textColor),
	(view, label, base, flags, where, textColor))

CONTROL_LOOK_VOID_FORWARD(DrawLabel,
	(BView* view, const char* label, const BBitmap* icon, BRect rect,
		const BRect& updateRect, const rgb_color& base, uint32 flags,
		const BAlignment& alignment, const rgb_color* textColor),
	(view, label, icon, rect, updateRect, base, flags, alignment, textColor))

CONTROL_LOOK_VOID_FORWARD(GetFrameInsets,
	(frame_type frameType, uint32 flags, float& _left, float& _top,
		float& _right, float& _bottom),
	(frameType, flags, _left, _top, _right, _bottom))

CONTROL_LOOK_VOID_FORWARD(GetBackgroundInsets,
	(background_type backgroundType, uint32 flags, float& _left, float& _top,
		float& _right, float& _bottom),
	(backgroundType, flags, _left, _top, _right, _bottom))

CONTROL_LOOK_VOID_FORWARD(DrawButtonWithPopUpBackground,
	(BView* view, BRect& rect, const BRect& updateRect, const rgb_color& base,
		uint32 flags, uint32 borders, orientation orientation),
	(view, rect, updateRect, base, flags, borders, orientation))

CONTROL_LOOK_VOID_FORWARD(DrawButtonWithPopUpBackground,
	(BView* view, BRect& rect, const BRect& updateRect, float radius,
		const rgb_color& base, uint32 flags, uint32 borders,
		orientation orientation),
	(view, rect, updateRect, radius, base, flags, borders, orientation))

CONTROL_LOOK_VOID_FORWARD(DrawButtonWithPopUpBackground,
	(BView* view, BRect& rect, const BRect& updateRect, float leftTopRadius,
		float rightTopRadius, float leftBottomRadius, float rightBottomRadius,
		const rgb_color& base, uint32 flags, uint32 borders,
		orientation orientation),
	(view, rect, updateRect, leftTopRadius, rightTopRadius, leftBottomRadius,
		rightBottomRadius, base, flags, borders, orientation))

CONTROL_LOOK_VOID_FORWARD(DrawTabFrame,
	(BView* view, BRect& rect, const BRect& updateRect, const rgb_color& base,
		uint32 flags, uint32 borders, border_style borderStyle, uint32 side),
	(view, rect, updateRect, base, flags, borders, borderStyle, side))

CONTROL_LOOK_VOID_FORWARD(DrawScrollBarButton,
	(BView* view, BRect rect, const BRect& updateRect, const rgb_color& base,
		const rgb_color& text, uint32 flags, int32 direction,
		orientation orientation, bool down),
	(view, rect, updateRect, base, text, flags, direction, orientation, down))

CONTROL_LOOK_VOID_FORWARD(DrawScrollBarThumb,
	(BView* view, BRect& rect, const BRect& updateRect, const rgb_color& base,
		uint32 flags, orientation orientation, uint32 knobStyle),
	(view, rect, updateRect, base, flags, orientation, knobStyle))

CONTROL_LOOK_VOID_FORWARD(DrawScrollBarBorder,
	(BView* view, BRect rect, const BRect& updateRect, const rgb_color& base,
		uint32 flags, orientation orientation),
	(view, rect, updateRect, base, flags, orientation))

CONTROL_LOOK_VALUE_FORWARD(float, GetScrollBarWidth,
	(orientation orientation), (orientation))


void
ControlLookProxy::_ReservedControlLook6()
{
	uint32 generation;
	BControlLook* impl = _Acquire(generation);
	if (impl != NULL)
		impl->_ReservedControlLook6();
	_Release(generation);
}


void
ControlLookProxy::_ReservedControlLook7()
{
	uint32 generation;
	BControlLook* impl = _Acquire(generation);
	if (impl != NULL)
		impl->_ReservedControlLook7();
	_Release(generation);
}


void
ControlLookProxy::_ReservedControlLook8()
{
	uint32 generation;
	BControlLook* impl = _Acquire(generation);
	if (impl != NULL)
		impl->_ReservedControlLook8();
	_Release(generation);
}


void
ControlLookProxy::_ReservedControlLook9()
{
	uint32 generation;
	BControlLook* impl = _Acquire(generation);
	if (impl != NULL)
		impl->_ReservedControlLook9();
	_Release(generation);
}


void
ControlLookProxy::_ReservedControlLook10()
{
	uint32 generation;
	BControlLook* impl = _Acquire(generation);
	if (impl != NULL)
		impl->_ReservedControlLook10();
	_Release(generation);
}


} // namespace BPrivate
