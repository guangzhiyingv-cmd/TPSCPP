#include "Components/CombatComponent.h"
#include "Character/TPSCPPCharacter.h"
#include "Weapon/AmmoPickup.h"
#include "GameMode/TPSCPPGameMode.h"
#include "TPSCPP.h"

int32 UCombatComponent::GetReserveAmmo(EAmmoType Type) const
{
	const int32 Index = static_cast<int32>(Type);
	return Reserves.IsValidIndex(Index) ? Reserves[Index] : 0;
}

int32 UCombatComponent::AddReserveAmmo(EAmmoType Type, int32 Amount)
{
	const int32 Index = static_cast<int32>(Type);
	const FReserveAmmoRule* Rule = AmmoRules.Find(Type);
	if (!HasAuthority() || !Rule || !Reserves.IsValidIndex(Index) || Amount <= 0) return 0;
	const int32 Added = FMath::Clamp(Rule->Capacity - Reserves[Index], 0, Amount);
	Reserves[Index] += Added;
	if (Added > 0) UpdateAmmoHUD();
	return Added;
}

void UCombatComponent::ClearReserves()
{
	Reserves.Init(0, Reserves.Num());
	UpdateAmmoHUD();
}

void UCombatComponent::OnRep_Reserves()
{
	UpdateAmmoHUD();
}

bool UCombatComponent::TransferReloadAmmo(AWeapon& Weapon)
{
	if (!HasAuthority() || EquippedWeapon != &Weapon || Weapon.GetOwner() != GetOwner()) return false;
	const EAmmoType Type = Weapon.GetWeaponData().AmmoType;
	const int32 Missing = Weapon.MagCapacity - Weapon.Ammo;
	const int32 Requested = Weapon.GetWeaponData().bReloadOneAtATime ? FMath::Min(1, Missing) : Missing;
	const int32 Load = Weapon.bInfiniteAmmo ? Requested : FMath::Min(Requested, GetReserveAmmo(Type));
	if (Load <= 0) return false;
	if (!Weapon.bInfiniteAmmo) Reserves[static_cast<int32>(Type)] -= Load;
	Weapon.SetAmmo(Weapon.Ammo + Load);
	return Weapon.Ammo < Weapon.MagCapacity && (Weapon.bInfiniteAmmo || GetReserveAmmo(Type) > 0);
}

AAmmoPickup* UCombatComponent::FindAmmoPickup() const
{
	TArray<AActor*> Nearby;
	GetOwner()->GetOverlappingActors(Nearby, AAmmoPickup::StaticClass());
	AAmmoPickup* Best = nullptr;
	double BestDistance = TNumericLimits<double>::Max();
	for (AActor* Actor : Nearby)
	{
		AAmmoPickup* Box = CastChecked<AAmmoPickup>(Actor);
		const FReserveAmmoRule* Rule = AmmoRules.Find(Box->AmmoType);
		if (!Rule || Box->IsActorBeingDestroyed() || Box->Quantity <= 0 || GetReserveAmmo(Box->AmmoType) >= Rule->Capacity) continue;
		const double Distance = Box->GetSquaredDistanceTo(GetOwner());
		if (Distance < BestDistance)
		{
			BestDistance = Distance;
			Best = Box;
		}
	}
	return Best;
}

void UCombatComponent::Interact()
{
	if (!HasAuthority()) return;
	UE_LOG(LogTPSCPP, VeryVerbose, TEXT("Interact %s weapon=%s"), *GetNameSafe(GetOwner()), *GetNameSafe(OverlappingWeapon));
	if (IsValid(OverlappingWeapon) && !OverlappingWeapon->GetOwner())
	{
		auto* Mode = GetWorld()->GetAuthGameMode<ATPSCPPGameMode>();
		AWeapon* Gun = Mode ? Mode->TakeMapGun(*OverlappingWeapon) : OverlappingWeapon;
		if (Gun) StorePickup(Gun);
	}
	else if (AAmmoPickup* Pickup = FindAmmoPickup())
	{
		UE_LOG(LogTPSCPP, VeryVerbose, TEXT("Collect %s by %s, box=%d"), *GetNameSafe(Pickup), *GetNameSafe(GetOwner()), Pickup->Quantity);
		Pickup->Collect(*this);
	}
}

void UCombatComponent::SyncMagazineToOwner()
{
	UpdateAmmoHUD();
	if (Character && !Character->IsLocallyControlled())
	{
		ClientAmmoSnapshot(EquippedWeapon, EquippedWeapon ? EquippedWeapon->Ammo : 0, ProcessedShot);
	}
}

void UCombatComponent::ClientAmmoSnapshot_Implementation(AWeapon* Weapon, int32 NewAmmo, uint32 ThroughShot)
{
	ConfirmedWeapon = Weapon;
	ConfirmedAmmo = NewAmmo;
	for (auto It = PendingShots.CreateIterator(); It; ++It)
	{
		if (static_cast<int32>(ThroughShot - It.Key()) >= 0) It.RemoveCurrent();
	}
	UpdateAmmoHUD();
}
