// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Interfaces/OnlineSessionInterface.h"

#include "MultiplayerSessionsSubsystem.generated.h"

// Typedefs to work around preprocessor comma issues in delegate macros
typedef const TArray<FOnlineSessionSearchResult>& FMultiplayerSessionResults;
typedef EOnJoinSessionCompleteResult::Type FJoinSessionResult;

DECLARE_MULTICAST_DELEGATE_OneParam(FMultiplayerOnCreateSessionComplete, bool);
DECLARE_MULTICAST_DELEGATE_TwoParams(FMultiplayerOnFindSessionsComplete, bool, FMultiplayerSessionResults);
DECLARE_MULTICAST_DELEGATE_OneParam(FMultiplayerOnJoinSessionComplete, FJoinSessionResult);
DECLARE_MULTICAST_DELEGATE_OneParam(FMultiplayerOnDestroySessionComplete, bool);

UCLASS()
class MULTIPLAYERSESSIONS_API UMultiplayerSessionsSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    UMultiplayerSessionsSubsystem();
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;

    virtual void Deinitialize() override;
    static FString RoomLookupKey(const FString& RoomCode);
    void EnableRoomInvites();
    bool ShowRoomInvite(const FString& RoomCode);
    DECLARE_MULTICAST_DELEGATE_OneParam(FRoomInvite,const FString&);
    FRoomInvite OnRoomInvite;

    // ---- Public API ----
    void CreateSession(int32 NumPublicConnections, FString MatchType, bool bPrivate = false, FString RoomCode = {});
    void FindSessions(int32 MaxSearchResults, FString RoomCode = {}, bool bRoomsOnly = false);
    void JoinSession(const FOnlineSessionSearchResult& SessionResult);
    bool HasRoomSession() const;
    bool FindSteamRoomByCode(const FString& Code, TFunction<void(bool, uint64)> Complete);
    void JoinSteamRoom(uint64 Lobby);
    bool ResolveRoomAddress(FString& Address) const;
    bool IsSteamCodeGuest() const { return JoinedCodeLobby != 0; }
    void DestroySession();
    void StartSession() {}
    IOnlineSessionPtr GetSessionInterface() const { return SessionInterface; }

    // Public broadcast delegates (bind to these from outside)
    FMultiplayerOnCreateSessionComplete MultiplayerOnCreateSessionComplete;
    FMultiplayerOnFindSessionsComplete MultiplayerOnFindSessionsComplete;
    FMultiplayerOnJoinSessionComplete MultiplayerOnJoinSessionComplete;
    FMultiplayerOnDestroySessionComplete MultiplayerOnDestroySessionComplete;

protected:
    // OSS callbacks
    void OnCreateSessionComplete(FName SessionName, bool bWasSuccessful);
    void OnFindSessionsComplete(bool bWasSuccessful);
    void OnJoinSessionComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result);
    void OnDestroySessionComplete(FName SessionName, bool bWasSuccessful);

private:
    TSharedPtr<class FSteamRoomInvite> SteamInvite;
    void LeaveCodeLobby();
    uint64 JoinedCodeLobby = 0;
    FString CodeAddress;
    FTSTicker::FDelegateHandle SteamRequest;
    // Delegate handles
    FDelegateHandle CreateSessionCompleteDelegateHandle;
    FDelegateHandle FindSessionsCompleteDelegateHandle;
    FDelegateHandle JoinSessionCompleteDelegateHandle;
    FDelegateHandle DestroySessionCompleteDelegateHandle;

    // OSS delegate objects
    FOnCreateSessionCompleteDelegate CreateSessionCompleteDelegate;
    FOnFindSessionsCompleteDelegate FindSessionsCompleteDelegate;
    FOnJoinSessionCompleteDelegate JoinSessionCompleteDelegate;
    FOnDestroySessionCompleteDelegate DestroySessionCompleteDelegate;

    // Cached OSS objects
    IOnlineSessionPtr SessionInterface;
    TSharedPtr<FOnlineSessionSettings> LastSessionSettings;
    TSharedPtr<FOnlineSessionSearch> LastSessionSearch;

    // Pending creation state (deferred until after DestroySession completes)
    bool bCreateSessionOnDestroy{false};
    int32 PendingNumPublicConnections{0};
    FString PendingMatchType;
    bool bPendingPrivate = false;
    FString PendingCode;
};
