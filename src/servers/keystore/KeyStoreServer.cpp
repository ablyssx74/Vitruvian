/*
 * Copyright 2012, Michael Lotz, mmlr@mlotz.ch. All Rights Reserved.
 * Distributed under the terms of the MIT License.
 */


#include "KeyStoreServer.h"

#include <sys/stat.h>

#include "AppAccessRequestWindow.h"
#include "KeyRequestWindow.h"
#include "Keyring.h"
#include "SecretServiceBridge.h"
#include "VosCrypto.h"

#include <KeyStoreDefs.h>
#include <MessagePrivate.h>

#include <Directory.h>
#include <File.h>
#include <Entry.h>
#include <FindDirectory.h>
#include <Path.h>
#include <Roster.h>
#include <String.h>

#include <new>

#include <errno.h>
#include <stdio.h>
#include <unistd.h>


using namespace BPrivate;


static const char* kMasterKeyringName = "Master";
static const char* kKeyringKeysIdentifier = "Keyrings";

static const uint32 kKeyStoreFormatVersion = 1;

static const uint32 kMsgPromptDone = 'ksPD';

static const uint32 kFlagGetKey						= 0x0001;
static const uint32 kFlagEnumerateKeys				= 0x0002;
static const uint32 kFlagAddKey						= 0x0004;
static const uint32 kFlagRemoveKey					= 0x0008;
static const uint32 kFlagAddKeyring					= 0x0010;
static const uint32 kFlagRemoveKeyring				= 0x0020;
static const uint32 kFlagEnumerateKeyrings			= 0x0040;
static const uint32 kFlagSetUnlockKey				= 0x0080;
static const uint32 kFlagRemoveUnlockKey			= 0x0100;
static const uint32 kFlagAddKeyringsToMaster		= 0x0200;
static const uint32 kFlagRemoveKeyringsFromMaster	= 0x0400;
static const uint32 kFlagEnumerateMasterKeyrings	= 0x0800;
static const uint32 kFlagQueryLockState				= 0x1000;
static const uint32 kFlagLockKeyring				= 0x2000;
static const uint32 kFlagEnumerateApplications		= 0x4000;
static const uint32 kFlagRemoveApplications			= 0x8000;

static const uint32 kDefaultAppFlags = kFlagGetKey | kFlagEnumerateKeys
	| kFlagAddKey | kFlagRemoveKey | kFlagAddKeyring | kFlagRemoveKeyring
	| kFlagEnumerateKeyrings | kFlagSetUnlockKey | kFlagRemoveUnlockKey
	| kFlagAddKeyringsToMaster | kFlagRemoveKeyringsFromMaster
	| kFlagEnumerateMasterKeyrings | kFlagQueryLockState | kFlagLockKeyring
	| kFlagEnumerateApplications | kFlagRemoveApplications;


KeyStoreServer::KeyStoreServer()
	:
	BApplication(kKeyStoreServerSignature),
	fMasterKeyring(NULL),
	fKeyrings(20),
	fSecretService(NULL),
	fParkedMessages(20),
	fPromptOpen(false),
	fReplaying(false),
	fRefusedStatus(B_OK),
	fOneShotGrants(5)
{
	BPath path;
	if (find_directory(B_USER_SETTINGS_DIRECTORY, &path) != B_OK)
		return;

	BDirectory settingsDir(path.Path());
	path.Append("system");
	if (!settingsDir.Contains(path.Path()))
		settingsDir.CreateDirectory(path.Path(), NULL);

	settingsDir.SetTo(path.Path());
	path.Append("keystore");
	if (!settingsDir.Contains(path.Path()))
		settingsDir.CreateDirectory(path.Path(), NULL);

	settingsDir.SetTo(path.Path());
	path.Append("keystore_database");

	fKeyStorePath = path.Path();
	fKeyStoreFile.SetTo(path.Path(), B_READ_WRITE
		| (settingsDir.Contains(path.Path()) ? 0 : B_CREATE_FILE));
	chmod(path.Path(), S_IRUSR | S_IWUSR);

	_ReadKeyStoreDatabase();

	if (fMasterKeyring == NULL) {
		fMasterKeyring = new(std::nothrow) Keyring(kMasterKeyringName);
		fKeyrings.BinaryInsert(fMasterKeyring, &Keyring::Compare);
	}

	fSecretService = new SecretServiceBridge();
	if (fSecretService->Start() != B_OK)
		fprintf(stderr, "keystore_server: Secret Service bridge not started\n");
}


