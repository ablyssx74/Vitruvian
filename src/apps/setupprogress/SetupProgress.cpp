/*
 * Copyright 2026, The Vitruvian Project. All rights reserved.
 * Distributed under the terms of the MIT License.
 *
 * SetupProgress: a window that follows the work V\OS does by itself in the first minutes after an installation (the apps
 * that were chosen in the installer, the NVIDIA driver), so that a busy processor and network do not look like a fault.
 * It only shows what the jobs write: the log (every line as it comes, like a terminal) and the one-line status. The
 * jobs are vos-firstboot-apps and vos-nvidia-firstboot; the window is started at login by /usr/libexec/vos-setup-progress,
 * only when something is pending.
 *
 *   SetupProgress [--log FILE] [--status FILE] [--units "a.service b.service"] [--poll SECONDS]
 */


#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <Application.h>
#include <Button.h>
#include <File.h>
#include <Font.h>
#include <LayoutBuilder.h>
#include <MessageRunner.h>
#include <Screen.h>
#include <ScrollView.h>
#include <StatusBar.h>
#include <String.h>
#include <StringView.h>
#include <TextView.h>
#include <Window.h>


static const char* kSignature = "application/x-vnd.vos-SetupProgress";

static const char* kDefaultLog = "/var/log/vos/firstboot.log";
static const char* kDefaultStatus = "/var/log/vos/firstboot.status";
static const char* kDefaultUnits
	= "vos-firstboot-apps.service vos-nvidia-firstboot.service";
// The login-time notice and the job leave this when a restart is needed
static const char* kRestartMarker = "/run/vos-restart-for-nvidia";

static const int32 kMaxText = 256 * 1024;	// what the view keeps
static const off_t kFirstRead = 96 * 1024;	// of an older log, at the start

enum {
	MSG_POLL = 'poll',
	MSG_CLOSE = 'clos'
};


// What the jobs run: "running" while any of the units is working. A one-shot unit that works is "activating".
static bool
UnitsBusy(const char* units, bool* failed)
{
	BString command("systemctl show -p ActiveState --value ");
	command << units << " 2>/dev/null";
	FILE* pipe = popen(command.String(), "r");
	if (pipe == NULL)
		return true;	// cannot tell: do not claim to be finished

	bool busy = false;
	char line[64];
	if (failed != NULL)
		*failed = false;
	while (fgets(line, sizeof(line), pipe) != NULL) {
		if (strncmp(line, "activating", 10) == 0
			|| strncmp(line, "active", 6) == 0
			|| strncmp(line, "reloading", 9) == 0)
			busy = true;
		else if (failed != NULL && strncmp(line, "failed", 6) == 0)
			*failed = true;
	}
	pclose(pipe);
	return busy;
}


static bool
FileExists(const char* path)
{
	BFile file(path, B_READ_ONLY);
	return file.InitCheck() == B_OK;
}


// Text as a terminal would show it: no colour codes, a lone carriage return (a progress line that is rewritten) is a new
// line, a carriage return before a new line is nothing.
static void
CleanText(BString& text)
{
	BString out;
	const char* in = text.String();
	int32 length = text.Length();
	for (int32 i = 0; i < length; i++) {
		char c = in[i];
		if (c == 0x1b && i + 1 < length && in[i + 1] == '[') {
			i += 2;
			while (i < length && !(in[i] >= '@' && in[i] <= '~'))
				i++;
			continue;
		}
		if (c == '\r') {
			if (i + 1 < length && in[i + 1] == '\n')
				continue;
			c = '\n';
		}
		out.Append(&c, 1);
	}
	text = out;
}


// The percentage in a status line ("downloading 620.85.02: 42%"), or -1
static int32
PercentIn(const BString& text)
{
	int32 at = text.FindLast("%");
	if (at < 1)
		return -1;
	int32 start = at;
	while (start > 0 && text[start - 1] >= '0' && text[start - 1] <= '9')
		start--;
	if (start == at)
		return -1;
	int32 value = atoi(text.String() + start);
	return value > 100 ? -1 : value;
}


