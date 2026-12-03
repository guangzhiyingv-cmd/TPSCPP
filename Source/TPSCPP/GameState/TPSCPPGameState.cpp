#include "GameState/TPSCPPGameState.h"
#include "PlayerState/TPSCPPPlayerState.h"
#include "Net/UnrealNetwork.h"

void ATPSCPPGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(ATPSCPPGameState, TopKillerName);
	DOREPLIFETIME(ATPSCPPGameState, TopKills);
 DOREPLIFETIME(ATPSCPPGameState, RoomKind);
 DOREPLIFETIME(ATPSCPPGameState, ReadyDeadline);
 DOREPLIFETIME(ATPSCPPGameState, RoomCode);
 DOREPLIFETIME(ATPSCPPGameState, Standings);
 DOREPLIFETIME(ATPSCPPGameState, bOpponentLeft);
}

bool ATPSCPPGameState::TryGetServerClockOffset(double& Offset) const
{
	if (!HasAuthority() && NumServerWorldTimeSecondsDeltas == 0) return false;
	Offset = ServerWorldTimeSecondsDelta;
	return true;
}

void ATPSCPPGameState::OnRep_ReplicatedWorldTimeSecondsDouble()
{
	Super::OnRep_ReplicatedWorldTimeSecondsDouble();

	double Offset;
	if (TryGetServerClockOffset(Offset))
		ServerClockUpdated.Broadcast(Offset);
}

void ATPSCPPGameState::UpdateTopKiller()
{
	if (!HasAuthority())
	{
		return;
	}

	TopKillerName.Reset();
	TopKills = 0;

	for (APlayerState* PS : PlayerArray)
	{
		if (PS && PS->GetScore() > TopKills)
		{
			TopKills = FMath::FloorToInt(PS->GetScore());
			TopKillerName = PS->GetPlayerName();
		}
	}
}

void ATPSCPPGameState::CaptureStandings()
{
 Standings.Reset();
 for (const auto& State : PlayerArray)
 {
  if (const auto* PS = Cast<ATPSCPPPlayerState>(State))
  {
   auto& Entry = Standings.AddDefaulted_GetRef();
   Entry.PlayerName = PS->GetPlayerName();
   Entry.Kills = FMath::RoundToInt(PS->GetScore());
   Entry.Deaths = PS->Defeats;
  }
 }
 Standings.StableSort([](const FRoomStanding& A,const FRoomStanding& B) {return A.Kills > B.Kills;});
 ++StandingsRevision;
 ForceNetUpdate();
}

void ATPSCPPGameState::OnRep_TopKiller()
{
}
