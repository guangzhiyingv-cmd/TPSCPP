#include "MultiplayerSessionsSubsystem.h"
#include "OnlineSubsystemUtils.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemTypes.h"
#if WITH_ROOM_STEAM
THIRD_PARTY_INCLUDES_START
#include "steam/steam_api.h"
THIRD_PARTY_INCLUDES_END

namespace
{
// Read only the result for our SteamAPICall. The OSS continues pumping Steam callbacks.
template<typename TResult, typename TComplete>
FTSTicker::FDelegateHandle AwaitSteam(SteamAPICall_t Call, TComplete Complete)
{
	return FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Call, Complete = MoveTemp(Complete)](float) {
		auto* Utils = SteamUtils();
		bool Failed = false;
		TResult Result{};
		if (Utils && Call != k_uAPICallInvalid && !Utils->IsAPICallCompleted(Call, &Failed)) return true;
		const bool OK = Utils && Call != k_uAPICallInvalid && !Failed &&
			Utils->GetAPICallResult(Call, &Result, sizeof(Result), TResult::k_iCallback, &Failed) && !Failed;
		Complete(OK, Result);
		return false;
	}), .05f);
}
}
#endif

bool UMultiplayerSessionsSubsystem::FindSteamRoomByCode(const FString& Code, TFunction<void(bool, uint64)> Complete)
{
#if WITH_ROOM_STEAM
	auto* OSS = Online::GetSubsystem(GetWorld());
	if (!OSS || OSS->GetSubsystemName() != TEXT("STEAM")) return false;
	auto* Match = SteamMatchmaking();
	if (!Match || !SteamUtils()) { Complete(false, 0); return true; }
	const FString Lookup = RoomLookupKey(Code);
	Match->AddRequestLobbyListStringFilter("RoomLookup_s", TCHAR_TO_UTF8(*Lookup), k_ELobbyComparisonEqual);
	const FString Build = LexToString(GetBuildUniqueId());
	Match->AddRequestLobbyListStringFilter("BUILDID", TCHAR_TO_UTF8(*Build), k_ELobbyComparisonEqual);
	Match->AddRequestLobbyListDistanceFilter(k_ELobbyDistanceFilterWorldwide);
	Match->AddRequestLobbyListResultCountFilter(1);
	SteamRequest = AwaitSteam<LobbyMatchList_t>(Match->RequestLobbyList(), [Complete = MoveTemp(Complete), Lookup](bool OK, const LobbyMatchList_t& Result) {
		auto* API = SteamMatchmaking();
		uint64 Id = 0;
		if (OK && API && Result.m_nLobbiesMatching)
		{
			const CSteamID Lobby = API->GetLobbyByIndex(0);
			const FString Pool = UTF8_TO_TCHAR(API->GetLobbyData(Lobby, "RoomPool_s"));
			if ((Pool == TEXT("TPSPublic") || Pool == TEXT("TPSPrivate")) &&
				Lookup == UTF8_TO_TCHAR(API->GetLobbyData(Lobby, "RoomLookup_s"))) Id = Lobby.ConvertToUint64();
		}
		Complete(OK && API, Id);
	});
	return true;
#else
	return false;
#endif
}

void UMultiplayerSessionsSubsystem::JoinSteamRoom(uint64 Id)
{
#if WITH_ROOM_STEAM
	if (auto* Match = SteamMatchmaking())
	{
		// Keep the target until completion so subsystem teardown can also leave an in-flight join.
		JoinedCodeLobby = Id;
		SteamRequest = AwaitSteam<LobbyEnter_t>(Match->JoinLobby(CSteamID(Id)), [this, Id](bool OK, const LobbyEnter_t& Result) {
			auto* API = SteamMatchmaking();
			if (OK && API && Result.m_ulSteamIDLobby == Id && Result.m_EChatRoomEnterResponse == k_EChatRoomEnterResponseSuccess)
			{
				const CSteamID Lobby(Id);
				FString Host = UTF8_TO_TCHAR(API->GetLobbyData(Lobby, "P2PADDR"));
				Host.RemoveFromStart(TEXT("steam."));
				const FString Port = UTF8_TO_TCHAR(API->GetLobbyData(Lobby, "P2PPORT"));
				int32 Number = 0;
				if (Host == LexToString(API->GetLobbyOwner(Lobby).ConvertToUint64()) &&
					LexTryParseString(Number, *Port) && Number >= 0 && Number <= 65535 && Port == LexToString(Number))
				{
					CodeAddress = FString::Printf(TEXT("steam.%s:%d"), *Host, Number);
					MultiplayerOnJoinSessionComplete.Broadcast(EOnJoinSessionCompleteResult::Success);
					return;
				}
				UE_LOG(LogTemp, Warning, TEXT("Steam code lobby returned invalid listen-server endpoint"));
			}
			LeaveCodeLobby();
			MultiplayerOnJoinSessionComplete.Broadcast(EOnJoinSessionCompleteResult::UnknownError);
		});
		return;
	}
#endif
	MultiplayerOnJoinSessionComplete.Broadcast(EOnJoinSessionCompleteResult::UnknownError);
}

void UMultiplayerSessionsSubsystem::LeaveCodeLobby()
{
#if WITH_ROOM_STEAM
	if (JoinedCodeLobby && SteamMatchmaking()) SteamMatchmaking()->LeaveLobby(CSteamID(JoinedCodeLobby));
#endif
	JoinedCodeLobby = 0;
	CodeAddress.Reset();
}