KeyStoreServer::~KeyStoreServer()
{
	if (fSecretService != NULL) {
		fSecretService->Stop();
		delete fSecretService;
	}
}


KeyStoreServer::PromptNeed::PromptNeed()
	:
	kind(kNone),
	flags(0),
	appFlags(0),
	appIsNew(false),
	appWasUpdated(false)
{
}


bool
KeyStoreServer::PromptNeed::Matches(const PromptNeed& other) const
{
	if (kind != other.kind || keyring != other.keyring)
		return false;

	return kind != kApp || (signature == other.signature
		&& path == other.path && flags == other.flags);
}


void
KeyStoreServer::MessageReceived(BMessage* message)
{
	if (message->what == kMsgPromptDone) {
		_HandlePromptDone(message);
		return;
	}

	_HandleParked(message);
}


bool
KeyStoreServer::_HandleParked(BMessage* message)
{
	if (message->what == kMsgBridgeAccess)
		return _HandleBridgeAccess(message);

	return _HandleMessage(message);
}


// Returns true if the message was parked until a prompt completes; it is
// then not replied to yet.
bool
KeyStoreServer::_HandleMessage(BMessage* message)
{
	BMessage reply;
	status_t result = B_UNSUPPORTED;
	app_info callingAppInfo;

	// Calls from our own team come from the Secret Service bridge, which
	// has already checked the D-Bus caller.
	bool fromBridge = BMessage::Private(message).SenderTeam() == Team();

	uint32 accessFlags = _AccessFlagsFor(message->what);
	if (accessFlags == 0)
		message->what = 0;

	if (message->what != 0) {
		result = _ResolveCallingApp(*message, callingAppInfo);
		if (result != B_OK)
			message->what = 0;
	}

	// Resolve the keyring for the relevant messages.
	Keyring* keyring = NULL;
	switch (message->what) {
		case KEY_STORE_GET_KEY:
		case KEY_STORE_GET_NEXT_KEY:
		case KEY_STORE_ADD_KEY:
		case KEY_STORE_REMOVE_KEY:
		case KEY_STORE_IS_KEYRING_UNLOCKED:
		case KEY_STORE_LOCK_KEYRING:
		case KEY_STORE_SET_UNLOCK_KEY:
		case KEY_STORE_REMOVE_UNLOCK_KEY:
		case KEY_STORE_ADD_KEYRING_TO_MASTER:
		case KEY_STORE_REMOVE_KEYRING_FROM_MASTER:
		case KEY_STORE_GET_NEXT_APPLICATION:
		case KEY_STORE_REMOVE_APPLICATION:
		case KEY_STORE_ADD_KEYRING:
		case KEY_STORE_REMOVE_KEYRING:
		case KEY_STORE_GET_NEXT_KEYRING:
		{
			BString keyringName;
			if (message->FindString("keyring", &keyringName) != B_OK)
				keyringName = "";
			if (message->what == KEY_STORE_ADD_KEYRING
				|| message->what == KEY_STORE_GET_NEXT_KEYRING) {
				keyringName = "";
			}

			keyring = _FindKeyring(keyringName);
			if (keyring == NULL) {
				result = B_BAD_VALUE;
				message->what = 0;
					// So that we don't do anything in the second switch.
				break;
			}

			switch (message->what) {
				case KEY_STORE_GET_KEY:
				case KEY_STORE_GET_NEXT_KEY:
				case KEY_STORE_ADD_KEY:
				case KEY_STORE_REMOVE_KEY:
				case KEY_STORE_SET_UNLOCK_KEY:
				case KEY_STORE_REMOVE_UNLOCK_KEY:
				case KEY_STORE_ADD_KEYRING_TO_MASTER:
				case KEY_STORE_GET_NEXT_APPLICATION:
				case KEY_STORE_REMOVE_APPLICATION:
				{
					// These need keyring access to do anything.
					status_t unlockResult = B_OK;
					while (!keyring->IsUnlocked()) {
						unlockResult = _UnlockOrPark(*keyring, message);
						if (unlockResult != B_OK)
							break;
					}
					if (unlockResult == B_WOULD_BLOCK)
						return true;
					if (unlockResult != B_OK) {
						result = unlockResult;
						message->what = 0;
						break;
					}

					status_t validateResult = B_OK;
					if (!fromBridge) {
						BPath appPath(&callingAppInfo.ref);
						validateResult = _ValidateOrPark(*keyring,
							callingAppInfo.signature, appPath.Path(),
							accessFlags, message);
					}
					if (validateResult == B_WOULD_BLOCK)
						return true;
					if (validateResult != B_OK) {
						result = validateResult;
						message->what = 0;
					}

					break;
				}

				case KEY_STORE_IS_KEYRING_UNLOCKED:
				case KEY_STORE_GET_NEXT_KEYRING:
					// Queries that reveal no key material need no grant.
					break;

				default:
				{
					// Management commands are granted on the master keyring.
					status_t unlockResult = B_OK;
					while (!fMasterKeyring->IsUnlocked()) {
						unlockResult = _UnlockOrPark(*fMasterKeyring, message);
						if (unlockResult != B_OK)
							break;
					}
					status_t validateResult = unlockResult;
					if (validateResult == B_OK && !fromBridge) {
						BPath appPath(&callingAppInfo.ref);
						validateResult = _ValidateOrPark(*fMasterKeyring,
							callingAppInfo.signature, appPath.Path(),
							accessFlags, message);
					}
					if (validateResult == B_WOULD_BLOCK)
						return true;
					if (validateResult != B_OK) {
						result = validateResult;
						message->what = 0;
					}

					break;
				}
			}

			break;
		}
	}

	switch (message->what) {
		case KEY_STORE_GET_KEY:
		{
			BString identifier;
			if (message->FindString("identifier", &identifier) != B_OK) {
				result = B_BAD_VALUE;
				break;
			}

			bool secondaryIdentifierOptional;
			if (message->FindBool("secondaryIdentifierOptional",
					&secondaryIdentifierOptional) != B_OK) {
				secondaryIdentifierOptional = false;
			}

			BString secondaryIdentifier;
			if (message->FindString("secondaryIdentifier",
					&secondaryIdentifier) != B_OK) {
				secondaryIdentifier = "";
				secondaryIdentifierOptional = true;
			}

			BMessage keyMessage;
			result = keyring->FindKey(identifier, secondaryIdentifier,
				secondaryIdentifierOptional, &keyMessage);
			if (result == B_OK)
				reply.AddMessage("key", &keyMessage);

			break;
		}

		case KEY_STORE_GET_NEXT_KEY:
		{
			BKeyType type;
			BKeyPurpose purpose;
			uint32 cookie;
			if (message->FindUInt32("type", (uint32*)&type) != B_OK
				|| message->FindUInt32("purpose", (uint32*)&purpose) != B_OK
				|| message->FindUInt32("cookie", &cookie) != B_OK) {
				result = B_BAD_VALUE;
				break;
			}

			BMessage keyMessage;
			result = keyring->FindKey(type, purpose, cookie, keyMessage);
			if (result == B_OK) {
				cookie++;
				reply.AddUInt32("cookie", cookie);
				reply.AddMessage("key", &keyMessage);
			}

			break;
		}

		case KEY_STORE_ADD_KEY:
		{
			BMessage keyMessage;
			BString identifier;
			if (message->FindMessage("key", &keyMessage) != B_OK
				|| keyMessage.FindString("identifier", &identifier) != B_OK) {
				result = B_BAD_VALUE;
				break;
			}

			BString secondaryIdentifier;
			if (keyMessage.FindString("secondaryIdentifier",
					&secondaryIdentifier) != B_OK) {
				secondaryIdentifier = "";
			}

			result = keyring->AddKey(identifier, secondaryIdentifier, keyMessage);
			if (result == B_OK)
				_WriteKeyStoreDatabase();

			break;
		}

		case KEY_STORE_REMOVE_KEY:
		{
			BMessage keyMessage;
			BString identifier;
			if (message->FindMessage("key", &keyMessage) != B_OK
				|| keyMessage.FindString("identifier", &identifier) != B_OK) {
				result = B_BAD_VALUE;
				break;
			}

			result = keyring->RemoveKey(identifier, keyMessage);
			if (result == B_OK)
				_WriteKeyStoreDatabase();

			break;
		}

		case KEY_STORE_ADD_KEYRING:
		{
			BMessage keyMessage;
			BString keyring;
			if (message->FindString("keyring", &keyring) != B_OK) {
				result = B_BAD_VALUE;
				break;
			}

			result = _AddKeyring(keyring);
			if (result == B_OK)
				_WriteKeyStoreDatabase();

			break;
		}

		case KEY_STORE_REMOVE_KEYRING:
		{
			BString keyringName;
			if (message->FindString("keyring", &keyringName) != B_OK)
				keyringName = "";

			result = _RemoveKeyring(keyringName);
			if (result == B_OK)
				_WriteKeyStoreDatabase();

			break;
		}

		case KEY_STORE_GET_NEXT_KEYRING:
		{
			uint32 cookie;
			if (message->FindUInt32("cookie", &cookie) != B_OK) {
				result = B_BAD_VALUE;
				break;
			}

			keyring = fKeyrings.ItemAt(cookie);
			if (keyring == NULL) {
				result = B_ENTRY_NOT_FOUND;
				break;
			}

			cookie++;
			reply.AddUInt32("cookie", cookie);
			reply.AddString("keyring", keyring->Name());
			result = B_OK;
			break;
		}

		case KEY_STORE_IS_KEYRING_UNLOCKED:
		{
			reply.AddBool("unlocked", keyring->IsUnlocked());
			result = B_OK;
			break;
		}

		case KEY_STORE_LOCK_KEYRING:
		{
			keyring->Lock();
			result = B_OK;
			break;
		}

		case KEY_STORE_SET_UNLOCK_KEY:
		{
			BMessage keyMessage;
			if (message->FindMessage("key", &keyMessage) != B_OK) {
				result = B_BAD_VALUE;
				break;
			}

			result = keyring->SetUnlockKey(keyMessage);
			if (result == B_OK)
				_WriteKeyStoreDatabase();

			// TODO: Update the key in the master if this keyring was added.
			break;
		}

		case KEY_STORE_REMOVE_UNLOCK_KEY:
		{
			result = keyring->RemoveUnlockKey();
			if (result == B_OK)
				_WriteKeyStoreDatabase();

			break;
		}

		case KEY_STORE_ADD_KEYRING_TO_MASTER:
		case KEY_STORE_REMOVE_KEYRING_FROM_MASTER:
		{
			// We also need access to the master keyring.
			while (!fMasterKeyring->IsUnlocked()) {
				status_t unlockResult = _UnlockOrPark(*fMasterKeyring,
					message);
				if (unlockResult == B_WOULD_BLOCK)
					return true;
				if (unlockResult != B_OK) {
					result = unlockResult;
					message->what = 0;
					break;
				}
			}

			if (message->what == 0)
				break;

			BString secondaryIdentifier = keyring->Name();
			BMessage keyMessage = keyring->UnlockKey();
			keyMessage.RemoveName("identifier");
			keyMessage.AddString("identifier", kKeyringKeysIdentifier);
			keyMessage.RemoveName("secondaryIdentifier");
			keyMessage.AddString("secondaryIdentifier", secondaryIdentifier);

			switch (message->what) {
				case KEY_STORE_ADD_KEYRING_TO_MASTER:
					result = fMasterKeyring->AddKey(kKeyringKeysIdentifier,
						secondaryIdentifier, keyMessage);
					break;

				case KEY_STORE_REMOVE_KEYRING_FROM_MASTER:
					result = fMasterKeyring->RemoveKey(kKeyringKeysIdentifier,
						keyMessage);
					break;
			}

			if (result == B_OK)
				_WriteKeyStoreDatabase();

			break;
		}

		case KEY_STORE_GET_NEXT_APPLICATION:
		{
			uint32 cookie;
			if (message->FindUInt32("cookie", &cookie) != B_OK) {
				result = B_BAD_VALUE;
				break;
			}

			BString signature;
			BString path;
			result = keyring->GetNextApplication(cookie, signature, path);
			if (result != B_OK)
				break;

			reply.AddUInt32("cookie", cookie);
			reply.AddString("signature", signature);
			reply.AddString("path", path);
			result = B_OK;
			break;
		}

		case KEY_STORE_REMOVE_APPLICATION:
		{
			const char* signature = NULL;
			const char* path = NULL;

			if (message->FindString("signature", &signature) != B_OK) {
				result = B_BAD_VALUE;
				break;
			}

			if (message->FindString("path", &path) != B_OK)
				path = NULL;

			result = keyring->RemoveApplication(signature, path);
			if (result == B_OK)
				_WriteKeyStoreDatabase();

			break;
		}

		case 0:
		{
			// Just the error case from above.
			break;
		}

		default:
		{
			printf("unknown message received: %" B_PRIu32 " \"%.4s\"\n",
				message->what, (const char*)&message->what);
			break;
		}
	}

	if (message->IsSourceWaiting()) {
		if (result == B_OK)
			reply.what = KEY_STORE_SUCCESS;
		else {
			reply.what = KEY_STORE_RESULT;
			reply.AddInt32("result", result);
		}

		message->SendReply(&reply);
	}

	return false;
}


