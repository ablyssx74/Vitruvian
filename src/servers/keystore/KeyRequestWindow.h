/*
 * Copyright 2012, Michael Lotz, mmlr@mlotz.ch. All Rights Reserved.
 * Distributed under the terms of the MIT License.
 */
#ifndef _KEY_REQUEST_WINDOW_H
#define _KEY_REQUEST_WINDOW_H


#include <Message.h>
#include <MessageRunner.h>
#include <Messenger.h>
#include <Window.h>


class KeyRequestView;


class KeyRequestWindow : public BWindow {
public:
									KeyRequestWindow();
virtual								~KeyRequestWindow();

virtual	bool						QuitRequested();
virtual	void						MessageReceived(BMessage* message);

		status_t					Start(const BString& keyringName,
										BMessenger target,
										BMessage* doneMessage);

private:
		void						_Send(status_t status);

		KeyRequestView*				fRequestView;
		BMessenger					fTarget;
		BMessage*					fDoneMessage;
		BMessageRunner*				fTimeoutRunner;
};


#endif // _KEY_REQUEST_WINDOW_H
