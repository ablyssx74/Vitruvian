/*
 * Copyright 2012, Michael Lotz, mmlr@mlotz.ch. All Rights Reserved.
 * Distributed under the terms of the MIT License.
 */
#ifndef _KEY_STORE_SERVER_H
#define _KEY_STORE_SERVER_H


#include <Application.h>
#include <File.h>
#include <Key.h>
#include <ObjectList.h>
#include <String.h>


struct app_info;
class Keyring;
class SecretServiceBridge;

typedef BObjectList<Keyring, true> KeyringList;


class KeyStoreServer : public BApplication {
public:
									KeyStoreServer();
virtual								~KeyStoreServer();

virtual	void						MessageReceived(BMessage* message);

private:
		struct PromptNeed {
			enum Kind {
				kNone,
				kKey,
				kApp
			};

			Kind						kind;
			BString						keyring;
			BString						signature;
			BString						path;
			BString						checksum;
			uint32						flags;
			uint32						appFlags;
			bool						appIsNew;
			bool						appWasUpdated;

										PromptNeed();
			bool						Matches(const PromptNeed& other) const;
		};

		typedef BObjectList<BMessage> MessageList;

		bool						_HandleMessage(BMessage* message);
		void						_HandlePromptDone(BMessage* message);
		bool						_HandleParked(BMessage* message);
		status_t					_ParkOrFail(BMessage* message,
										const PromptNeed& need);
		status_t					_OpenPrompt(const PromptNeed& need);
		status_t					_UnlockOrPark(Keyring& keyring,
										BMessage* message);
		status_t					_ValidateOrPark(Keyring& keyring,
										const char* signature,
										const char* path, uint32 accessFlags,
										BMessage* message);
		bool						_HasOneShotGrant(
										const PromptNeed& need) const;

		status_t					_ReadKeyStoreDatabase();
		status_t					_WriteKeyStoreDatabase();

		uint32						_AccessFlagsFor(uint32 command) const;
		const char*					_AccessStringFor(uint32 accessFlag) const;
		bool						_HandleBridgeAccess(BMessage* message);
		status_t					_ResolveCallingApp(const BMessage& message,
										app_info& callingAppInfo) const;

		status_t					_ValidateAppAccess(Keyring& keyring,
										const char* signature,
										const char* path, uint32 accessFlags,
										PromptNeed& need);

		Keyring*					_FindKeyring(const BString& name) const;

		status_t					_AddKeyring(const BString& name);
		status_t					_RemoveKeyring(const BString& name);

		status_t					_UnlockKeyring(Keyring& keyring,
										PromptNeed& need);

		Keyring*					fMasterKeyring;
		KeyringList					fKeyrings;
		BFile						fKeyStoreFile;
		BString						fKeyStorePath;
		SecretServiceBridge*		fSecretService;

		MessageList					fParkedMessages;
		bool						fPromptOpen;
		PromptNeed					fOpenPrompt;
		bool						fReplaying;
		PromptNeed					fRefusedPrompt;
		status_t					fRefusedStatus;
		BObjectList<PromptNeed, true> fOneShotGrants;
};


#endif // _KEY_STORE_SERVER_H