status_t
KeyStoreServer::_ReadKeyStoreDatabase()
{
	BMessage keystore;
	status_t result = keystore.Unflatten(&fKeyStoreFile);
	if (result != B_OK) {
		printf("failed to read keystore database\n");
		off_t size = 0;
		if (fKeyStoreFile.GetSize(&size) == B_OK && size > 0) {
			BString corruptPath(fKeyStorePath);
			corruptPath << ".corrupt";
			if (rename(fKeyStorePath.String(), corruptPath.String()) != 0)
				return result;
		}
		_WriteKeyStoreDatabase();
			// Reinitializes the database.
		return result;
	}

	int32 index = 0;
	BMessage keyringData;
	while (keystore.FindMessage("keyrings", index++, &keyringData) == B_OK) {
		Keyring* keyring = new(std::nothrow) Keyring();
		if (keyring == NULL) {
			printf("no memory for allocating keyring\n");
			break;
		}

		status_t result = keyring->ReadFromMessage(keyringData);
		if (result != B_OK) {
			printf("failed to read keyring from data\n");
			delete keyring;
			continue;
		}

		if (strcmp(keyring->Name(), kMasterKeyringName) == 0)
			fMasterKeyring = keyring;

		fKeyrings.BinaryInsert(keyring, &Keyring::Compare);
	}

	return B_OK;
}


