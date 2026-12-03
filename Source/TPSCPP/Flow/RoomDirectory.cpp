#include "Flow/RoomDirectory.h"
#include "GameState/TPSCPPGameState.h"
#include "MultiplayerSessionsSubsystem.h"
#include "OnlineSubsystemUtils.h"
#include "OnlineSubsystem.h"
#include "Interfaces/OnlineExternalUIInterface.h"
#include "Kismet/GameplayStatics.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/NetDriver.h"
#include "Engine/NetConnection.h"
#include "Net/DataChannel.h"

namespace
{
const FString HostClosedRoom = TEXT("TPSCPP.RoomClosed");
FString Field(const FOnlineSession &Session, FName Key)
{
	FString Value;
	Session.SessionSettings.Get(Key, Value);
	return Value;
}
bool NumericCode(const FString &Value)
{
	if (Value.IsEmpty() || Value.Len() > 20)
		return false;
	for (TCHAR C : Value)
		if (C < '0' || C > '9')
			return false;
	return true;
}
} // namespace

void URoomDirectory::Initialize(FSubsystemCollectionBase &Collection)
{
	Super::Initialize(Collection);
	Service = Collection.InitializeDependency<UMultiplayerSessionsSubsystem>();
	Service->MultiplayerOnFindSessionsComplete.AddUObject(this, &ThisClass::Found);
	Service->EnableRoomInvites();
	Service->OnRoomInvite.AddUObject(this, &ThisClass::JoinByInvite);
	Service->MultiplayerOnCreateSessionComplete.AddUObject(this, &ThisClass::Created);
	Service->MultiplayerOnJoinSessionComplete.AddUObject(this, &ThisClass::Joined);
	Service->MultiplayerOnDestroySessionComplete.AddUObject(this, &ThisClass::Destroyed);
	if (auto Sessions = Service->GetSessionInterface())
		InviteHandle = Sessions->AddOnSessionUserInviteAcceptedDelegate_Handle(
		    FOnSessionUserInviteAcceptedDelegate::CreateUObject(this, &ThisClass::Accepted));
	TravelFailureHandle = GEngine->OnTravelFailure().AddUObject(this, &ThisClass::OnTravelFailure);
	FailureHandle = GEngine->OnNetworkFailure().AddUObject(this, &ThisClass::OnNetworkFailure);
}

void URoomDirectory::Deinitialize()
{
	GEngine->OnTravelFailure().Remove(TravelFailureHandle);
	GEngine->OnNetworkFailure().Remove(FailureHandle);
	FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
	FTSTicker::GetCoreTicker().RemoveTicker(DeadlineHandle);
	if (Service)
	{
		if (auto Sessions = Service->GetSessionInterface())
			Sessions->ClearOnSessionUserInviteAcceptedDelegate_Handle(InviteHandle);
		Service->OnRoomInvite.RemoveAll(this);
		Service->MultiplayerOnFindSessionsComplete.RemoveAll(this);
		Service->MultiplayerOnCreateSessionComplete.RemoveAll(this);
		Service->MultiplayerOnJoinSessionComplete.RemoveAll(this);
		Service->MultiplayerOnDestroySessionComplete.RemoveAll(this);
	}
	Super::Deinitialize();
}

void URoomDirectory::OnNetworkFailure(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type, const FString& Error)
{
	if (!World && Driver)
	{
		const FWorldContext* Context = GEngine->GetWorldContextFromPendingNetGameNetDriver(Driver);
		if (!Context || Context->OwningGameInstance != GetGameInstance()) return;
		World = Context->World();
	}
	if (!World || World != GetWorld() || (Action != EAction::Travel && World->GetNetMode() != NM_Client)) return;
	if (Driver && Driver->NetDriverName != NAME_GameNetDriver && Driver->NetDriverName != NAME_PendingNetDriver) return;
	Recover(Error == HostClosedRoom ? TEXT("房主已关闭房间") : TEXT("连接已断开 · ") + Error);
}

void URoomDirectory::OnTravelFailure(UWorld* World, ETravelFailure::Type, const FString& Error)
{
	if (World && World == GetWorld() && Action == EAction::Travel)
		Recover(TEXT("进入房间失败 · ") + Error);
}

bool URoomDirectory::IsReturningToMenu() const
{
	const UWorld* World = GetWorld();
	return Action == EAction::Recover || (World && World == DepartingWorld.Get() &&
		Action == EAction::Idle && World->GetNetMode() == NM_Client);
}

void URoomDirectory::OnRoomClosed(const FText& Reason)
{
	Recover(Reason.ToString());
}

