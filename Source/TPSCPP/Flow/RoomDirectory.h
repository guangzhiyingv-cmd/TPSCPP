#pragma once
#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "OnlineSessionSettings.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "Flow/RoomRules.h"
#include "RoomDirectory.generated.h"

class UMultiplayerSessionsSubsystem;
UCLASS()
class URoomDirectory : public UGameInstanceSubsystem
{
	GENERATED_BODY()
  public:
	virtual void Initialize(FSubsystemCollectionBase &Collection) override;
	virtual void Deinitialize() override;
	UFUNCTION(BlueprintCallable, Category = "Room")
	void QuickMatch();
	UFUNCTION(BlueprintCallable, Category = "Room")
	void Browse(const FString &Code);
	UFUNCTION(BlueprintCallable, Category = "Room")
	void Create(bool bPrivate);
	UFUNCTION(BlueprintCallable, Category = "Room")
	void Join(int32 Index);
	void Cancel();
	bool CanCancelSearch() const;
	UFUNCTION(BlueprintCallable, Category = "Room")
	void Leave();
	void Invite();
	void ConsumeLaunchInvite();
	void ArrivedInRoom();
	void OnRoomClosed(const FText& Reason);
	void ResumeMenuAction();
	UFUNCTION(BlueprintCallable, Category = "Room")
	void JoinByInvite(const FString &Code);
	void PublishPhase(const FString &Phase, float Seconds);
	void OnNetworkFailure(UWorld *World, UNetDriver *Driver, ENetworkFailure::Type Type, const FString &Error);
	UPROPERTY(BlueprintReadOnly, Category = "Room")
	FString Status;
	TArray<FOnlineSessionSearchResult> Rooms;
	FRoomLoadout LastLoadout;
	uint32 Revision = 0;
	UFUNCTION(BlueprintCallable, Category = "Room")
	bool Busy() const;
	static FString Phase(const FOnlineSessionSearchResult &Room);

  private:
	enum class EAction
	{
		Idle,
		Browse,
		Quick,
		Code,
		Create,
		Join,
		Leave,
		Recover,
		Travel
	};
	EAction Action = EAction::Idle;
	UPROPERTY()
	TObjectPtr<UMultiplayerSessionsSubsystem> Service;
	FString PendingCode;
	bool bPrivateRoom = false;
	bool bCancelled = false;
	bool bQuickJoin = false;
	bool bLaunchInviteChecked = false;
	double SearchStarted = 0;
	FTSTicker::FDelegateHandle TickHandle;
	FTSTicker::FDelegateHandle DeadlineHandle;
	bool bSearchInFlight = false;
	FDelegateHandle InviteHandle;
	FDelegateHandle FailureHandle;
	FDelegateHandle TravelFailureHandle;
	TWeakObjectPtr<UWorld> DepartingWorld;
	TFunction<void()> PendingMenuAction;
	bool IsReturningToMenu() const;
	void Recover(const FString& Message);
	void OnTravelFailure(UWorld* World, ETravelFailure::Type Type, const FString& Error);
	void Search();
	bool TickSearch(float DeltaSeconds);
	void Found(bool Success, const TArray<FOnlineSessionSearchResult> &Results);
	void Created(bool Success);
	void Joined(EOnJoinSessionCompleteResult::Type Result);
	void Destroyed(bool Success);
	void Accepted(bool Success, int32 User, FUniqueNetIdPtr Id, const FOnlineSessionSearchResult &Result);
	void Finish(const FString &Message);
};
