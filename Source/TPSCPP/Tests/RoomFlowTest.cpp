#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Editor.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Tests/AutomationEditorCommon.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Flow/RoomRules.h"
#include "PlayerController/TPSCPPPlayerController.h"
#include "PlayerState/TPSCPPPlayerState.h"
#include "GameState/TPSCPPGameState.h"
#include "GameMode/TPSCPPGameMode.h"
#include "Character/TPSCPPCharacter.h"

namespace
{
class FCheckRoomRound : public IAutomationLatentCommand
{
  public:
	FCheckRoomRound(FAutomationTestBase &InTest, int32 InClients, const FString &Previous)
	    : Test(InTest), ExpectedClients(InClients), PreviousURL(Previous)
	{
	}
	~FCheckRoomRound() override
	{
		if (GEditor)
			GEditor->InEditorGameURLOptions = PreviousURL;
	}
	bool Update() override
	{
		if (FPlatformTime::Seconds() - Started > 90)
			return Fail(TEXT("Timed out at step ") + LexToString(Step));
		if (Step == 0)
		{
			for (const auto &Context : GEngine->GetWorldContexts())
			{
				UWorld *W = Context.World();
				if (!W || W->WorldType != EWorldType::PIE || !W->GetMapName().Contains(TEXT("GameLevel")))
					continue;
				auto *PC = W->GetFirstPlayerController();
				if (!PC || !PC->PlayerState)
					continue;
				if (W->GetNetMode() == NM_ListenServer)
					Host = W;
				if (W->GetNetMode() == NM_Client)
					Clients.AddUnique(W);
			}
			if (!Host.IsValid() || Clients.Num() != ExpectedClients)
				return false;
			Step++;
		}
		auto *World = Host.Get();
		if (!World)
			return Fail(TEXT("PIE was closed"));
		auto *Mode = World->GetAuthGameMode<ATPSCPPGameMode>();
		auto *GS = World->GetGameState<ATPSCPPGameState>();
		auto *Server = Cast<ATPSCPPPlayerController>(World->GetFirstPlayerController());
		if (Step == 14 && GS && Mode && GS->RoomKind == ERoomKind::Private)
		{
			return GS->bOpponentLeft && Mode->GetMatchState() == MatchState::WaitingToStart && Server && !Server->GetPawn();
		}
		if (!Mode || !Mode->IsRoom() || !GS || !Server || !Clients[0].IsValid())
			return Fail(TEXT("PIE needs GameLevel?Room=Private or Public"));
		auto *Client = Cast<ATPSCPPPlayerController>(Clients[0]->GetFirstPlayerController());
		if (!Client || !Client->PlayerState)
			return false;
		auto *CPS = Client->GetPlayerState<ATPSCPPPlayerState>();
		const double Now = World->GetTimeSeconds();
		auto Advance = [&]() {
			Stamp = Now;
			++Step;
		};
		const auto *Rules = GetDefault<URoomRules>();
		const bool Public = GS->RoomKind == ERoomKind::Public;
		const double Countdown = Public ? Rules->PublicCountdown : Rules->PrivateCountdown;
		if (Now - Stamp < .12)
			return false;
		switch (Step)
		{
		case 1:
			if (Mode->GetMatchState() != MatchState::WaitingToStart || Server->GetPawn() || Client->GetPawn())
				return Fail(TEXT("Room should begin in preparation"));
			Server->SubmitRoomReady(true, Selection);
			Client->SubmitRoomReady(true, Selection);
			Advance();
			break;
		case 2:
			if (!GS->ReadyDeadline)
				return false;
			Client->SubmitRoomReady(false, Selection);
			Advance();
			break;
		case 3:
			if (Now - Stamp < Countdown + .4)
				return false;
			if (GS->ReadyDeadline || Mode->IsMatchInProgress())
				return Fail(TEXT("Cancelling ready did not cancel countdown"));
			Client->SubmitRoomReady(true, Selection);
			Advance();
			break;
		case 4:
			if (!Client->GetPawn() || !Server->GetPawn())
				return false;
			if (Public && Clients.Num() > 1)
			{
				auto *Late = CastChecked<ATPSCPPPlayerController>(Clients[1]->GetFirstPlayerController());
				if (Late->GetPawn())
					return Fail(TEXT("Unready player spawned at round start"));
				Late->SubmitRoomReady(true, Selection);
			}
			Advance();
			break;
		case 5:
			if (Public && Clients.Num() > 1 && !Clients[1]->GetFirstPlayerController()->GetPawn())
				return false;
			Server->PlayerState->SetScore(Rules->KillLimit - 3);
			Corpse = Client->GetPawn();
			if (!DamageVictim(World, CPS, Server))
				return Fail(TEXT("Missing server victim"));
			Advance();
			break;
		case 6:
			if (CPS->RespawnAt <= 0)
				return false;
			Client->EditRoomLoadout(true, Selection);
			Advance();
			break;
		case 7:
			if (Now - Stamp < Rules->RespawnSeconds + .5)
				return false;
			if (!CPS->bEditingLoadout || !Corpse.IsValid() || Client->GetPawn() != Corpse.Get())
				return Fail(TEXT("Editing player respawned before confirming"));
			Selection.Primary = 1;
			Client->EditRoomLoadout(false, Selection);
			Advance();
			break;
		case 8:
			if (!Client->GetPawn() || Client->GetPawn() == Corpse.Get())
				return false;
			if (auto *Pawn = Cast<ATPSCPPCharacter>(Client->GetPawn()))
			{
				auto *Gun = Pawn->GetCombat()->GetEquippedWeapon();
				if (!Gun)
					return false;
				if (Gun->GetClass() != Rules->Primaries[1].Weapon.LoadSynchronous())
					return Fail(TEXT("Respawn did not apply selected rifle"));
			}
			Corpse = Client->GetPawn();
			if (!DamageVictim(World, CPS, Server))
				return Fail(TEXT("Missing respawned server victim"));
			Advance();
			break;
		case 9:
			if (!Client->GetPawn() || Client->GetPawn() == Corpse.Get())
				return false;
			if (Now - Stamp < Rules->RespawnSeconds - .1)
				return Fail(TEXT("Automatic respawn was early"));
			CastChecked<ATPSCPPCharacter>(Client->GetPawn())->GetCombat()->SelectSecondary();
			Advance();
			break;
		case 10: {
			auto *Pawn = CastChecked<ATPSCPPCharacter>(Client->GetPawn());
			auto *Gun = Pawn->GetCombat()->GetEquippedWeapon();
			if (!Gun || Gun->GetClass() != Rules->Secondaries[0].Weapon.LoadSynchronous())
				return false;
		}
			if (!DamageVictim(World, CPS, Server))
				return Fail(TEXT("Missing final victim"));
			Advance();
			break;
		case 11:
			if (Mode->GetMatchState() != MatchState::WaitingPostMatch)
				return false;
			if (GS->Standings.IsEmpty() || GS->Standings[0].Kills != Rules->KillLimit || Client->GetPawn())
				return Fail(TEXT("Final score or despawn incorrect"));
			Advance();
			break;
		case 12:
			if (Mode->GetMatchState() != MatchState::WaitingToStart || CPS->bRoomReady)
				return false;
			if (CPS->Loadout.Primary != 1 || Server->PlayerState->GetScore() != 0)
				return Fail(TEXT("Rematch readiness, score or loadout incorrect"));
			if (Public)
			{
				auto* Duration = FindFProperty<FFloatProperty>(Mode->GetClass(), TEXT("MatchTime"));
				if (!Duration) return Fail(TEXT("Could not configure the second round duration"));
				Duration->SetPropertyValue_InContainer(Mode, 2.f);
			}
			Server->SubmitRoomReady(true, Selection);
			Client->SubmitRoomReady(true, Selection);
			Advance();
			break;
		case 13:
			if (!Client->GetPawn() || !Server->GetPawn()) return false;
			if (!Public) Client->ClientTravel(TEXT("/Game/Maps/MainMenu"), TRAVEL_Absolute);
			Advance();
			break;
		case 14:
			if (Mode->GetMatchState() != MatchState::WaitingPostMatch) return false;
			for (const auto& Row : GS->Standings)
				if (Row.Kills != 0) return Fail(TEXT("Rematch inherited a score"));
			return GS->Standings.Num() == ExpectedClients + 1;
		}
		return false;
	}