void URoomDirectory::Recover(const FString& Message)
{
	if (Action == EAction::Leave || Action == EAction::Recover || DepartingWorld.Get() == GetWorld()) return;
	DepartingWorld = GetWorld();
	Finish(Message);
	Rooms.Reset();
	if (Service->HasRoomSession())
	{
		Action = EAction::Recover;
		Service->DestroySession();
	}
}

void URoomDirectory::ResumeMenuAction()
{
	if (Action == EAction::Idle && PendingMenuAction)
	{
		auto Next = MoveTemp(PendingMenuAction);
		PendingMenuAction = nullptr;
		Next();
	}
}

bool URoomDirectory::Busy() const
{
	return Action != EAction::Idle;
}
FString URoomDirectory::Phase(const FOnlineSessionSearchResult &Room)
{
	return Field(Room.Session, TEXT("RoomPhase"));
}

void URoomDirectory::Finish(const FString &Message)
{
	FTSTicker::GetCoreTicker().RemoveTicker(DeadlineHandle);
	DeadlineHandle.Reset();
	Action = EAction::Idle;
	bQuickJoin = false;
	bCancelled = false;
	Status = Message;
	++Revision;
}

void URoomDirectory::QuickMatch()
{
	if (Action == EAction::Recover) { PendingMenuAction = [this] { QuickMatch(); }; return; }
	if (Busy())
		return;
	Action = EAction::Quick;
	PendingCode.Empty();
	SearchStarted = FPlatformTime::Seconds();
	DeadlineHandle = FTSTicker::GetCoreTicker().AddTicker(
	    FTickerDelegate::CreateWeakLambda(this,
	                                      [this](float) {
		                                      if (Action == EAction::Quick && !bCancelled)
		                                      {
			                                      Finish({});
			                                      Create(false);
		                                      }
		                                      return false;
	                                      }),
	    10.f);
	Status = TEXT("正在寻找对局…");
	Search();
}

void URoomDirectory::Browse(const FString &Input)
{
	if (Action == EAction::Recover) { PendingMenuAction = [this, Input] { Browse(Input); }; return; }
	if (Busy())
		return;
	PendingCode = Input.TrimStartAndEnd();
	if (!PendingCode.IsEmpty() && !NumericCode(PendingCode))
	{
		Finish(TEXT("请输入完整的数字房间号"));
		return;
	}
	Action = PendingCode.IsEmpty() ? EAction::Browse : EAction::Code;
	Status = TEXT("正在搜索房间…");
	Search();
}

void URoomDirectory::Search()
{
	bSearchInFlight = true;
	Rooms.Reset();
	++Revision;
	if (Action == EAction::Code && Service->FindSteamRoomByCode(PendingCode, [Weak = TWeakObjectPtr(this)](bool Success, uint64 Lobby) {
		auto* Self = Weak.Get();
		if (!Self || Self->Action != EAction::Code) return;
		Self->bSearchInFlight = false;
		if (Self->bCancelled) Self->Finish(TEXT("已取消搜索"));
		else if (!Success) Self->Finish(TEXT("Steam 房间号搜索失败"));
		else if (!Lobby) Self->Finish(TEXT("没有找到符合条件的房间"));
		else
		{
			Self->Action = EAction::Join;
			Self->Status = TEXT("正在加入房间…");
			Self->Service->JoinSteamRoom(Lobby);
		}
	})) return;
	Service->FindSessions(200, PendingCode, true);
}

bool URoomDirectory::TickSearch(float)
{
	if (Action != EAction::Quick || bCancelled)
		return false;
	if (FPlatformTime::Seconds() - SearchStarted >= 10)
	{
		Finish({});
		Create(false);
	}
	else
		Search();
	return false;
}

