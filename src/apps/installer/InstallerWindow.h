/*
 * Copyright 2009-2010, Stephan Aßmus <superstippi@gmx.de>
 * Copyright 2005, Jérôme DUVAL
 * Copyright 2026, Dario Casalinuovo <b.vitruvio@gmail.com>.
 * All rights reserved. Distributed under the terms of the MIT License.
 */
#ifndef INSTALLER_WINDOW_H
#define INSTALLER_WINDOW_H


#include <String.h>
#include <Window.h>


class BBox;
class BButton;
class BCardLayout;
class BCheckBox;
class BMenu;
class BMenuBar;
class BMenuField;
class BMenuItem;
class BPopUpMenu;
class BStatusBar;
class BStringView;
class BTextControl;
class BTextView;
class WorkerThread;
class AppsListView;
class BMessageRunner;
class PartitionMenuItem;
class BButton;


enum InstallStatus {
	kReadyForInstall,
	kInstalling,
	kFinished
};


class InstallerWindow : public BWindow {
public:
								InstallerWindow(bool setupMode = false);
	virtual						~InstallerWindow();

	virtual	void				MessageReceived(BMessage* message);
	virtual	bool				QuitRequested();

private:
			void				_ScanPartitions();
			void				_UpdateControls();
			void				_FinishSetup();
			void				_UpdateAdvancedEnabled();
			void				_UpdatePasswordStatus();
			bool				_ValidateSetup(BString& errorOut);
			BString				_ComposeSetupConf();
			void				_SetCopyEngineCancelSemaphore(sem_id id,
									bool alreadyLocked = false);
			void				_QuitCopyEngine(bool askUser);
			void				_LaunchDriveSetup();
			void				_RebuildBootloaderMenu();
			void				_ClearPlan();
			BString				_ComposeSummary(const char* targetLabel,
									bool inPlace);
			void				_ReadBootloaderChoice();
			void				_ReadSwapChoice();
			void				_UpdateSwapControls();
			int64				_SwapSizeMiB() const;
			bool				_SwapSizeOk() const;

			// The stateless, A/B layout: whole-disk target, Apps tab.
			void				_ScanDisks();
			BView*				_BuildAppsTab();
			void				_UpdateNetwork();
			void				_UpdateAppsSummary();
			BString				_SelectedAppIds(int32* count, int32* mib);
			void				_BeginStatelessInstall(
									PartitionMenuItem* item);
			void				_SetInstallLocked(bool locked);

			BMenu*				fDestMenu;
			BMenuField*			fDestMenuField;

			BMenuBar*			fMenuBar;
			BMenu*				fToolsMenu;
			BMenu*				fBootloaderMenu;
			BMenuItem*			fBootloaderSetupItem;
			BPopUpMenu*			fBootloaderChoiceMenu;
			BMenuField*			fBootloaderField;
			BPopUpMenu*			fSwapChoiceMenu;
			BMenuField*			fSwapField;
			BTextControl*		fSwapSizeField;
			BCheckBox*			fNvramCheck;
			BCheckBox*			fKeepSshCheck;
			BButton*			fLaunchDriveSetupButton;
			BButton*			fTargetSetupButton;

			BTextControl*		fHostnameField;
			BTextControl*		fFullNameField;
			BTextControl*		fUserField;
			BTextControl*		fPasswordField;
			BTextControl*		fConfirmField;
			BCheckBox*			fSudoCheck;
			BCheckBox*			fAutologinCheck;
			BCheckBox*			fAdvancedCheck;
			BTextControl*		fRootPasswordField;
			BTextControl*		fRootConfirmField;
			BStringView*		fPasswordStatus;

			BCardLayout*		fStatusCard;
			BStatusBar*			fProgressBar;
			BButton*			fInstallButton;
			BButton*			fQuitButton;

			bool				fSetupMode;
			bool				fStatelessMode;
			InstallStatus		fInstallStatus;

			WorkerThread*		fWorkerThread;
			sem_id				fCopyEngineCancelSemaphore;

			// Partition plan built by the target-setup dialog; applied
			// by the helper only after the final confirmation.
			BString				fPlanText;
			BString				fBootloaderChoice;
			bool				fBootloaderExplicit;
			// "part:<devnode>", "plan", "file" or "none".
			BString				fSwapChoice;
			bool				fSwapExplicit;
			BString				fSwapFileSizeText;
			BString				fPlanSwapHint;
			int64				fPlanSwapHintMiB;
			int64				fPlanSwapMiB;

			BPopUpMenu*			fFsMenu;
			BMenuField*			fFsField;
			BStringView*		fFsNote;
			BStringView*		fEraseNote;
			AppsListView*		fAppsList;
			BStringView*		fAppsNote;
			BStringView*		fAppsTotal;
			BButton*			fAppsAllButton;
			BButton*			fAppsNoneButton;
			BMessageRunner*		fNetRunner;
			bool				fHasNetwork;
			bool				fNetworkKnown;
};


#endif // INSTALLER_WINDOW_H