class SetupWindow : public BWindow {
public:
	SetupWindow(const BString& log, const BString& status,
		const BString& units, bigtime_t pollInterval)
		:
		BWindow(BRect(0, 0, 639, 439), "Setting up V\\OS", B_TITLED_WINDOW,
			B_NOT_ZOOMABLE | B_AUTO_UPDATE_SIZE_LIMITS),
		fLogPath(log),
		fStatusPath(status),
		fUnits(units),
		fOffset(0),
		fIdlePolls(0),
		fFinished(false),
		fRunner(NULL)
	{
		fHeading = new BStringView("heading", "Setting up your system");
		BFont bold(be_bold_font);
		bold.SetSize(bold.Size() * 1.25);
		fHeading->SetFont(&bold);

		fExplain = new BStringView("explain",
			"V\\OS is installing what you chose. This takes a few minutes: the "
			"computer may be busy, and that is normal.");
		fExplain2 = new BStringView("explain2",
			"You can keep working, or hide this window.");

		fBar = new BStatusBar("bar", "");
		fBar->SetBarHeight(14);
		fBar->SetMaxValue(100);

		fText = new BTextView("log");
		fText->MakeEditable(false);
		fText->SetStylable(false);
		fText->SetWordWrap(true);
		BFont fixed(be_fixed_font);
		fText->SetFontAndColor(&fixed);
		BScrollView* scroll = new BScrollView("scroll", fText, 0, false, true);
		scroll->SetExplicitMinSize(BSize(520, 220));

		fButton = new BButton("button", "Hide", new BMessage(MSG_CLOSE));

		BLayoutBuilder::Group<>(this, B_VERTICAL, B_USE_DEFAULT_SPACING)
			.SetInsets(B_USE_WINDOW_INSETS)
			.Add(fHeading)
			.Add(fExplain)
			.Add(fExplain2)
			.Add(fBar)
			.Add(scroll)
			.AddGroup(B_HORIZONTAL)
				.AddGlue()
				.Add(fButton)
				.End()
			.End();

		fButton->MakeDefault(true);
		CenterOnScreen();

		_Poll();
		BMessage poll(MSG_POLL);
		fRunner = new BMessageRunner(this, &poll, pollInterval);
	}

	~SetupWindow()
	{
		delete fRunner;
	}

	virtual void MessageReceived(BMessage* message)
	{
		switch (message->what) {
			case MSG_POLL:
				_Poll();
				break;
			case MSG_CLOSE:
				PostMessage(B_QUIT_REQUESTED);
				break;
			default:
				BWindow::MessageReceived(message);
		}
	}

	virtual bool QuitRequested()
	{
		be_app->PostMessage(B_QUIT_REQUESTED);
		return true;
	}

private:
	void _Poll()
	{
		_ReadLog();
		_ReadStatus();
		if (fFinished)
			return;

		// finished: none of the jobs has worked for a few polls in a row (the next job starts a moment after the last one)
		bool failed = false;
		if (UnitsBusy(fUnits.String(), &failed))
			fIdlePolls = 0;
		else if (++fIdlePolls >= 3)
			_Finish(failed);
	}

	void _ReadLog()
	{
		BFile file(fLogPath.String(), B_READ_ONLY);
		if (file.InitCheck() != B_OK)
			return;
		off_t size = 0;
		if (file.GetSize(&size) != B_OK)
			return;
		if (size < fOffset)
			fOffset = 0;		// the log was started again
		if (fOffset == 0 && size > kFirstRead)
			fOffset = size - kFirstRead;
		if (size == fOffset)
			return;

		size_t count = (size_t)(size - fOffset);
		char* buffer = new char[count + 1];
		ssize_t got = file.ReadAt(fOffset, buffer, count);
		if (got > 0) {
			fOffset += got;
			BString text;
			text.SetTo(buffer, got);
			CleanText(text);
			_Append(text);
		}
		delete[] buffer;
	}

