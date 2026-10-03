/*
 * Copyright 2026, Dario Casalinuovo. All rights reserved.
 * Distributed under the terms of the MIT License.
 */

/*! Repeated load_add_on / unload_add_on of the same path. */


#include <image.h>
#include <SupportDefs.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>


int
main(int argc, char** argv)
{
	const char* path = argc > 1 ? argv[1]
		: "/boot/system/add-ons/control_look/FlatControlLook";

	image_id first = load_add_on(path);
	if (first < 0) {
		// Built-in look may be the only thing present on a minimal
		// image; try a plain library the kit always ships.
		path = "/boot/system/lib/libbe.so";
		first = load_add_on(path);
	}
	if (first < 0) {
		fprintf(stderr, "load_add_on failed for any path\n");
		return 77;
	}

	image_id second = load_add_on(path);
	if (second != first) {
		fprintf(stderr, "FAIL: second load returned %" B_PRId32
			", expected %" B_PRId32 "\n", second, first);
		return 1;
	}

	// Symbol lookup still works after the second load.
	void* symbol = NULL;
	status_t status = get_image_symbol(first, "instantiate_control_look",
		B_SYMBOL_TYPE_TEXT, &symbol);
	if (status != B_OK && strstr(path, "control_look") != NULL) {
		fprintf(stderr, "FAIL: get_image_symbol: %s\n", strerror(status));
		unload_add_on(second);
		unload_add_on(first);
		return 1;
	}

	status = unload_add_on(second);
	if (status != B_OK) {
		fprintf(stderr, "FAIL: first unload: %s\n", strerror(status));
		return 1;
	}

	// Still loaded: symbol lookup must work.
	status = get_image_symbol(first, "instantiate_control_look",
		B_SYMBOL_TYPE_TEXT, &symbol);
	if (status != B_OK && strstr(path, "control_look") != NULL) {
		fprintf(stderr, "FAIL: image went away after one unload\n");
		unload_add_on(first);
		return 1;
	}

	status = unload_add_on(first);
	if (status != B_OK) {
		fprintf(stderr, "FAIL: final unload: %s\n", strerror(status));
		return 1;
	}

	// Unload of a retired id must fail cleanly, not crash.
	status = unload_add_on(first);
	if (status == B_OK) {
		fprintf(stderr, "FAIL: unload of already-unloaded id succeeded\n");
		return 1;
	}

	// Reload after zero: same path loads again.
	image_id third = load_add_on(path);
	if (third < 0) {
		fprintf(stderr, "FAIL: reload after unload: %s\n",
			strerror(third));
		return 1;
	}
	unload_add_on(third);

	printf("PASS\n");
	return 0;
}