status_t
KeyStoreServer::_WriteKeyStoreDatabase()
{
	BMessage keystore;
	keystore.AddUInt32("format", kKeyStoreFormatVersion);

	for (int32 i = 0; i < fKeyrings.CountItems(); i++) {
		Keyring* keyring = fKeyrings.ItemAt(i);
		if (keyring == NULL)
			continue;

		BMessage keyringData;
		status_t result = keyring->WriteToMessage(keyringData);
		if (result != B_OK)
			return result;

		keystore.AddMessage("keyrings", &keyringData);
	}

	BString tempPath(fKeyStorePath);
	tempPath << ".tmp";
	BFile tempFile;
	status_t result = tempFile.SetTo(tempPath.String(),
		B_READ_WRITE | B_CREATE_FILE | B_ERASE_FILE);
	if (result != B_OK)
		return result;

	chmod(tempPath.String(), S_IRUSR | S_IWUSR);
	result = keystore.Flatten(&tempFile);
	if (result >= B_OK)
		result = tempFile.Sync();
	if (result < B_OK) {
		unlink(tempPath.String());
		return result;
	}
	tempFile.Unset();

	if (rename(tempPath.String(), fKeyStorePath.String()) != 0) {
		unlink(tempPath.String());
		return errno != 0 ? errno : B_ERROR;
	}

	return fKeyStoreFile.SetTo(fKeyStorePath.String(), B_READ_WRITE);
}