	void _Append(const BString& text)
	{
		int32 length = fText->TextLength();
		if (length + text.Length() > kMaxText) {
			// keep the end: drop the oldest lines
			int32 drop = length + text.Length() - kMaxText / 2;
			BString all;
			const char* now = fText->Text();
			all.SetTo(now + (drop < length ? drop : length), length
				- (drop < length ? drop : length));
			int32 nl = all.FindFirst("\n");
			if (nl >= 0)
				all.Remove(0, nl + 1);
			fText->SetText(all.String());
		}
		fText->Insert(fText->TextLength(), text.String(), text.Length());
		int32 end = fText->TextLength();
		fText->Select(end, end);
		fText->ScrollToSelection();
	}

	void _ReadStatus()
	{
		BFile file(fStatusPath.String(), B_READ_ONLY);
		if (file.InitCheck() != B_OK)
			return;
		char buffer[256];
		ssize_t got = file.Read(buffer, sizeof(buffer) - 1);
		if (got <= 0)
			return;
		buffer[got] = '\0';
		BString status(buffer);
		status.Trim();
		int32 nl = status.FindFirst("\n");
		if (nl >= 0)
			status.Truncate(nl);
		fLastStatus = status;
		if (!fFinished) {
			fBar->SetText(status.String());
			int32 percent = PercentIn(status);
			if (percent >= 0)
				_SetBar(percent);
		}
	}

	void _SetBar(int32 percent)
	{
		fBar->Reset("", "");
		fBar->Update(percent);
	}

	void _Finish(bool unitFailed)
	{
		fFinished = true;
		// a job that never began (its unit failed, nothing was written) is not "everything is installed"
		bool failed = unitFailed || (fLastStatus.Length() == 0 && fOffset == 0)
			|| fLastStatus.IFindFirst("fail") >= 0
			|| fLastStatus.IFindFirst("no ") == 0
			|| fLastStatus.IFindFirst("waiting") >= 0
			|| fLastStatus.IFindFirst("cannot") >= 0;
		bool restart = FileExists(kRestartMarker);

		if (failed) {
			fHeading->SetText("Setup did not finish");
			fExplain->SetText("Something could not be installed. It is tried "
				"again at the next start; the lines below say what happened.");
			fExplain2->SetText("");
		} else if (restart) {
			fHeading->SetText("Setup is finished");
			fExplain->SetText("Restart the computer to start using the "
				"NVIDIA driver.");
			fExplain2->SetText("");
			_SetBar(100);
		} else {
			fHeading->SetText("Setup is finished");
			fExplain->SetText("Everything you chose is installed.");
			fExplain2->SetText("");
			_SetBar(100);
		}
		fButton->SetLabel("Close");
		delete fRunner;
		fRunner = NULL;
	}

	BString			fLogPath;
	BString			fStatusPath;
	BString			fUnits;
	BString			fLastStatus;
	off_t			fOffset;
	int32			fIdlePolls;
	bool			fFinished;
	BMessageRunner*	fRunner;

	BStringView*	fHeading;
	BStringView*	fExplain;
	BStringView*	fExplain2;
	BStatusBar*		fBar;
	BTextView*		fText;
	BButton*		fButton;
};


class SetupApp : public BApplication {
public:
	SetupApp()
		:
		BApplication(kSignature),
		fLog(kDefaultLog),
		fStatus(kDefaultStatus),
		fUnits(kDefaultUnits),
		fPoll(2)
	{
	}

	virtual void ArgvReceived(int32 argc, char** argv)
	{
		for (int32 i = 1; i + 1 < argc; i += 2) {
			if (strcmp(argv[i], "--log") == 0)
				fLog = argv[i + 1];
			else if (strcmp(argv[i], "--status") == 0)
				fStatus = argv[i + 1];
			else if (strcmp(argv[i], "--units") == 0)
				fUnits = argv[i + 1];
			else if (strcmp(argv[i], "--poll") == 0)
				fPoll = atoi(argv[i + 1]);
		}
		if (fPoll < 1)
			fPoll = 1;
	}

	virtual void ReadyToRun()
	{
		(new SetupWindow(fLog, fStatus, fUnits, fPoll * 1000000LL))->Show();
	}

private:
	BString	fLog;
	BString	fStatus;
	BString	fUnits;
	int32	fPoll;
};


int
main()
{
	SetupApp app;
	app.Run();
	return 0;
}
