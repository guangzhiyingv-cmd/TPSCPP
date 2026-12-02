#include "MultiplayerSessionsSubsystem.h"
#include "Async/Async.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemUtils.h"
#include "Misc/SecureHash.h"
#if WITH_ROOM_STEAM
THIRD_PARTY_INCLUDES_START
#include "steam/steam_api.h"
THIRD_PARTY_INCLUDES_END

class FSteamRoomInvite
{
  public:
	explicit FSteamRoomInvite(UMultiplayerSessionsSubsystem *InOwner)
	    : Owner(InOwner), Callback(this, &FSteamRoomInvite::Accepted)
	{
	}

  private:
	void Accepted(GameRichPresenceJoinRequested_t *Message)
	{
		FString Code;
		if (!FParse::Value(UTF8_TO_TCHAR(Message->m_rgchConnect), TEXT("+TPSRoom="), Code))
			return;
		AsyncTask(ENamedThreads::GameThread, [Weak = Owner, Code]() {
			if (auto *Service = Weak.Get())
				Service->OnRoomInvite.Broadcast(Code);
		});
	}
	TWeakObjectPtr<UMultiplayerSessionsSubsystem> Owner;
	CCallback<FSteamRoomInvite, GameRichPresenceJoinRequested_t> Callback;
};
#endif

FString UMultiplayerSessionsSubsystem::RoomLookupKey(const FString &RoomCode)
{
	return FMD5::HashAnsiString(*RoomCode);
}

void UMultiplayerSessionsSubsystem::EnableRoomInvites()
{
#if WITH_ROOM_STEAM
	auto *OSS = Online::GetSubsystem(GetWorld());
	if (!SteamInvite && OSS && OSS->GetSubsystemName() == TEXT("STEAM") && SteamFriends())
		SteamInvite = MakeShared<FSteamRoomInvite>(this);
#endif
}

bool UMultiplayerSessionsSubsystem::ShowRoomInvite(const FString &RoomCode)
{
#if WITH_ROOM_STEAM
	if (SteamInvite && SteamFriends() && SteamUtils() && SteamUtils()->IsOverlayEnabled())
	{
		const FString Connect = TEXT("+TPSRoom=") + RoomCode;
		SteamFriends()->ActivateGameOverlayInviteDialogConnectString(TCHAR_TO_UTF8(*Connect));
		return true;
	}
#endif
	return false;
}

void UMultiplayerSessionsSubsystem::Deinitialize()
{
	FTSTicker::GetCoreTicker().RemoveTicker(SteamRequest);
	LeaveCodeLobby();
	SteamInvite.Reset();
	Super::Deinitialize();
}