uint32
KeyStoreServer::_AccessFlagsFor(uint32 command) const
{
	switch (command) {
		case KEY_STORE_GET_KEY:
			return kFlagGetKey;
		case KEY_STORE_GET_NEXT_KEY:
			return kFlagEnumerateKeys;
		case KEY_STORE_ADD_KEY:
			return kFlagAddKey;
		case KEY_STORE_REMOVE_KEY:
			return kFlagRemoveKey;
		case KEY_STORE_ADD_KEYRING:
			return kFlagAddKeyring;
		case KEY_STORE_REMOVE_KEYRING:
			return kFlagRemoveKeyring;
		case KEY_STORE_GET_NEXT_KEYRING:
			return kFlagEnumerateKeyrings;
		case KEY_STORE_SET_UNLOCK_KEY:
			return kFlagSetUnlockKey;
		case KEY_STORE_REMOVE_UNLOCK_KEY:
			return kFlagRemoveUnlockKey;
		case KEY_STORE_ADD_KEYRING_TO_MASTER:
			return kFlagAddKeyringsToMaster;
		case KEY_STORE_REMOVE_KEYRING_FROM_MASTER:
			return kFlagRemoveKeyringsFromMaster;
		case KEY_STORE_GET_NEXT_MASTER_KEYRING:
			return kFlagEnumerateMasterKeyrings;
		case KEY_STORE_IS_KEYRING_UNLOCKED:
			return kFlagQueryLockState;
		case KEY_STORE_LOCK_KEYRING:
			return kFlagLockKeyring;
		case KEY_STORE_GET_NEXT_APPLICATION:
			return kFlagEnumerateApplications;
		case KEY_STORE_REMOVE_APPLICATION:
			return kFlagRemoveApplications;
	}

	return 0;
}


