#include "GameMode/TPSCPPGameMode.h"
#include "GameState/TPSCPPGameState.h"
#include "PlayerState/TPSCPPPlayerState.h"
#include "Character/TPSCPPCharacter.h"
#include "GameFramework/GameSession.h"
#include "Kismet/GameplayStatics.h"
#include "AbilitySystem/TPSCPPAbilitySystemComponent.h"
#include "Flow/RoomDirectory.h"
#include "Weapon/AmmoPickup.h"

bool ATPSCPPGameMode::IsRoom() const
{
	const auto *GS = GetGameState<ATPSCPPGameState>();
	return GS && GS->RoomKind != ERoomKind::None;
}

void ATPSCPPGameMode::InitGameState()
{
	Super::InitGameState();
	const FString Kind = UGameplayStatics::ParseOption(OptionsString, TEXT("Room"));
	auto *GS = GetGameState<ATPSCPPGameState>();
	if (!GS || (Kind != TEXT("Public") && Kind != TEXT("Private")))
		return;
	GS->RoomKind = Kind == TEXT("Public") ? ERoomKind::Public : ERoomKind::Private;
	GS->RoomCode = UGameplayStatics::ParseOption(OptionsString, TEXT("Code"));
	const URoomRules *Rules = GetDefault<URoomRules>();
	GameSession->MaxPlayers = Rules->Capacity;
	MatchTime = Rules->RoundSeconds;
	PostMatchTime = Rules->ResultsSeconds;
}

void ATPSCPPGameMode::PreLogin(const FString &Options, const FString &Address, const FUniqueNetIdRepl &Id,
                               FString &Error)
{
	Super::PreLogin(Options, Address, Id, Error);
	const auto *GS = GetGameState<ATPSCPPGameState>();
	if (Error.IsEmpty() && GS && GS->RoomKind == ERoomKind::Private && !GS->RoomCode.IsEmpty() &&
	    UGameplayStatics::ParseOption(Options, TEXT("RoomTicket")) != GS->RoomCode)
		Error = TEXT("房间号不正确，请通过房间号或好友邀请加入");
}

void ATPSCPPGameMode::UpdateRoomWaiting()
{
	auto *GS = GetGameState<ATPSCPPGameState>();
	const URoomRules *Rules = GetDefault<URoomRules>();
	int32 Members = 0;
	int32 Ready = 0;
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (const auto *PS = It->Get()->GetPlayerState<ATPSCPPPlayerState>())
		{
			++Members;
			if (PS->bRoomReady)
				++Ready;
		}
	}
	const bool bPrivate = GS->RoomKind == ERoomKind::Private;
	if (Ready < Rules->MinimumReady || (bPrivate && Ready != Members))
	{
		GS->ReadyDeadline = 0;
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	if (GS->ReadyDeadline == 0)
	{
		GS->ReadyDeadline = Now + (bPrivate ? Rules->PrivateCountdown : Rules->PublicCountdown);
		UE_LOG(LogTemp, Display, TEXT("Room countdown: %d/%d, start %.2f, deadline %.2f"), Ready, Members, Now,
		       GS->ReadyDeadline);
	}
	if (Now < GS->ReadyDeadline)
		return;
	GS->ReadyDeadline = 0;
	GS->bOpponentLeft = false;
	StartMatch();
	GetGameInstance()->GetSubsystem<URoomDirectory>()->PublishPhase(TEXT("Playing"), MatchTime);
}

bool ATPSCPPGameMode::PlayerCanRestart_Implementation(APlayerController *PC)
{
	const auto *PS = PC ? PC->GetPlayerState<ATPSCPPPlayerState>() : nullptr;
	if (IsRoom() && (!PS || !PS->bRoomReady || PS->bEditingLoadout || PS->RespawnAt > 0))
		return false;
	return Super::PlayerCanRestart_Implementation(PC);
}

UClass *ATPSCPPGameMode::GetDefaultPawnClassForController_Implementation(AController *PC)
{
	const auto *PS = PC ? PC->GetPlayerState<ATPSCPPPlayerState>() : nullptr;
	const auto *Rules = GetDefault<URoomRules>();
	if (IsRoom() && PS && Rules->Characters.IsValidIndex(PS->Loadout.Character))
		return Rules->Characters[PS->Loadout.Character].Pawn.LoadSynchronous();
	return Super::GetDefaultPawnClassForController_Implementation(PC);
}