  private:
	bool DamageVictim(UWorld *World, const APlayerState *Remote, APlayerController *Attacker)
	{
		for (auto It = World->GetPlayerControllerIterator(); It; ++It)
		{
			auto *PC = It->Get();
			if (PC && PC->PlayerState && PC->PlayerState->GetPlayerId() == Remote->GetPlayerId() && PC->GetPawn())
			{
				UGameplayStatics::ApplyDamage(PC->GetPawn(), 10000, Attacker, Attacker->GetPawn(), nullptr);
				return true;
			}
		}
		return false;
	}
	bool Fail(const FString &Reason)
	{
		Test.AddError(Reason);
		return true;
	}
	FAutomationTestBase &Test;
	TWeakObjectPtr<UWorld> Host;
	TArray<TWeakObjectPtr<UWorld>> Clients;
	TWeakObjectPtr<APawn> Corpse;
	FRoomLoadout Selection;
	int32 ExpectedClients;
	FString PreviousURL;
	int32 Step = 0;
	double Stamp = 0, Started = FPlatformTime::Seconds();
};
} // namespace
IMPLEMENT_COMPLEX_AUTOMATION_TEST(FRoomRoundTest, "TPSCPP.PIE.RoomRound",
                                  EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
void FRoomRoundTest::GetTests(TArray<FString> &Names, TArray<FString> &Commands) const
{
	Names = {TEXT("Private"), TEXT("Public")};
	Commands = Names;
}
bool FRoomRoundTest::RunTest(const FString &Kind)
{
	const int32 Count = Kind == TEXT("Private") ? 2 : 3;
	auto *Settings =
	    DuplicateObject<ULevelEditorPlaySettings>(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage());
	Settings->SetPlayNetMode(PIE_ListenServer);
	Settings->SetPlayNumberOfClients(Count);
	Settings->SetRunUnderOneProcess(true);
	FRequestPlaySessionParams Params;
	Params.EditorPlaySettings = Settings;
	if (!GEditor->GetEditorWorldContext().World()->GetMapName().Contains(TEXT("GameLevel")))
	{
		FAutomationEditorCommonUtils::LoadMap(TEXT("/Game/Maps/GameLevel"));
	}
	const FString PreviousURL = GEditor->InEditorGameURLOptions;
	GEditor->InEditorGameURLOptions = TEXT("?Room=") + Kind;
	GEditor->RequestPlaySession(Params);
	ADD_LATENT_AUTOMATION_COMMAND(FCheckRoomRound(*this, Count - 1, PreviousURL));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
#endif
