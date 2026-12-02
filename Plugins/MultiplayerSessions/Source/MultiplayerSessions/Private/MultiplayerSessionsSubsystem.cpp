// Fill out your copyright notice in the Description page of Project Settings.

#include "MultiplayerSessionsSubsystem.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemUtils.h"
#include "OnlineSessionSettings.h"
#include "Online/OnlineSessionNames.h"
#include "Engine/LocalPlayer.h"

UMultiplayerSessionsSubsystem::UMultiplayerSessionsSubsystem()
    : CreateSessionCompleteDelegate(FOnCreateSessionCompleteDelegate::CreateUObject(this, &ThisClass::OnCreateSessionComplete))
    , FindSessionsCompleteDelegate(FOnFindSessionsCompleteDelegate::CreateUObject(this, &ThisClass::OnFindSessionsComplete))
    , JoinSessionCompleteDelegate(FOnJoinSessionCompleteDelegate::CreateUObject(this, &ThisClass::OnJoinSessionComplete))
    , DestroySessionCompleteDelegate(FOnDestroySessionCompleteDelegate::CreateUObject(this, &ThisClass::OnDestroySessionComplete))
{
    }

void UMultiplayerSessionsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    IOnlineSubsystem* Subsystem = Online::GetSubsystem(GetWorld());
    if (Subsystem)
    {
        SessionInterface = Subsystem->GetSessionInterface();
    }
}

// ========================================================================
// CreateSession
// ========================================================================