void URoomDirectory::Found(bool Success, const TArray<FOnlineSessionSearchResult> &Results)
{
	bSearchInFlight = false;
	if (Action != EAction::Quick && Action != EAction::Browse && Action != EAction::Code)
		return;
	if (bCancelled)
	{
		Finish(TEXT("已取消搜索"));
		return;
	}
	if (!Success)
	{
		Finish(TEXT("搜索失败，请检查联机服务"));
		return;
	}
	const bool Quick = Action == EAction::Quick;
	for (const auto &Item : Results)
	{
		const auto &Session = Item.Session;
		const FString Pool = Field(Session, TEXT("RoomPool"));
		if (Pool != TEXT("TPSPublic") && (Action != EAction::Code || Pool != TEXT("TPSPrivate")))
			continue;
		if (Action == EAction::Code && Field(Session, TEXT("RoomLookup")) != Service->RoomLookupKey(PendingCode))
			continue;
		if (Quick)
		{
			if (Session.NumOpenPublicConnections <= 0)
				continue;
			const FString State = Phase(Item);
			FString End;
			Session.SessionSettings.Get(FName("RoomEnd"), End);
			if (State != TEXT("Waiting") &&
			    !(State == TEXT("Playing") && FCString::Atoi64(*End) - FDateTime::UtcNow().ToUnixTimestamp() >= 120))
				continue;
		}
		Rooms.Add(Item);
	}
	Rooms.Sort([](const auto &A, const auto &B) {
		const bool WaitingA = Phase(A) == TEXT("Waiting"), WaitingB = Phase(B) == TEXT("Waiting");
		if (WaitingA != WaitingB)
			return WaitingA;
		return A.PingInMs < B.PingInMs;
	});
	if (Quick && Rooms.IsEmpty())
	{
		TickHandle =
		    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &ThisClass::TickSearch), 0.5f);
		return;
	}
	const bool AutoJoin = Quick || Action == EAction::Code;
	Finish(Rooms.IsEmpty() ? TEXT("没有找到符合条件的房间") : FString());
	if (AutoJoin && Rooms.Num())
	{
		bQuickJoin = Quick;
		Join(0);
	}
}

bool URoomDirectory::CanCancelSearch() const
{
	return PendingMenuAction || Action == EAction::Quick || Action == EAction::Browse || Action == EAction::Code;
}

void URoomDirectory::Cancel()
{
	if (PendingMenuAction)
	{
		PendingMenuAction = nullptr;
		Status = TEXT("已取消搜索");
		++Revision;
	}
	if (!CanCancelSearch())
		return;
	// Ignore the pending result. The OSS owns a single pending search.
	bCancelled = true;
	if (TickHandle.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(TickHandle);
		TickHandle.Reset();
	}
	if (bSearchInFlight)
	{
		Status = TEXT("正在取消搜索…");
		return;
	}
	Finish(TEXT("已取消搜索"));
}

void URoomDirectory::Create(bool Private)
{
	if (Busy())
		return;
	Action = EAction::Create;
	bPrivateRoom = Private;
	const FGuid Token = FGuid::NewGuid();
	PendingCode = LexToString((uint64(Token.A) << 32) | Token.B);
	Status = TEXT("正在创建房间…");
	Service->CreateSession(GetDefault<URoomRules>()->Capacity, TEXT("FreeForAll"), Private, PendingCode);
}

void URoomDirectory::Created(bool Success)
{
	if (Action != EAction::Create)
		return;
	if (!Success)
	{
		Finish(TEXT("创建失败，请检查联机服务"));
		return;
	}
	Finish(TEXT("已创建房间，正在等待对手"));
	DepartingWorld.Reset();
	Action = EAction::Travel;
	UGameplayStatics::OpenLevel(
	    this, FName("/Game/Maps/GameLevel"), true,
	    FString::Printf(TEXT("listen?Room=%s?Code=%s"), bPrivateRoom ? TEXT("Private") : TEXT("Public"), *PendingCode));
}

void URoomDirectory::Join(int32 Index)
{
	if (Busy() || !Rooms.IsValidIndex(Index))
		return;
	Action = EAction::Join;
	Status = TEXT("正在加入房间…");
	Service->JoinSession(Rooms[Index]);
}

void URoomDirectory::Accepted(bool Success, int32, FUniqueNetIdPtr, const FOnlineSessionSearchResult &Result)
{
	const FString Pool = Field(Result.Session, TEXT("RoomPool"));
	if (!Success || (Pool != TEXT("TPSPublic") && Pool != TEXT("TPSPrivate")))
		return;
	if (IsReturningToMenu())
	{
		PendingMenuAction = [this, Result] { Accepted(true, 0, nullptr, Result); };
		return;
	}
	if (Busy() || Service->HasRoomSession())
	{
		Status = TEXT("请先离开当前房间再接受邀请");
		++Revision;
		return;
	}
	if (Pool == TEXT("TPSPrivate"))
	{
		Finish(TEXT("请通过准备页的 Steam 邀请或房间号加入私人房"));
		return;
	}
	PendingCode.Empty();
	Rooms = {Result};
	Join(0);
}

