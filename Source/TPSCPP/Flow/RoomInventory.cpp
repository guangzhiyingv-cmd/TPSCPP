#include "Components/CombatComponent.h"
#include "AbilitySystem/TPSCPPAbilitySystemComponent.h"
#include "AbilitySystem/Abilities/GA_HandGrenade.h"
#include "Character/TPSCPPCharacter.h"
#include "Flow/RoomRules.h"
#include "GameMode/TPSCPPGameMode.h"
#include "PlayerState/TPSCPPPlayerState.h"
#include "Weapon/HandGrenade.h"

bool UCombatComponent::CanUseInventory() const
{
	if (!Character || Character->IsEliminated() || !Character->GetController()) return false;
	const auto* Mode = GetWorld()->GetAuthGameMode<ATPSCPPGameMode>();
	return !Mode || !Mode->IsRoom() || Mode->IsMatchInProgress();
}

void UCombatComponent::Stow(AWeapon* Weapon)
{
	Weapon->SetOwner(Character);
	Weapon->SetWeaponState(EWeaponState::EWS_Equipped);
	Weapon->SetActorHiddenInGame(true);
	Weapon->SetActorEnableCollision(false);
	Weapon->AttachToActor(Character, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	Weapon->ForceNetUpdate();
}

void UCombatComponent::ClearHand()
{
	if (!EquippedWeapon) return;
	Character->DoShoulderAimEnd();
	Character->DoADSEnd();
	Character->CancelReloadAbility();
	bFireButtonPressed = false;
	bUseContinuousRecoil = false;
	Stow(EquippedWeapon);
	EquippedWeapon = nullptr;
	Character->bIsEquipped = false;
	Character->OnEquippedWeaponChanged();
	Character->LinkAnimLayer(Character->GetDefaultAnimLayer());
	Character->SetMovementFacing(true);
	SyncMagazineToOwner();
}

void UCombatComponent::StorePickup(AWeapon* Weapon)
{
	if (!HasAuthority() || !IsValid(Weapon)) return;
	const auto* Mode = GetWorld()->GetAuthGameMode<ATPSCPPGameMode>();
	if (Mode && Mode->IsRoom() && !GetDefault<URoomRules>()->AllowsGun(*Weapon)) return;

	auto& Slot = GetDefault<URoomRules>()->IsSidearm(*Weapon) ? SecondaryWeapon : PrimaryWeapon;
	if (Slot == Weapon) return;
	if (!HeldGrenade && (!EquippedWeapon || EquippedWeapon == Slot))
	{
		Character->DoShoulderAimEnd();
		Character->DoADSEnd();
		bFireButtonPressed = false;
		EquipWeapon(Weapon);
		return;
	}

	if (IsValid(Slot))
	{
		Slot->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		Slot->SetActorLocation(Weapon->GetActorLocation());
		Slot->SetActorHiddenInGame(false);
		Slot->SetActorEnableCollision(true);
		Slot->Dropped();
	}
	Slot = Weapon;
	Stow(Weapon);
	SetOverlappingWeapon(nullptr);
}

void UCombatComponent::DrawGun(EEquipmentChoice Slot)
{
	AWeapon* Next = Slot == EEquipmentChoice::Secondary ? SecondaryWeapon : PrimaryWeapon;
	if (!IsValid(Next) || Next == EquippedWeapon) return;
	ClearHand();
	Next->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	EquipWeapon(Next);
}

void UCombatComponent::RestoreGun()
{
	if (!CanUseInventory()) return;
	DrawGun(LastGunSlot);
	if (!EquippedWeapon) DrawGun(LastGunSlot == EEquipmentChoice::Primary ? EEquipmentChoice::Secondary : EEquipmentChoice::Primary);
}

void UCombatComponent::SelectSlot(EEquipmentChoice Choice)
{
	if (!CanUseInventory()) return;
	if (Choice == EEquipmentChoice::Throwable)
	{
		auto* PS = Character->GetPlayerState<ATPSCPPPlayerState>();
		if (!PS || (!HeldGrenade && PS->ThrowableRemaining <= 0)) return;
		bLocalThrowable = true;
	}
	ServerSelectSlot(Choice, ++LocalSelection);
}

void UCombatComponent::TakeOutThrowable()
{
	const auto* PS = Character->GetPlayerState<ATPSCPPPlayerState>();
	const auto* Rules = GetDefault<URoomRules>();
	if (!PS || PS->ThrowableRemaining <= 0 || !Rules->Throwables.IsValidIndex(PS->Loadout.Throwable)) return;

	UClass* Ability = Rules->Throwables[PS->Loadout.Throwable].Ability.LoadSynchronous();
	const auto* Definition = Ability ? Cast<UGA_HandGrenade>(Ability->GetDefaultObject()) : nullptr;
	if (!ensure(Definition && Definition->GrenadeClass)) return;
	FActorSpawnParameters Spawn;
	Spawn.Instigator = Character;
	Spawn.Owner = Character;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Item = GetWorld()->SpawnActor<AHandGrenade>(Definition->GrenadeClass, Character->GetActorTransform(), Spawn);
	if (!Item) return;
	if (!Item->Hold(*Character))
	{
		Item->Destroy();
		return;
	}
	ClearHand();
	HeldGrenade = Item;
}

void UCombatComponent::ServerSelectSlot_Implementation(EEquipmentChoice Choice, uint32 Request)
{
	ServerSelection = Request;
	if (CanUseInventory() && !(HeldGrenade && HeldGrenade->IsArmed()))
	{
		if (Choice == EEquipmentChoice::Throwable && !HeldGrenade)
		{
			TakeOutThrowable();
		}
		else if (Choice == EEquipmentChoice::Cycle && HeldGrenade)
		{
			HeldGrenade->Destroy();
			HeldGrenade = nullptr;
			RestoreGun();
		}
		else if (Choice != EEquipmentChoice::Throwable)
		{
			if (Choice == EEquipmentChoice::Cycle)
				Choice = LastGunSlot == EEquipmentChoice::Primary ? EEquipmentChoice::Secondary : EEquipmentChoice::Primary;
			if ((Choice == EEquipmentChoice::Primary && PrimaryWeapon) || (Choice == EEquipmentChoice::Secondary && SecondaryWeapon))
			{
				if (HeldGrenade) HeldGrenade->Destroy();
				HeldGrenade = nullptr;
				DrawGun(Choice);
			}
		}
	}
	ClientSelection(Request, HeldGrenade != nullptr);
}

void UCombatComponent::ClientSelection_Implementation(uint32 Request, bool Throwable)
{
	if (Request == LocalSelection) bLocalThrowable = Throwable;
}

bool UCombatComponent::RouteThrowableInput(bool Pressed)
{
	if (Pressed)
	{
		bThrowablePressed = bLocalThrowable;
		if (!bThrowablePressed) return false;
	}
	else if (!bThrowablePressed) return false;
	else bThrowablePressed = false;
	ServerGrenadeInput(Pressed, Character->GetBaseAimRotation().Vector());
	return true;
}

void UCombatComponent::ServerGrenadeInput_Implementation(bool Pressed, FVector_NetQuantizeNormal Direction)
{
	if (!CanUseInventory() || !HeldGrenade) return;
	if (!Pressed)
	{
		if (HeldGrenade->IsArmed()) ReleaseHeldGrenade(false, Direction.GetSafeNormal());
		return;
	}
	if (HeldGrenade->IsArmed()) return;
	auto* PS = Character->GetPlayerState<ATPSCPPPlayerState>();
	const auto* Rules = GetDefault<URoomRules>();
	if (PS && Rules->Throwables.IsValidIndex(PS->Loadout.Throwable))
		PS->GetAbilitySystemComponent()->TryActivateAbilityByClass(Rules->Throwables[PS->Loadout.Throwable].Ability.LoadSynchronous());
}

bool UCombatComponent::ArmHeldGrenade()
{
	auto* PS = Character ? Character->GetPlayerState<ATPSCPPPlayerState>() : nullptr;
	if (!HasAuthority() || !CanUseInventory() || !PS || PS->ThrowableRemaining <= 0 || !HeldGrenade || HeldGrenade->IsArmed()) return false;
	HeldGrenade->Arm();
	--PS->ThrowableRemaining;
	PS->ForceNetUpdate();
	return true;
}

void UCombatComponent::ReleaseHeldGrenade(bool Drop, FVector Direction)
{
	AHandGrenade* Grenade = HeldGrenade;
	if (!Grenade) return;
	HeldGrenade = nullptr;
	if (Grenade->IsArmed()) Grenade->Release(Direction, Drop);
	else Grenade->Destroy();
	if (!Drop) RestoreGun();
	ClientSelection(ServerSelection, false);
}

void UCombatComponent::GrenadeExpired(AHandGrenade* Grenade)
{
	if (HeldGrenade != Grenade) return;
	HeldGrenade = nullptr;
	RestoreGun();
	ClientSelection(ServerSelection, false);
}

void UCombatComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (HasAuthority())
	{
		if (HeldGrenade) HeldGrenade->Destroy();
		if (IsValid(PrimaryWeapon)) PrimaryWeapon->Destroy();
		if (IsValid(SecondaryWeapon)) SecondaryWeapon->Destroy();
	}
	Super::EndPlay(Reason);
}
