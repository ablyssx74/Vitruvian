/*
 * Copyright 2026, Dario Casalinuovo. All rights reserved.
 * Copyright 2013,	Jérôme DUVAL.
 * All rights reserved. Distributed under the terms of the MIT license.
 */


#include "EULAWindow.h"

#include <Application.h>
#include <Box.h>
#include <Button.h>
#include <Catalog.h>
#include <LayoutBuilder.h>
#include <LayoutUtils.h>
#include <Roster.h>
#include <ScrollView.h>
#include <SpaceLayoutItem.h>

#include "StatelessApps.h"
#include "tracker_private.h"

static const uint32 kMsgAgree = 'agre';
static const uint32 kMsgNext = 'next';

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "InstallerApp"


EULAWindow::EULAWindow()
	:
	BWindow(BRect(), B_TRANSLATE("README"), B_MODAL_WINDOW_LOOK, B_NORMAL_WINDOW_FEEL,
		B_NOT_ZOOMABLE | B_NOT_MINIMIZABLE | B_AUTO_UPDATE_SIZE_LIMITS)
{
	BString infoText;
	if (stateless_install_available()) {
		infoText << B_TRANSLATE(
			"Welcome to the Stateless V\\OS Installer (unofficial).\n\n");
		infoText << B_TRANSLATE(
			"This is not the official V\\OS. Stateless V\\OS is an unofficial "
			"experiment with A/B partitioning, a read-only system and a "
			"different kernel and scheduler, built on V\\OS (v-os.dev). The "
			"V\\OS project does not make or support it.\n\n");
		infoText << B_TRANSLATE(
			"Stateless V\\OS is beta software. Installing it erases the disk "
			"you choose, so please back up anything important before you "
			"continue.\n\n");
		infoText << B_TRANSLATE(
			"1)   Disk. You choose one whole disk. The Installer lays it "
			"out for the stateless system: a boot partition, two system "
			"slots (A and B, so an upgrade can be tried and rolled back) and "
			"one data partition for your files and settings. Everything on "
			"the disk is erased.\n\n");
		infoText << B_TRANSLATE(
			"2)   Boot loader. GRUB is installed on the disk's boot "
			"partition for UEFI computers. It does not add other operating "
			"systems to the boot menu.\n\n");
		infoText << B_TRANSLATE(
			"3)   Account. You will create the first user account during the "
			"installation. The Advanced tab holds the file system, the "
			"root password and a firmware boot entry.\n\n");
		infoText << B_TRANSLATE(
			"4)   Apps. The Apps tab lists recommended apps, all checked. "
			"They are downloaded the first time the new system starts, so "
			"it needs a network connection then. Uncheck the ones you do "
			"not want; more can be installed later with the Store, the "
			"Package Manager or Ablyss Package Manager.");
	} else {
		infoText << B_TRANSLATE(
			"Welcome to the V\\OS Installer (unofficial build).\n\n");
		infoText << B_TRANSLATE(
			"V\\OS is beta software. Installing it can result in the loss of "
			"data, so please back up anything important before you continue.\n\n");
		infoText << B_TRANSLATE(
			"1)   Partitioning. Choose \"Guided partitioning\" to let the "
			"Installer prepare a disk for you, or \"Manual (DriveSetup)\" to "
			"use DriveSetup directly. Partitions you change or format lose "
			"their contents.\n\n");
		infoText << B_TRANSLATE(
			"2)   Boot loader. The Installer installs GRUB for you and lets "
			"you choose UEFI, legacy BIOS or both. Other operating systems "
			"found on the disks are offered after the V\\OS entries, and "
			"the Advanced tab's checkbox turns that off.\n\n");
		infoText << B_TRANSLATE(
			"3)   Account. You will create the first user account during the "
			"installation. The Advanced tab holds swap, boot loader, other "
			"operating systems and root password options.");
	}

	BTextView* textView = new BTextView("eula", be_plain_font, NULL, B_WILL_DRAW);
	textView->SetInsets(10, 10, 10, 10);
	textView->MakeEditable(false);
	textView->MakeSelectable(false);
	textView->SetText(infoText);

	BScrollView* scrollView = new BScrollView("eulaScroll",
		textView, B_WILL_DRAW, false, true);

	BButton* cancelButton = new BButton(B_TRANSLATE("Quit"),
		new BMessage(B_QUIT_REQUESTED));
	cancelButton->SetTarget(be_app);

	BButton* continueButton = new BButton(B_TRANSLATE("Continue"),
		new BMessage(kMsgAgree));
	continueButton->SetTarget(be_app);
	continueButton->MakeDefault(true);

	if (!be_roster->IsRunning(kTrackerSignature))
		SetWorkspaces(B_ALL_WORKSPACES);

	BLayoutBuilder::Group<>(this, B_VERTICAL, B_USE_DEFAULT_SPACING)
		.SetInsets(B_USE_WINDOW_SPACING)
		.Add(scrollView)
		.AddGroup(B_HORIZONTAL, B_USE_ITEM_SPACING)
			.AddGlue()
			.Add(cancelButton)
			.Add(continueButton);

	font_height fontHeight;
	be_plain_font->GetHeight(&fontHeight);
	const float lineHeight = fontHeight.ascent + fontHeight.descent;
	GetLayout()->SetExplicitSize(BSize(be_plain_font->StringWidth("M") * 60, lineHeight * 20));
	CenterOnScreen();
	Show();
}


bool
EULAWindow::QuitRequested()
{
	be_app->PostMessage(kMsgNext);
	return true;
}
