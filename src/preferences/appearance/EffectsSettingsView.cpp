/*
 * The Effects tab: window effects of the compositing app_server (vos-compositor).
 *
 * app_server reads the settings file each time an effect starts, so a change counts at once.
 */


#include "EffectsSettingsView.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <math.h>

#include <Catalog.h>
#include <CheckBox.h>
#include <Font.h>
#include <FindDirectory.h>
#include <GroupLayout.h>
#include <GroupView.h>
#include <LayoutBuilder.h>
#include <Path.h>
#include <Slider.h>
#include <StringView.h>
#include <Window.h>

#include "AppearanceWindow.h"


#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "EffectsSettingsView"


static const uint32 kMsgChanged = 'efch';
static const uint32 kMsgFold = 'effo';


// The effects, and their adjustments as they are in the settings file. app_server has the same standard values.
static const struct {
	const char*	setting;
	const char*	label;
} kEffectList[EffectsSettingsView::kEffects] = {
	{ "drag_transparency", B_TRANSLATE_MARK("See-through windows while dragging") },
	{ "wobbly", B_TRANSLATE_MARK("Wobbly windows") },
	{ "magic_lamp", B_TRANSLATE_MARK("Magic lamp minimize") }
};

static const struct {
	int32		effect;
	const char*	setting;
	const char*	label;
	const char*	low;
	const char*	high;
	int32		lowest, highest, standard;
} kOptionList[EffectsSettingsView::kOptions] = {
	{ 0, "drag_opacity", B_TRANSLATE_MARK("Opacity while dragging"), B_TRANSLATE_MARK("Clear"),
		B_TRANSLATE_MARK("Solid"), 20, 95, 70 },
	{ 1, "wobbly_stiffness", B_TRANSLATE_MARK("Stiffness"), B_TRANSLATE_MARK("Soft"),
		B_TRANSLATE_MARK("Firm"), 0, 100, 50 },
	{ 1, "wobbly_wobbliness", B_TRANSLATE_MARK("Wobbliness"), B_TRANSLATE_MARK("Settles quickly"),
		B_TRANSLATE_MARK("Keeps swinging"), 0, 100, 50 },
	{ 2, "magic_lamp_speed", B_TRANSLATE_MARK("Speed"), B_TRANSLATE_MARK("Slow"),
		B_TRANSLATE_MARK("Fast"), 0, 100, 50 },
	{ 2, "magic_lamp_width", B_TRANSLATE_MARK("Width of the funnel's end"), B_TRANSLATE_MARK("Narrow"),
		B_TRANSLATE_MARK("Wide"), 8, 200, 44 }
};


// The little triangle that folds an effect's adjustments out and in.
class Latch : public BView {
public:
	Latch(BView* target)
		:
		BView("latch", B_WILL_DRAW),
		fTarget(target),
		fOpen(false)
	{
		const float size = ceilf(be_plain_font->Size());
		SetExplicitSize(BSize(size + 4, size + 4));
		SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
		SetLowUIColor(B_PANEL_BACKGROUND_COLOR);
		target->Hide();
	}

	virtual void Draw(BRect)
	{
		const BRect r = Bounds().InsetByCopy(4, 4);
		const float x = (r.left + r.right) / 2, y = (r.top + r.bottom) / 2, half = r.Width() / 2;
		SetHighUIColor(B_PANEL_TEXT_COLOR);
		if (fOpen) {
			FillTriangle(BPoint(x - half, y - half / 2), BPoint(x + half, y - half / 2),
				BPoint(x, y + half * 0.75f));
		} else {
			FillTriangle(BPoint(x - half / 2, y - half), BPoint(x - half / 2, y + half),
				BPoint(x + half * 0.75f, y));
		}
	}

	virtual void MouseDown(BPoint)
	{
		fOpen = !fOpen;
		if (fOpen)
			fTarget->Show();
		else
			fTarget->Hide();
		Invalidate();
	}

private:
	BView*	fTarget;
	bool	fOpen;
};


// The compositing app_server leaves its process id in the session's runtime folder.
static bool
compositor_running()
{
	const char* formats[] = { "/run/user/%d/vos-composite", "/tmp/vos-composite-%d" };
	for (int i = 0; i < 2; i++) {
		char path[96];
		snprintf(path, sizeof(path), formats[i], (int)getuid());
		FILE* file = fopen(path, "r");
		if (file == NULL)
			continue;
		int pid = 0;
		const bool read = fscanf(file, "%d", &pid) == 1;
		fclose(file);
		if (read && pid > 0 && (kill(pid, 0) == 0 || errno == EPERM))
			return true;
	}
	return false;
}


static bool
settings_path(BPath& path)
{
	return find_directory(B_USER_SETTINGS_DIRECTORY, &path) == B_OK
		&& path.Append("vos_composite_effects") == B_OK;
}


bool
EffectsSettingsView::Settings::operator==(const Settings& other) const
{
	for (int32 i = 0; i < kEffects; i++) {
		if (on[i] != other.on[i])
			return false;
	}
	for (int32 i = 0; i < kOptions; i++) {
		if (option[i] != other.option[i])
			return false;
	}
	return true;
}


