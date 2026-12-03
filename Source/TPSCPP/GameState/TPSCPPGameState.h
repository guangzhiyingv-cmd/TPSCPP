#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameState.h"
#include "Flow/RoomRules.h"
#include "TPSCPPGameState.generated.h"

USTRUCT()
struct FRoomStanding
{
 GENERATED_BODY()
 UPROPERTY() FString PlayerName;
 UPROPERTY() int32 Kills = 0;
 UPROPERTY() int32 Deaths = 0;
};

UCLASS()
class TPSCPP_API ATPSCPPGameState : public AGameState
{
	GENERATED_BODY()

public:
 UPROPERTY(Replicated) ERoomKind RoomKind = ERoomKind::None;
 UPROPERTY(Replicated, BlueprintReadOnly, Category="Room") float ReadyDeadline = 0;
 UPROPERTY(Replicated) FString RoomCode;
 UPROPERTY(ReplicatedUsing=OnRep_Standings) TArray<FRoomStanding> Standings;
 uint32 StandingsRevision = 0;
 void CaptureStandings();
 UFUNCTION() void OnRep_Standings() { ++StandingsRevision; }
 UPROPERTY(Replicated) bool bOpponentLeft = false;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	DECLARE_EVENT_OneParam(ATPSCPPGameState, FServerClockUpdated, double);
	FServerClockUpdated ServerClockUpdated;
	bool TryGetServerClockOffset(double& Offset) const;

	/** Recalculates the player with the most kills from all player states. Server only. */
	void UpdateTopKiller();

	/** Name of the player with the most kills. */
	UPROPERTY(ReplicatedUsing = OnRep_TopKiller, BlueprintReadOnly, Category = "Match")
	FString TopKillerName;

	/** Kill count of the current top killer. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Match")
	int32 TopKills = 0;

protected:
	void OnRep_ReplicatedWorldTimeSecondsDouble() override;

private:
	UFUNCTION()
	void OnRep_TopKiller();
};