void UMultiplayerSessionsSubsystem::CreateSession(int32 NumPublicConnections, FString MatchType, bool bPrivate, FString RoomCode)
{
    if (!SessionInterface.IsValid())
    {
        MultiplayerOnCreateSessionComplete.Broadcast(false);
        return;
    }

    // If a session already exists, defer creation until after it is destroyed
    auto ExistingSession = SessionInterface->GetNamedSession(NAME_GameSession);
    if (ExistingSession != nullptr)
    {
        bCreateSessionOnDestroy = true;
        PendingNumPublicConnections = NumPublicConnections;
        PendingMatchType = MatchType;
        bPendingPrivate = bPrivate;
        PendingCode = RoomCode;
        DestroySession();
        return;
    }

    // Register the completion delegate
    CreateSessionCompleteDelegateHandle = SessionInterface->AddOnCreateSessionCompleteDelegate_Handle(CreateSessionCompleteDelegate);

    // Configure session settings
    LastSessionSettings = MakeShareable(new FOnlineSessionSettings());
    LastSessionSettings->bIsLANMatch = Online::GetSubsystem(GetWorld())->GetSubsystemName() == TEXT("NULL");
    LastSessionSettings->NumPublicConnections = NumPublicConnections;
    LastSessionSettings->bAllowJoinInProgress = true;
    LastSessionSettings->bAllowJoinViaPresence = true;
    LastSessionSettings->bShouldAdvertise = true;
    LastSessionSettings->bUsesPresence = true;
    LastSessionSettings->bUseLobbiesIfAvailable = true;
    LastSessionSettings->Set(FName("MatchType"), MatchType, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
    if (!RoomCode.IsEmpty())
    {
        LastSessionSettings->bAllowInvites = true;
        // Exact-code rooms are excluded from the public pool. A second admission check runs on the host.
        LastSessionSettings->bShouldAdvertise = true;
        LastSessionSettings->Set(FName("RoomPool"), FString(bPrivate ? TEXT("TPSPrivate") : TEXT("TPSPublic")), EOnlineDataAdvertisementType::ViaOnlineService);
        LastSessionSettings->Set(FName("RoomLookup"), RoomLookupKey(RoomCode), EOnlineDataAdvertisementType::ViaOnlineService);
        LastSessionSettings->Set(FName("RoomPhase"), FString(TEXT("Waiting")), EOnlineDataAdvertisementType::ViaOnlineService);
    }

    // Validate LocalPlayer and UniqueNetId
    const ULocalPlayer* LocalPlayer = GetWorld()->GetFirstLocalPlayerFromController();
    if (!LocalPlayer || !LocalPlayer->GetPreferredUniqueNetId().IsValid())
    {
        SessionInterface->ClearOnCreateSessionCompleteDelegate_Handle(CreateSessionCompleteDelegateHandle);
        MultiplayerOnCreateSessionComplete.Broadcast(false);
        return;
    }

    if (!SessionInterface->CreateSession(*LocalPlayer->GetPreferredUniqueNetId(), NAME_GameSession, *LastSessionSettings) && CreateSessionCompleteDelegateHandle.IsValid()) OnCreateSessionComplete(NAME_GameSession, false);
}

void UMultiplayerSessionsSubsystem::OnCreateSessionComplete(FName SessionName, bool bWasSuccessful)
{
    if (SessionInterface.IsValid())
    {
        SessionInterface->ClearOnCreateSessionCompleteDelegate_Handle(CreateSessionCompleteDelegateHandle);
    }
    CreateSessionCompleteDelegateHandle.Reset();
    MultiplayerOnCreateSessionComplete.Broadcast(bWasSuccessful);
}

// ========================================================================
// FindSessions
// ========================================================================

void UMultiplayerSessionsSubsystem::FindSessions(int32 MaxSearchResults, FString RoomCode, bool bRoomsOnly)
{
    if (!SessionInterface.IsValid())
    {
        MultiplayerOnFindSessionsComplete.Broadcast(false, TArray<FOnlineSessionSearchResult>());
        return;
    }

    FindSessionsCompleteDelegateHandle = SessionInterface->AddOnFindSessionsCompleteDelegate_Handle(FindSessionsCompleteDelegate);

    // Configure search parameters
    LastSessionSearch = MakeShareable(new FOnlineSessionSearch());
    LastSessionSearch->MaxSearchResults = MaxSearchResults;
    LastSessionSearch->bIsLanQuery = Online::GetSubsystem(GetWorld())->GetSubsystemName() == TEXT("NULL");
    if (bRoomsOnly && RoomCode.IsEmpty()) LastSessionSearch->QuerySettings.Set(FName("RoomPool"), FString(TEXT("TPSPublic")), EOnlineComparisonOp::Equals);
    if (!RoomCode.IsEmpty()) LastSessionSearch->QuerySettings.Set(FName("RoomLookup"), RoomLookupKey(RoomCode), EOnlineComparisonOp::Equals);
    LastSessionSearch->QuerySettings.Set(FName("LOBBYSEARCH"), true, EOnlineComparisonOp::Equals);

    // Validate LocalPlayer and UniqueNetId
    const ULocalPlayer* LocalPlayer = GetWorld()->GetFirstLocalPlayerFromController();
    if (!LocalPlayer || !LocalPlayer->GetPreferredUniqueNetId().IsValid())
    {
        SessionInterface->ClearOnFindSessionsCompleteDelegate_Handle(FindSessionsCompleteDelegateHandle);
        MultiplayerOnFindSessionsComplete.Broadcast(false, TArray<FOnlineSessionSearchResult>());
        return;
    }

    if (!SessionInterface->FindSessions(*LocalPlayer->GetPreferredUniqueNetId(), LastSessionSearch.ToSharedRef()) && FindSessionsCompleteDelegateHandle.IsValid()) OnFindSessionsComplete(false);
}

void UMultiplayerSessionsSubsystem::OnFindSessionsComplete(bool bWasSuccessful)
{
    if (SessionInterface.IsValid())
    {
        SessionInterface->ClearOnFindSessionsCompleteDelegate_Handle(FindSessionsCompleteDelegateHandle);
    }

    FindSessionsCompleteDelegateHandle.Reset();
    TArray<FOnlineSessionSearchResult> Results;
    if (bWasSuccessful && LastSessionSearch.IsValid())
    {
        Results = LastSessionSearch->SearchResults;
    }
    MultiplayerOnFindSessionsComplete.Broadcast(bWasSuccessful, Results);
}

// ========================================================================
// JoinSession
// ========================================================================

void UMultiplayerSessionsSubsystem::JoinSession(const FOnlineSessionSearchResult& SessionResult)
{
    if (!SessionInterface.IsValid())
    {
        MultiplayerOnJoinSessionComplete.Broadcast(EOnJoinSessionCompleteResult::UnknownError);
        return;
    }

    JoinSessionCompleteDelegateHandle = SessionInterface->AddOnJoinSessionCompleteDelegate_Handle(JoinSessionCompleteDelegate);

    const ULocalPlayer* LocalPlayer = GetWorld()->GetFirstLocalPlayerFromController();
    if (!LocalPlayer || !LocalPlayer->GetPreferredUniqueNetId().IsValid())
    {
        SessionInterface->ClearOnJoinSessionCompleteDelegate_Handle(JoinSessionCompleteDelegateHandle);
        MultiplayerOnJoinSessionComplete.Broadcast(EOnJoinSessionCompleteResult::UnknownError);
        return;
    }

    if (!SessionInterface->JoinSession(*LocalPlayer->GetPreferredUniqueNetId(), NAME_GameSession, SessionResult) && JoinSessionCompleteDelegateHandle.IsValid()) OnJoinSessionComplete(NAME_GameSession, EOnJoinSessionCompleteResult::UnknownError);
}

void UMultiplayerSessionsSubsystem::OnJoinSessionComplete(FName SessionName, EOnJoinSessionCompleteResult::Type Result)
{
    if (SessionInterface.IsValid())
    {
        SessionInterface->ClearOnJoinSessionCompleteDelegate_Handle(JoinSessionCompleteDelegateHandle);
    }
    JoinSessionCompleteDelegateHandle.Reset();
    MultiplayerOnJoinSessionComplete.Broadcast(Result);
}

// ========================================================================
// DestroySession
// ========================================================================

bool UMultiplayerSessionsSubsystem::HasRoomSession() const
{
    return IsSteamCodeGuest() || (SessionInterface.IsValid() && SessionInterface->GetNamedSession(NAME_GameSession));
}

bool UMultiplayerSessionsSubsystem::ResolveRoomAddress(FString& Address) const
{
    if (IsSteamCodeGuest()) { Address = CodeAddress; return !Address.IsEmpty(); }
    return SessionInterface && SessionInterface->GetResolvedConnectString(NAME_GameSession, Address);
}

void UMultiplayerSessionsSubsystem::DestroySession()
{
    if (IsSteamCodeGuest())
    {
        LeaveCodeLobby();
        MultiplayerOnDestroySessionComplete.Broadcast(true);
        return;
    }
    if (!SessionInterface.IsValid())
    {
        MultiplayerOnDestroySessionComplete.Broadcast(false);
        return;
    }

    DestroySessionCompleteDelegateHandle = SessionInterface->AddOnDestroySessionCompleteDelegate_Handle(DestroySessionCompleteDelegate);
    if (!SessionInterface->DestroySession(NAME_GameSession) && DestroySessionCompleteDelegateHandle.IsValid()) OnDestroySessionComplete(NAME_GameSession, false);
}

void UMultiplayerSessionsSubsystem::OnDestroySessionComplete(FName SessionName, bool bWasSuccessful)
{
    if (SessionName != NAME_GameSession) return;
    if (SessionInterface.IsValid())
    {
        SessionInterface->ClearOnDestroySessionCompleteDelegate_Handle(DestroySessionCompleteDelegateHandle);
    }

    // If DestroySession was called as part of the deferred creation flow, proceed to create
    DestroySessionCompleteDelegateHandle.Reset();
    if (bCreateSessionOnDestroy)
    {
        bCreateSessionOnDestroy = false;
        if (bWasSuccessful) CreateSession(PendingNumPublicConnections, PendingMatchType, bPendingPrivate, PendingCode);
        else MultiplayerOnCreateSessionComplete.Broadcast(false);
        return;
    }

    MultiplayerOnDestroySessionComplete.Broadcast(bWasSuccessful);
}
