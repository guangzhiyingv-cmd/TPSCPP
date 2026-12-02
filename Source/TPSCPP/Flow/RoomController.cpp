#include "PlayerController/TPSCPPPlayerController.h"
#include "PlayerState/TPSCPPPlayerState.h"
#include "GameState/TPSCPPGameState.h"
#include "GameMode/TPSCPPGameMode.h"
#include "Flow/RoomMenuMode.h"
#include "Flow/RoomScreen.h"
#include "Flow/RoomDirectory.h"
#include "Character/TPSCPPCharacter.h"
#include "GameFramework/GameMode.h"

void ATPSCPPPlayerController::SubmitRoomReady(bool Ready, FRoomLoadout Selection)
{
	if (IsLocalController())
		ServerRoomReady(Ready, Selection);
}

void ATPSCPPPlayerController::EditRoomLoadout(bool Editing, FRoomLoadout Selection)
{
	if (IsLocalController())
		ServerRoomEdit(Editing, Selection);
}

void ATPSCPPPlayerController::ServerRoomReady_Implementation(bool Ready, FRoomLoadout Selection)
{
	auto *Mode = GetWorld()->GetAuthGameMode<ATPSCPPGameMode>();
	auto *PS = GetPlayerState<ATPSCPPPlayerState>();
	if (!Mode || !Mode->IsRoom() || !PS)
		return;
	if (!GetDefault<URoomRules>()->Accepts(Selection))
	{
		UE_LOG(LogTemp, Warning,
		       TEXT("Invalid room loadout from %s: character %d, primary %d, secondary %d, throwable %d"), *GetName(),
		       Selection.Character, Selection.Primary, Selection.Secondary, Selection.Throwable);
		return;
	}
	if (Mode->GetMatchState() == MatchState::WaitingToStart)
	{
		PS->Loadout = Selection;
		PS->bRoomReady = Ready;
		UE_LOG(LogTemp, Display, TEXT("Room ready: %s (%s) %d"), *PS->GetPlayerName(), *GetName(), Ready);
		Mode->UpdateRoomWaiting();
	}
	else if (Ready && Mode->IsMatchInProgress() && !PS->bRoomReady && !GetPawn())
	{
		PS->Loadout = Selection;
		PS->bRoomReady = true;
		Mode->RestartPlayer(this);
	}
}

void ATPSCPPPlayerController::ServerRoomEdit_Implementation(bool Editing, FRoomLoadout Selection)
{
	auto *Mode = GetWorld()->GetAuthGameMode<ATPSCPPGameMode>();
	auto *PS = GetPlayerState<ATPSCPPPlayerState>();
	if (!Mode || !Mode->IsRoom() || !Mode->IsMatchInProgress() || !PS || PS->RespawnAt <= 0)
		return;
	if (Editing)
	{
		PS->bEditingLoadout = true;
		return;
	}
	if (!PS->bEditingLoadout || !GetDefault<URoomRules>()->Accepts(Selection))
		return;
	PS->Loadout = Selection;
	PS->bEditingLoadout = false;
	if (GetWorld()->GetTimeSeconds() >= PS->RespawnAt)
		Mode->RequestRespawn(Cast<ACharacter>(GetPawn()), this);
}

void ATPSCPPPlayerController::ClientReturnToMainMenuWithTextReason_Implementation(const FText &Reason)
{
	auto *Directory = GetGameInstance()->GetSubsystem<URoomDirectory>();
	Directory->Status = Reason.ToString();
	Super::ClientReturnToMainMenuWithTextReason_Implementation(Reason);
}

void ATPSCPPPlayerController::ToggleRoomExit()
{
	if (RoomScreen)
		RoomScreen->ToggleLeave();
}

bool ATPSCPPPlayerController::UpdateRoomScreen()
{
	const auto *GS = GetWorld()->GetGameState<ATPSCPPGameState>();
	if (!IsA<ARoomMenuController>() && (!GS || GS->RoomKind == ERoomKind::None))
		return false;
	if (!RoomScreen)
	{
		RoomScreen = CreateWidget<URoomScreen>(this, URoomScreen::StaticClass());
		RoomScreen->AddToPlayerScreen(100);
	}
	return RoomScreen->Update();
}