const char*
KeyStoreServer::_AccessStringFor(uint32 accessFlag) const
{
	switch (accessFlag) {
		case kFlagGetKey:
			return "Get keys from the keyring.";
		case kFlagEnumerateKeys:
			return "Enumerate and get keys from the keyring.";
		case kFlagAddKey:
			return "Add keys to the keyring.";
		case kFlagRemoveKey:
			return "Remove keys from the keyring.";
		case kFlagAddKeyring:
			return "Add new keyrings.";
		case kFlagRemoveKeyring:
			return "Remove keyrings.";
		case kFlagEnumerateKeyrings:
			return "Enumerate the available keyrings.";
		case kFlagSetUnlockKey:
			return "Set the unlock key of the keyring.";
		case kFlagRemoveUnlockKey:
			return "Remove the unlock key of the keyring.";
		case kFlagAddKeyringsToMaster:
			return "Add the keyring key to the master keyring.";
		case kFlagRemoveKeyringsFromMaster:
			return "Remove the keyring key from the master keyring.";
		case kFlagEnumerateMasterKeyrings:
			return "Enumerate keyrings added to the master keyring.";
		case kFlagQueryLockState:
			return "Query the lock state of the keyring.";
		case kFlagLockKeyring:
			return "Lock the keyring.";
		case kFlagEnumerateApplications:
			return "Enumerate the applications of the keyring.";
		case kFlagRemoveApplications:
			return "Remove applications from the keyring.";
	}

	return NULL;
}


bool
KeyStoreServer::_HandleBridgeAccess(BMessage* message)
{
	status_t result = B_NOT_ALLOWED;
	BString keyringName;
	BString signature;
	BString path;
	if (BMessage::Private(message).SenderTeam() == Team()
		&& message->FindString("keyring", &keyringName) == B_OK
		&& message->FindString("signature", &signature) == B_OK
		&& message->FindString("path", &path) == B_OK) {
		Keyring* keyring = _FindKeyring(keyringName);
		if (keyring == NULL)
			result = B_BAD_VALUE;
		else {
			result = B_OK;
			while (!keyring->IsUnlocked()) {
				result = _UnlockOrPark(*keyring, message);
				if (result != B_OK)
					break;
			}
			if (result == B_OK) {
				result = _ValidateOrPark(*keyring, signature.String(),
					path.String(), kFlagEnumerateKeys, message);
			}
			if (result == B_WOULD_BLOCK)
				return true;
		}
	}

	BMessage reply;
	reply.AddInt32("status", result);
	message->SendReply(&reply);
	return false;
}


status_t
KeyStoreServer::_ResolveCallingApp(const BMessage& message,
	app_info& callingAppInfo) const
{
	team_id callingTeam = BMessage::Private(const_cast<BMessage&>(message))
		.SenderTeam();
	if (callingTeam < 0)
		return B_NOT_ALLOWED;

	status_t result = be_roster->GetRunningAppInfo(callingTeam,
		&callingAppInfo);
	if (result != B_OK)
		return result;

	// Do some sanity checks.
	if (callingAppInfo.team != callingTeam)
		return B_NOT_ALLOWED;

	return B_OK;
}