void URoomDirectory::Joined(EOnJoinSessionCompleteResult::Type Result)
{
	if (Action != EAction::Join)
		return;
	FString Address;
	if (Result != EOnJoinSessionCompleteResult::Success)
	{
		if (bQuickJoin)
		{
			Rooms.RemoveAt(0);
			Action = EAction::Idle;
			if (Rooms.Num())
				Join(0);
			else
			{
				Action = EAction::Quick;
				TickSearch(0);
			}
			return;
		}
		Finish(TEXT("加入失败，房间可能已满或已关闭"));
		return;
	}
	if (!Service->ResolveRoomAddress(Address))
	{
		DepartingWorld.Reset();
		Recover(TEXT("无法解析房间地址"));
		return;
	}
	Finish({});
	DepartingWorld.Reset();
	Action = EAction::Travel;
	if (!PendingCode.IsEmpty())
		Address += TEXT("?RoomTicket=") + PendingCode;
	if (auto *PC = GetGameInstance()->GetFirstLocalPlayerController())
		PC->ClientTravel(Address, TRAVEL_Absolute);
	else
		Recover(TEXT("缺少用于进入房间的本地玩家"));
}

void URoomDirectory::ArrivedInRoom()
{
	if (Action == EAction::Travel) Finish(Status);
}

void URoomDirectory::ConsumeLaunchInvite()
{
	if (bLaunchInviteChecked)
		return;
	bLaunchInviteChecked = true;
	FString Code;
	if (FParse::Value(FCommandLine::Get(), TEXT("+TPSRoom="), Code))
		JoinByInvite(Code);
}

void URoomDirectory::JoinByInvite(const FString &Code)
{
	if (!NumericCode(Code))
		return;
	if (IsReturningToMenu())
	{
		PendingMenuAction = [this, Code] { JoinByInvite(Code); };
		return;
	}
	if (Busy() || Service->HasRoomSession())
	{
		Status = TEXT("请先离开当前房间，再接受邀请");
		++Revision;
		return;
	}
	Browse(Code);
}

void URoomDirectory::Invite()
{
	if (const auto *GS = GetWorld()->GetGameState<ATPSCPPGameState>(); GS && (GS->RoomKind == ERoomKind::Private || Service->IsSteamCodeGuest()))
	{
		if (!Service->ShowRoomInvite(GS->RoomCode))
		{
			Status = TEXT("Steam 邀请界面不可用");
			++Revision;
		}
		return;
	}
	auto *OSS = Online::GetSubsystem(GetWorld());
	if (!OSS || !OSS->GetExternalUIInterface() || !OSS->GetExternalUIInterface()->ShowInviteUI(0))
	{
		Status = TEXT("Steam 邀请界面不可用");
		++Revision;
	}
}

void URoomDirectory::Leave()
{
	if (Busy())
		return;
	Action = EAction::Leave;
	if (GetWorld()->GetNetMode() == NM_ListenServer)
	{
		FString Reason = HostClosedRoom;
		// Level teardown can close the control channel before queued actor RPCs are delivered.
		for (UNetConnection* Peer : GetWorld()->GetNetDriver()->ClientConnections)
		{
			if (!Peer) continue;
			FNetControlMessage<NMT_Failure>::Send(Peer, Reason);
			Peer->FlushNet(true);
		}
	}
	if (Service->HasRoomSession())
		Service->DestroySession();
	else
		Destroyed(true);
}

void URoomDirectory::Destroyed(bool Success)
{
	if (Action == EAction::Recover)
	{
		if (!Success)
		{
			UE_LOG(LogTemp, Warning, TEXT("DestroySession failed after room disconnect; removing local registration"));
			if (auto Sessions = Service->GetSessionInterface()) Sessions->RemoveNamedSession(NAME_GameSession);
		}
		Finish(Status);
		return;
	}
	if (Action != EAction::Leave)
		return;
	if (!Success)
	{
		Finish(TEXT("退出会话失败，可再次尝试"));
		return;
	}
	Finish({});
	UGameplayStatics::OpenLevel(this, FName("/Game/Maps/MainMenu"));
}

void URoomDirectory::PublishPhase(const FString &Value, float Seconds)
{
	auto Sessions = Service->GetSessionInterface();
	auto *Session = Sessions ? Sessions->GetNamedSession(NAME_GameSession) : nullptr;
	if (!Session)
		return;
	FOnlineSessionSettings Settings = Session->SessionSettings;
	Settings.Set(FName("RoomPhase"), Value, EOnlineDataAdvertisementType::ViaOnlineService);
	Settings.Set(FName("RoomEnd"), LexToString(FDateTime::UtcNow().ToUnixTimestamp() + FMath::RoundToInt64(Seconds)),
	             EOnlineDataAdvertisementType::ViaOnlineService);
	Sessions->UpdateSession(NAME_GameSession, Settings, true);
}
