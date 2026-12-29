/*
 * The Effects tab: window effects of the compositing app_server (vos-compositor).
 */
#ifndef EFFECTS_SETTINGS_VIEW_H
#define EFFECTS_SETTINGS_VIEW_H


#include <View.h>


class BCheckBox;
class BSlider;


class EffectsSettingsView : public BView {
public:
								EffectsSettingsView(const char* name);

	virtual	void				AttachedToWindow();
	virtual	void				MessageReceived(BMessage* message);

			void				SetDefaults();
			void				Revert();
			bool				IsDefaultable() const;
			bool				IsRevertable() const;

	static	const int32			kEffects = 3;
	static	const int32			kOptions = 5;

private:
			// what the settings file holds
			struct Settings {
				bool			on[kEffects];
				int32			option[kOptions];

				bool			operator==(const Settings& other) const;
			};

	static	Settings			_Standard();
	static	Settings			_Read();
			Settings			_Shown() const;
			void				_Show(const Settings& settings);
			void				_Write(const Settings& settings);

			BCheckBox*			fEffect[kEffects];
			BSlider*			fOption[kOptions];
			Settings			fSaved;
			bool				fCompositing;
};


#endif	// EFFECTS_SETTINGS_VIEW_H
