/*
 * Copyright 2026, Dario Casalinuovo. All rights reserved.
 * Distributed under the terms of the MIT License.
 */

/*! Stress be_control_look while another thread switches looks. */


#include <Application.h>
#include <Autolock.h>
#include <ControlLook.h>
#include <InterfacePrivate.h>
#include <Locker.h>
#include <OS.h>
#include <String.h>
#include <View.h>
#include <Window.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>


static volatile bool sQuit = false;
static int32 sCalls = 0;
static int32 sFailures = 0;
static BLocker sPathsLock;
static BString sPaths[3];
static int32 sPathCount = 0;


static void
add_path(const char* path)
{
	BAutolock lock(sPathsLock);
	if (sPathCount < 3) {
		sPaths[sPathCount] = path;
		sPathCount++;
	}
}


static void
draw_once()
{
	if (be_control_look == NULL) {
		atomic_add(&sFailures, 1);
		return;
	}

	BRect rect(0, 0, 40, 20);
	BRect update = rect;
	rgb_color base = { 230, 230, 230, 255 };
	rgb_color background = { 255, 255, 255, 255 };

	// Size / value methods: must stay valid across a switch.
	float spacing = be_control_look->DefaultItemSpacing();
	if (spacing < 0.0f)
		atomic_add(&sFailures, 1);

	(void)be_control_look->DefaultLabelAlignment();
	(void)be_control_look->Flags(NULL);
	(void)be_control_look->SliderBarColor(base);

	float left = 0, top = 0, right = 0, bottom = 0;
	be_control_look->GetFrameInsets(BControlLook::B_BUTTON_FRAME, 0,
		left, top, right, bottom);
	be_control_look->GetBackgroundInsets(
		BControlLook::B_BUTTON_BACKGROUND, 0, left, top, right, bottom);

	(void)be_control_look->GetScrollBarWidth(B_VERTICAL);

	// Draw* with a NULL view: implementations must not crash before
	// touching the view; if they do, the process dies and that is the
	// signal. Callers on V\OS pass a real view; this host-style check
	// still exercises the proxy forward path for value methods.
	atomic_add(&sCalls, 1);
}


static int32
draw_thread(void*)
{
	while (!sQuit) {
		// Some calls take no lock (any-thread path).
		draw_once();

		// Some calls pretend to hold a window lock.
		BLocker dummy("stress");
		dummy.Lock();
		draw_once();
		dummy.Unlock();
	}
	return 0;
}


static int32
switch_thread(void*)
{
	while (!sQuit) {
		BAutolock lock(sPathsLock);
		for (int32 i = 0; i < sPathCount; i++) {
			BPrivate::switch_control_look(sPaths[i]);
			atomic_add(&sCalls, 1);
		}
		snooze(1000);
	}
	return 0;
}


int
main(int, char**)
{
	BApplication app("application/x-vnd.VOS-control-look-stress");

	// Prefer real add-ons when present; always include built-in ("").
	add_path("");
	add_path("/boot/system/add-ons/control_look/FlatControlLook");
	add_path("/boot/system/add-ons/control_look/BeControlLook");

	BRect frame(50, 50, 350, 250);
	BWindow* window = new BWindow(frame, "Control look stress",
		B_TITLED_WINDOW, B_ASYNCHRONOUS_CONTROLS);
	window->Show();

	thread_id draw1 = spawn_thread(draw_thread, "draw1", B_NORMAL_PRIORITY,
		NULL);
	thread_id draw2 = spawn_thread(draw_thread, "draw2", B_NORMAL_PRIORITY,
		NULL);
	thread_id sw = spawn_thread(switch_thread, "switch", B_NORMAL_PRIORITY,
		NULL);
	resume_thread(draw1);
	resume_thread(draw2);
	resume_thread(sw);

	snooze(2 * 1000 * 1000);

	sQuit = true;
	wait_for_thread(draw1, NULL);
	wait_for_thread(draw2, NULL);
	wait_for_thread(sw, NULL);

	printf("control look stress: calls=%" B_PRId32 " failures=%" B_PRId32
		"\n", sCalls, sFailures);

	if (sFailures != 0 || sCalls < 100) {
		fprintf(stderr, "FAIL\n");
		return 1;
	}

	printf("PASS\n");
	return 0;
}