EffectsSettingsView::EffectsSettingsView(const char* name)
	:
	BView(name, 0),
	fSaved(_Read()),
	fCompositing(compositor_running())
{
	SetViewUIColor(B_PANEL_BACKGROUND_COLOR);

	BLayoutBuilder::Group<> layout(this, B_VERTICAL, B_USE_SMALL_SPACING);
	layout.SetInsets(B_USE_WINDOW_SPACING);

	for (int32 effect = 0; effect < kEffects; effect++) {
		fEffect[effect] = new BCheckBox(kEffectList[effect].setting,
			B_TRANSLATE_NOCOLLECT(kEffectList[effect].label), new BMessage(kMsgChanged));
		fEffect[effect]->SetEnabled(fCompositing);

		BGroupView* options = new BGroupView(B_VERTICAL, B_USE_SMALL_SPACING);
		options->GroupLayout()->SetInsets(be_plain_font->Size() * 2.5f, 0, 0, B_USE_SMALL_SPACING);
		for (int32 i = 0; i < kOptions; i++) {
			if (kOptionList[i].effect != effect)
				continue;
			fOption[i] = new BSlider(kOptionList[i].setting, B_TRANSLATE_NOCOLLECT(kOptionList[i].label),
				new BMessage(kMsgChanged), kOptionList[i].lowest, kOptionList[i].highest, B_HORIZONTAL);
			fOption[i]->SetLimitLabels(B_TRANSLATE_NOCOLLECT(kOptionList[i].low),
				B_TRANSLATE_NOCOLLECT(kOptionList[i].high));
			fOption[i]->SetEnabled(fCompositing);
			options->AddChild(fOption[i]);
		}

		BGroupView* row = new BGroupView(B_HORIZONTAL, B_USE_SMALL_SPACING);
		BLayoutBuilder::Group<>(row)
			.Add(new Latch(options))
			.Add(fEffect[effect])
			.AddGlue();
		layout.Add(row).Add(options);
	}
	_Show(fSaved);

	if (!fCompositing) {
		layout.AddStrut(B_USE_DEFAULT_SPACING)
			.Add(new BStringView("note",
				B_TRANSLATE("Effects need the V\\OS Compositor, which is not running.")));
	}
	layout.AddGlue();
}


void
EffectsSettingsView::AttachedToWindow()
{
	for (int32 i = 0; i < kEffects; i++)
		fEffect[i]->SetTarget(this);
	for (int32 i = 0; i < kOptions; i++)
		fOption[i]->SetTarget(this);
}


void
EffectsSettingsView::MessageReceived(BMessage* message)
{
	if (message->what != kMsgChanged) {
		BView::MessageReceived(message);
		return;
	}
	_Write(_Shown());
	Window()->PostMessage(kMsgUpdate);
}


void
EffectsSettingsView::SetDefaults()
{
	if (!IsDefaultable())
		return;
	_Show(_Standard());
	_Write(_Standard());
}


void
EffectsSettingsView::Revert()
{
	if (!IsRevertable())
		return;
	_Show(fSaved);
	_Write(fSaved);
}


bool
EffectsSettingsView::IsDefaultable() const
{
	return fCompositing && !(_Shown() == _Standard());
}


bool
EffectsSettingsView::IsRevertable() const
{
	return fCompositing && !(_Shown() == fSaved);
}


EffectsSettingsView::Settings
EffectsSettingsView::_Standard()
{
	Settings settings;
	for (int32 i = 0; i < kEffects; i++)
		settings.on[i] = false;
	for (int32 i = 0; i < kOptions; i++)
		settings.option[i] = kOptionList[i].standard;
	return settings;
}


EffectsSettingsView::Settings
EffectsSettingsView::_Read()
{
	Settings settings = _Standard();
	BPath path;
	if (!settings_path(path))
		return settings;
	FILE* file = fopen(path.Path(), "r");
	if (file == NULL)
		return settings;
	char line[128];
	while (fgets(line, sizeof(line), file) != NULL) {
		char* value = strchr(line, '=');
		if (value == NULL)
			continue;
		*value++ = '\0';
		for (int32 i = 0; i < kEffects; i++) {
			if (strcmp(line, kEffectList[i].setting) == 0)
				settings.on[i] = atoi(value) == 1;
		}
		for (int32 i = 0; i < kOptions; i++) {
			if (strcmp(line, kOptionList[i].setting) != 0)
				continue;
			const int32 number = atoi(value);
			settings.option[i] = number < kOptionList[i].lowest ? kOptionList[i].lowest
				: number > kOptionList[i].highest ? kOptionList[i].highest : number;
		}
	}
	fclose(file);
	return settings;
}


EffectsSettingsView::Settings
EffectsSettingsView::_Shown() const
{
	Settings settings;
	for (int32 i = 0; i < kEffects; i++)
		settings.on[i] = fEffect[i]->Value() == B_CONTROL_ON;
	for (int32 i = 0; i < kOptions; i++)
		settings.option[i] = fOption[i]->Value();
	return settings;
}


void
EffectsSettingsView::_Show(const Settings& settings)
{
	for (int32 i = 0; i < kEffects; i++)
		fEffect[i]->SetValue(settings.on[i] ? B_CONTROL_ON : B_CONTROL_OFF);
	for (int32 i = 0; i < kOptions; i++)
		fOption[i]->SetValue(settings.option[i]);
}


void
EffectsSettingsView::_Write(const Settings& settings)
{
	BPath path;
	if (!settings_path(path))
		return;
	FILE* file = fopen(path.Path(), "w");
	if (file == NULL)
		return;
	for (int32 i = 0; i < kEffects; i++)
		fprintf(file, "%s=%d\n", kEffectList[i].setting, settings.on[i] ? 1 : 0);
	for (int32 i = 0; i < kOptions; i++)
		fprintf(file, "%s=%d\n", kOptionList[i].setting, (int)settings.option[i]);
	fclose(file);
}