void ATPSCPPGameMode::FinishRestartPlayer(AController *PC, const FRotator &Rotation)
{
	Super::FinishRestartPlayer(PC, Rotation);
	if (!PC)
		return;
	auto *PS = PC->GetPlayerState<ATPSCPPPlayerState>();
	auto *Character = Cast<ATPSCPPCharacter>(PC->GetPawn());
	const auto *Rules = GetDefault<URoomRules>();
	if (!PS || !Character || (IsRoom() && !ensure(Rules->Accepts(PS->Loadout))))
		return;
	PS->RespawnAt = 0;
	PS->bEditingLoadout = false;
	if (IsRoom())
	{
		FActorSpawnParameters Params;
		Params.Owner = Character;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		auto SpawnGun = [&](const FRoomWeapon &Entry) {
			AWeapon *Weapon =
			    GetWorld()->SpawnActor<AWeapon>(Entry.Weapon.LoadSynchronous(), Character->GetActorTransform(), Params);
			if (Weapon)
				RoundWeapons.Add(Weapon);
			return Weapon;
		};
		if (auto *Primary = SpawnGun(Rules->Primaries[PS->Loadout.Primary]))
			Character->GetCombat()->EquipWeapon(Primary);
		if (auto *Backup = SpawnGun(Rules->Secondaries[PS->Loadout.Secondary]))
			Character->GetCombat()->StorePickup(Backup);
	}
	auto *ASC = PS->GetAbilitySystemComponent();
	for (auto Handle : PS->LoadoutAbilities)
		ASC->ClearAbility(Handle);
	PS->LoadoutAbilities.Reset();
	auto Grant = [&](const TSoftClassPtr<UGameplayAbility> &Ability) {
		if (Ability.IsNull())
			return;
		if (UClass *Class = Ability.LoadSynchronous())
			PS->LoadoutAbilities.Add(ASC->GiveAbility(FGameplayAbilitySpec(Class, 1, INDEX_NONE, Character)));
	};
	if (IsRoom())
	{
		const auto& Profile = Rules->Characters[PS->Loadout.Character];
		Grant(Profile.SkillOne.Ability);
		Grant(Profile.SkillTwo.Ability);
	}
	PS->ThrowableRemaining = 0;
	if (Rules->Throwables.IsValidIndex(PS->Loadout.Throwable))
	{
		const auto &Item = Rules->Throwables[PS->Loadout.Throwable];
		PS->ThrowableRemaining = FMath::Max(0, Item.Quantity);
		Grant(Item.Ability);
	}
}

AWeapon* ATPSCPPGameMode::TakeMapGun(AWeapon& Source)
{
	// Keep the authored placement intact. Only the carried copy can be dropped, stowed or destroyed.
	if (!IsRoom() || !Source.IsNetStartupActor()) return &Source;
	if (Source.IsHidden()) return nullptr;
	FActorSpawnParameters Spawn;
	Spawn.Template = &Source;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AWeapon* Gun = GetWorld()->SpawnActorAbsolute<AWeapon>(Source.GetClass(), Source.GetActorTransform(), Spawn);
	if (!ensure(Gun)) return nullptr;
	RoundWeapons.Add(Gun);
	TakenMapGuns.Add(&Source);
	Source.SetMapPickupAvailable(false);
	return Gun;
}

void ATPSCPPGameMode::RememberAmmoBox(AAmmoPickup& Box)
{
	if (!UsedAmmoBoxes.Contains(&Box)) UsedAmmoBoxes.Add(&Box, Box.Quantity);
}

void ATPSCPPGameMode::RestoreMapPickups()
{
	for (const auto& Source : TakenMapGuns)
		if (Source.IsValid()) Source->SetMapPickupAvailable(true);
	for (const auto& Entry : UsedAmmoBoxes)
		if (Entry.Key.IsValid()) Entry.Key->SetMapQuantity(Entry.Value);
	TakenMapGuns.Reset();
	UsedAmmoBoxes.Reset();
}

void ATPSCPPGameMode::ResetRoomRound()
{
	auto *GS = GetGameState<ATPSCPPGameState>();
	auto ResetPlayer = [](APlayerState* Player) {
		if (auto* PS = Cast<ATPSCPPPlayerState>(Player); IsValid(PS))
		{
			PS->SetScore(0);
			PS->Defeats = 0;
			PS->bRoomReady = false;
			PS->bEditingLoadout = false;
			PS->RespawnAt = 0;
		}
	};
	for (const auto& Player : GS->PlayerArray) ResetPlayer(Player);
	for (const auto& Player : InactivePlayerArray) ResetPlayer(Player);
	for (const auto &Weapon : RoundWeapons)
		if (Weapon.IsValid())
			Weapon->Destroy();
	RoundWeapons.Reset();
	RestoreMapPickups();
	GS->UpdateTopKiller();
	GS->ReadyDeadline = 0;
	bPostMatchStarted = false;
	SetMatchState(MatchState::WaitingToStart);
	GetGameInstance()->GetSubsystem<URoomDirectory>()->PublishPhase(TEXT("Waiting"), 0);
}
