/*
** Copyright 2004-2006, the Haiku project. All rights reserved.
** Distributed under the terms of the MIT License.
**
** Authors in chronological order:
**  mccall@digitalparadise.co.uk
**  Jérôme Duval
**  Marcus Overhagen
*/
 
#include <FindDirectory.h>
#include <errno.h>
#include <stdio.h>
#include <unistd.h>

#include <File.h>
#include <String.h>
#include <Path.h>
#include "KeyboardSettings.h"

KeyboardSettings::KeyboardSettings()
{
	BPath path;
	BFile file;
	
	if (find_directory(B_USER_SETTINGS_DIRECTORY, &path) < B_OK)
		goto err;
	if (path.Append(kb_settings_file) < B_OK)
		goto err;
	if (file.SetTo(path.Path(), B_READ_ONLY) < B_OK)
		goto err;
	if (file.Read(&fSettings, sizeof(kb_settings)) != sizeof(kb_settings))
		goto err;

	fSettings.key_repeat_rate = max_c(20, min_c(fSettings.key_repeat_rate, 300));
	fSettings.key_repeat_delay = max_c((bigtime_t)250000,
		min_c(fSettings.key_repeat_delay, (bigtime_t)1000000));
		
	return;
err:
	fSettings.key_repeat_delay = kb_default_key_repeat_delay;
	fSettings.key_repeat_rate  = kb_default_key_repeat_rate;
}


KeyboardSettings::~KeyboardSettings()
{	
}


void
KeyboardSettings::SetKeyboardRepeatRate(int32 rate)
{
	fSettings.key_repeat_rate = max_c(20, min_c(rate, 300));
	Save();
}


void
KeyboardSettings::SetKeyboardRepeatDelay(bigtime_t delay)
{
	fSettings.key_repeat_delay = max_c((bigtime_t)250000,
		min_c(delay, (bigtime_t)1000000));
	Save();
}


void
KeyboardSettings::Save()
{
	BPath path;
	BFile file;
	
	if (find_directory(B_USER_SETTINGS_DIRECTORY, &path) < B_OK)
		return;
	if (path.Append(kb_settings_file) < B_OK)
		return;

	BString tempPath(path.Path());
	tempPath << ".tmp";

	status_t status = file.SetTo(tempPath.String(),
		B_WRITE_ONLY | B_CREATE_FILE | B_ERASE_FILE);
	if (status == B_OK) {
		if (file.Write(&fSettings, sizeof(kb_settings))
				!= (ssize_t)sizeof(kb_settings)) {
			status = B_IO_ERROR;
		}
	}
	if (status == B_OK)
		status = file.Sync();
	file.Unset();

	if (status == B_OK && rename(tempPath.String(), path.Path()) != 0)
		status = -errno;
	if (status != B_OK)
		unlink(tempPath.String());
}