status_t
KeyStoreServer::_ValidateAppAccess(Keyring& keyring, const char* signature,
	const char* pathString, uint32 accessFlags, PromptNeed& need)
{
	BMessage appMessage;
	status_t result = keyring.FindApplication(signature, pathString,
		appMessage);
	if (result != B_OK && result != B_ENTRY_NOT_FOUND)
		return result;

	// Entries written before the digest existed hold the path here and
	// compare as updated, which prompts once.
	char digest[65];
	if (vos_Sha256File(pathString, digest) != 0)
		return B_NOT_ALLOWED;
	BString checksum = digest;

	bool appIsNew = false;
	bool appWasUpdated = false;
	uint32 appFlags = 0;
	BString appSum = "";
	if (result == B_OK) {
		if (appMessage.FindUInt32("flags", &appFlags) != B_OK
			|| appMessage.FindString("checksum", &appSum) != B_OK) {
			appIsNew = true;
			appFlags = 0;
		} else if (appSum != checksum) {
			appWasUpdated = true;
			appFlags = 0;
		}
	} else
		appIsNew = true;

	if ((accessFlags & appFlags) == accessFlags)
		return B_OK;

	need.kind = PromptNeed::kApp;
	need.keyring = keyring.Name();
	need.signature = signature;
	need.path = pathString;
	need.checksum = checksum;
	need.flags = accessFlags;
	need.appFlags = appFlags;
	need.appIsNew = appIsNew;
	need.appWasUpdated = appWasUpdated;

	if (_HasOneShotGrant(need))
		return B_OK;

	return B_WOULD_BLOCK;
}


bool
KeyStoreServer::_HasOneShotGrant(const PromptNeed& need) const
{
	for (int32 i = 0; i < fOneShotGrants.CountItems(); i++) {
		if (fOneShotGrants.ItemAt(i)->Matches(need))
			return true;
	}

	return false;
}


status_t
KeyStoreServer::_ValidateOrPark(Keyring& keyring, const char* signature,
	const char* path, uint32 accessFlags, BMessage* message)
{
	PromptNeed need;
	status_t result = _ValidateAppAccess(keyring, signature, path, accessFlags,
		need);
	if (result != B_WOULD_BLOCK)
		return result;

	return _ParkOrFail(message, need);
}


status_t
KeyStoreServer::_UnlockOrPark(Keyring& keyring, BMessage* message)
{
	PromptNeed need;
	status_t result = _UnlockKeyring(keyring, need);
	if (result != B_WOULD_BLOCK)
		return result;

	return _ParkOrFail(message, need);
}


// Queues the message behind the open prompt, opening one for this need if
// none is open. Returns B_WOULD_BLOCK once parked.
status_t
KeyStoreServer::_ParkOrFail(BMessage* message, const PromptNeed& need)
{
	// The prompt for this very need just ended without a grant.
	if (fReplaying && fRefusedPrompt.Matches(need))
		return fRefusedStatus;

	if (!fPromptOpen) {
		status_t result = _OpenPrompt(need);
		if (result != B_OK)
			return result;
	}

	if (message == CurrentMessage())
		message = DetachCurrentMessage();

	if (!fParkedMessages.AddItem(message)) {
		// Out of memory: the message cannot be answered later.
		BMessage reply(KEY_STORE_RESULT);
		reply.AddInt32("result", B_NO_MEMORY);
		message->SendReply(&reply);
		delete message;
	}

	return B_WOULD_BLOCK;
}


status_t
KeyStoreServer::_OpenPrompt(const PromptNeed& need)
{
	BMessage* done = new(std::nothrow) BMessage(kMsgPromptDone);
	if (done == NULL)
		return B_NO_MEMORY;

	status_t result;
	if (need.kind == PromptNeed::kKey) {
		KeyRequestWindow* window = new(std::nothrow) KeyRequestWindow();
		if (window == NULL) {
			delete done;
			return B_NO_MEMORY;
		}

		result = window->Start(need.keyring, BMessenger(this), done);
		if (result != B_OK) {
			delete window;
			return result;
		}
	} else {
		AppAccessRequestWindow* window
			= new(std::nothrow) AppAccessRequestWindow(need.keyring,
				need.signature, need.path, _AccessStringFor(need.flags),
				need.appIsNew, need.appWasUpdated);
		if (window == NULL) {
			delete done;
			return B_NO_MEMORY;
		}

		result = window->Start(BMessenger(this), done);
		if (result != B_OK) {
			delete window;
			return result;
		}
	}

	fPromptOpen = true;
	fOpenPrompt = need;
	return B_OK;
}


