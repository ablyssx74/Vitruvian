/*
 * All rights reserved. Distributed under the terms of the MIT License.
 */

#include "StatelessApps.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>


static void
trim(BString& s)
{
	s.Trim();
}


bool
load_recommended_apps(std::vector<RecommendedApp>& apps, const char* path)
{
	FILE* file = fopen(path, "r");
	if (file == NULL)
		return false;

	char line[1024];
	while (fgets(line, sizeof(line), file) != NULL) {
		BString text(line);
		text.RemoveAll("\n");
		BString probe(text);
		probe.Trim();
		if (probe.IsEmpty() || probe.ByteAt(0) == '#')
			continue;

		BString fields[6];
		int32 count = 0;
		int32 start = 0;
		for (int32 i = 0; i <= text.Length() && count < 6; i++) {
			if (i == text.Length() || text.ByteAt(i) == '|') {
				text.CopyInto(fields[count], start, i - start);
				trim(fields[count]);
				count++;
				start = i + 1;
			}
		}
		if (count < 6 || fields[0].IsEmpty())
			continue;

		RecommendedApp app;
		app.id = fields[0];
		app.label = fields[2];
		app.description = fields[3];
		app.sizeMB = atoi(fields[4].String());
		app.defaultState = fields[5];
		apps.push_back(app);
	}
	fclose(file);
	return true;
}


bool
has_nvidia_gpu()
{
	DIR* dir = opendir("/sys/bus/pci/devices");
	if (dir == NULL)
		return false;
	bool found = false;
	while (struct dirent* entry = readdir(dir)) {
		if (entry->d_name[0] == '.')
			continue;
		char path[512];
		char value[32];
		snprintf(path, sizeof(path), "/sys/bus/pci/devices/%s/vendor",
			entry->d_name);
		FILE* f = fopen(path, "r");
		if (f == NULL)
			continue;
		bool nvidia = fgets(value, sizeof(value), f) != NULL
			&& strncmp(value, "0x10de", 6) == 0;
		fclose(f);
		if (!nvidia)
			continue;
		snprintf(path, sizeof(path), "/sys/bus/pci/devices/%s/class",
			entry->d_name);
		f = fopen(path, "r");
		if (f == NULL)
			continue;
		if (fgets(value, sizeof(value), f) != NULL
				&& strncmp(value, "0x03", 4) == 0) {
			found = true;
		}
		fclose(f);
		if (found)
			break;
	}
	closedir(dir);
	return found;
}


bool
app_checked_by_default(const RecommendedApp& app)
{
	if (app.defaultState == "on")
		return true;
	if (app.defaultState == "nvidia")
		return has_nvidia_gpu();
	return false;
}


bool
has_network()
{
	// /proc/net/route: a default route has destination 00000000 and the
	// RTF_UP flag (bit 0).
	FILE* file = fopen("/proc/net/route", "r");
	if (file == NULL)
		return false;
	char line[256];
	bool found = false;
	bool first = true;
	while (fgets(line, sizeof(line), file) != NULL) {
		if (first) {
			first = false;
			continue;
		}
		char iface[64];
		unsigned long dest = 1, gateway = 0, flags = 0;
		if (sscanf(line, "%63s %lx %lx %lx", iface, &dest, &gateway,
				&flags) == 4 && dest == 0 && (flags & 1) != 0
				&& strcmp(iface, "lo") != 0) {
			found = true;
			break;
		}
	}
	fclose(file);
	return found;
}


bool
stateless_install_available()
{
	// VOS_STATELESS_INSTALLER_TEST: show the stateless screens on a system
	// that has not got the script (the install itself then fails safely).
	if (getenv("VOS_STATELESS_INSTALLER_TEST") != NULL)
		return true;
	return access("/usr/bin/vos-stateless-install", X_OK) == 0
		|| access("/usr/libexec/vos-stateless-install", X_OK) == 0;
}
