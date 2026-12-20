/*
 * The stateless V\OS install: the list of recommended apps and what the
 * Installer needs to know about the machine to offer it.
 * All rights reserved. Distributed under the terms of the MIT License.
 */
#ifndef STATELESS_APPS_H
#define STATELESS_APPS_H


#include <String.h>

#include <vector>


// One row of /usr/share/vos/recommended-apps:
//   id | apm ids | label | description | MB | default (on, off, nvidia)
struct RecommendedApp {
	BString		id;
	BString		label;
	BString		description;
	int32		sizeMB;
	// "on", "off" or "nvidia" (on only with an NVIDIA card).
	BString		defaultState;
};


// Appends the rows of the list; false if the file is missing.
bool	load_recommended_apps(std::vector<RecommendedApp>& apps,
			const char* path = "/usr/share/vos/recommended-apps");

// Whether the row is prechecked on this machine.
bool	app_checked_by_default(const RecommendedApp& app);

// A display adapter of NVIDIA is present (PCI vendor 0x10de, class 0x03xx).
bool	has_nvidia_gpu();

// There is a default route, so the apps can be downloaded.
bool	has_network();

// The image carries the stateless installer (vos-stateless-install).
bool	stateless_install_available();


#endif	// STATELESS_APPS_H