void
KeyStoreServer::_HandlePromptDone(BMessage* message)
{
	PromptNeed need = fOpenPrompt;
	fPromptOpen = false;
	fOpenPrompt = PromptNeed();

	int32 status;
	if (message->FindInt32("status", &status) != B_OK)
		status = B_CANCELED;

	PromptNeed refused;
	status_t refusedStatus = B_OK;
	Keyring* keyring = _FindKeyring(need.keyring);

	if (need.kind == PromptNeed::kKey) {
		BMessage keyMessage;
		if (status != B_OK
			|| message->FindMessage("key", &keyMessage) != B_OK) {
			if (status == B_OK)
				status = B_ERROR;
			refused = need;
			refusedStatus = status;
		} else if (keyring != NULL && !keyring->IsUnlocked()) {
			// A wrong passphrase leaves the keyring locked.
			keyring->Unlock(&keyMessage);
		}
	} else if (need.kind == PromptNeed::kApp) {
		bool allowAlways = false;
		message->FindBool("allowAlways", &allowAlways);
		if (status != B_OK) {
			refused = need;
			refusedStatus = status;
		} else if (allowAlways && keyring != NULL) {
			BMessage appMessage;
			appMessage.AddString("path", need.path);
			appMessage.AddUInt32("flags", need.appFlags | need.flags);
			appMessage.AddString("checksum", need.checksum);

			keyring->RemoveApplication(need.signature, need.path);
			if (keyring->AddApplication(need.signature, appMessage) == B_OK)
				_WriteKeyStoreDatabase();
		} else if (!allowAlways) {
			PromptNeed* grant = new(std::nothrow) PromptNeed(need);
			if (grant != NULL && !fOneShotGrants.AddItem(grant))
				delete grant;
		}
	}

	fRefusedPrompt = refused;
	fRefusedStatus = refusedStatus;
	fReplaying = true;

	MessageList parked(fParkedMessages.CountItems());
	for (int32 i = 0; i < fParkedMessages.CountItems(); i++)
		parked.AddItem(fParkedMessages.ItemAt(i));
	fParkedMessages.MakeEmpty();

	for (int32 i = 0; i < parked.CountItems(); i++) {
		BMessage* parkedMessage = parked.ItemAt(i);
		if (!_HandleParked(parkedMessage))
			delete parkedMessage;
	}

	fReplaying = false;
	fRefusedPrompt = PromptNeed();
	fOneShotGrants.MakeEmpty();
}


Keyring*
KeyStoreServer::_FindKeyring(const BString& name) const
{
	if (name.IsEmpty() || name == kMasterKeyringName)
		return fMasterKeyring;

	return fKeyrings.BinarySearchByKey(name, &Keyring::Compare);
}


status_t
KeyStoreServer::_AddKeyring(const BString& name)
{
	if (_FindKeyring(name) != NULL)
		return B_NAME_IN_USE;

	Keyring* keyring = new(std::nothrow) Keyring(name);
	if (keyring == NULL)
		return B_NO_MEMORY;

	if (!fKeyrings.BinaryInsert(keyring, &Keyring::Compare)) {
		delete keyring;
		return B_ERROR;
	}

	return B_OK;
}


status_t
KeyStoreServer::_RemoveKeyring(const BString& name)
{
	Keyring* keyring = _FindKeyring(name);
	if (keyring == NULL)
		return B_ENTRY_NOT_FOUND;

	if (keyring == fMasterKeyring) {
		// The master keyring can't be removed.
		return B_NOT_ALLOWED;
	}

	return fKeyrings.RemoveItem(keyring) ? B_OK : B_ERROR;
}


status_t
KeyStoreServer::_UnlockKeyring(Keyring& keyring, PromptNeed& need)
{
	if (!keyring.HasUnlockKey())
		return keyring.Unlock(NULL);

	// If we are accessing a keyring that has been added to master access we
	// get the key from the master keyring and unlock with that.
	BMessage keyMessage;
	if (&keyring != fMasterKeyring && fMasterKeyring->IsUnlocked()) {
		if (fMasterKeyring->FindKey(kKeyringKeysIdentifier, keyring.Name(),
				false, &keyMessage) == B_OK) {
			// We found a key for this keyring, try to unlock with it.
			if (keyring.Unlock(&keyMessage) == B_OK)
				return B_OK;
		}
	}

	// No key, the user has to be asked.
	need.kind = PromptNeed::kKey;
	need.keyring = keyring.Name();
	return B_WOULD_BLOCK;
}


int
main(int argc, char* argv[])
{
	KeyStoreServer* app = new(std::nothrow) KeyStoreServer();
	if (app == NULL)
		return 1;

	app->Run();
	delete app;
	return 0;
}
