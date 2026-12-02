#include "Components/CombatComponent.h"
#include "Weapon/HandGrenade.h"
#include "Flow/RoomRules.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/TPSCPPGameplayTags.h"
#include "Character/TPSCPPCharacter.h"
#include "PlayerController/TPSCPPPlayerController.h"
#include "HUD/PlayerHUD.h"
#include "TPSCPP.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "SceneView.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"
#include "Kismet/GameplayStatics.h"

UCombatComponent::UCombatComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	AmmoRules = {{EAmmoType::Rifle, {120, 180}}, {EAmmoType::Pistol, {36, 72}},
		{EAmmoType::Shell, {16, 32}}, {EAmmoType::Sniper, {14, 28}}, {EAmmoType::Rocket, {2, 4}}};
}


void UCombatComponent::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		Reserves.SetNumZeroed(static_cast<int32>(EAmmoType::Count));
		for (const auto& Entry : AmmoRules)
		{
			AddReserveAmmo(Entry.Key, Entry.Value.Starting);
		}
	}
}



void UCombatComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (Character && Character->IsLocallyControlled() && EquippedWeapon)
	{
		UpdateSpread(DeltaTime);
	}
	SetHUDCrosshairs();
}


void UCombatComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UCombatComponent, HeldGrenade);
	DOREPLIFETIME_CONDITION(UCombatComponent, PrimaryWeapon, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UCombatComponent, SecondaryWeapon, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UCombatComponent, Reserves, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UCombatComponent, OverlappingWeapon, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UCombatComponent, EquippedWeapon, COND_None);
}


//*****Overlap&EquipWeapon*****//



void UCombatComponent::SetOverlappingWeapon(AWeapon* Weapon)
{
	if (OverlappingWeapon)
	{
		OverlappingWeapon->ShowPickupWidget(false);
	}
	if (OverlappingWeapon != Weapon)
	{
		OverlappingWeapon = Weapon;
	}
	if (Character->IsLocallyControlled())
	{
		if (OverlappingWeapon)
		{
			OverlappingWeapon->ShowPickupWidget(true);
		}
	}
}

void UCombatComponent::OnRep_OverlappingWeapon(AWeapon* LastWeapon)
{
	if (OverlappingWeapon)
	{
		OverlappingWeapon->ShowPickupWidget(true);
	}
	if (LastWeapon)
	{
		LastWeapon->ShowPickupWidget(false);
	}
}



void UCombatComponent::EquipWeapon(AWeapon* WeaponToEquip)
{
	if (!Character || !WeaponToEquip) return;

	USkeletalMeshComponent* CustomMesh = Character->GetCustomMesh();
	if (!CustomMesh)
	{
		Character->ResolveCustomMesh();
		CustomMesh = Character->GetCustomMesh();
	}

	if (!CustomMesh)
	{
		UE_LOG(LogTPSCPP, Error, TEXT("'%s' cannot equip a weapon without a valid CustomMesh."), *GetNameSafe(Character));
		return;
	}

	// Drop the currently equipped weapon if there is one
	DropEquippedWeapon();

	EquippedWeapon = WeaponToEquip;
	LastGunSlot = GetDefault<URoomRules>()->IsSidearm(*WeaponToEquip) ? EEquipmentChoice::Secondary : EEquipmentChoice::Primary;
	(LastGunSlot == EEquipmentChoice::Primary ? PrimaryWeapon : SecondaryWeapon) = WeaponToEquip;
	WeaponToEquip->SetActorHiddenInGame(false);
	WeaponToEquip->SetActorEnableCollision(true);
	Character->OnEquippedWeaponChanged();
	EquippedWeapon->SetOwner(Character);
	EquippedWeapon->SetWeaponState(EWeaponState::EWS_Equipped);
	AttachEquippedWeapon(CustomMesh);

	SetOverlappingWeapon(nullptr);

	// Keep movement-facing when picking up a weapon during a sprint.
	Character->SetMovementFacing(Character->IsSprinting());
	Character->bIsEquipped = true;
	Character->LinkAnimLayer(EquippedWeapon->GetAnimLayer());
	SyncMagazineToOwner();
}

void UCombatComponent::AttachEquippedWeapon(USkeletalMeshComponent* CustomMesh) const
{
	EquippedWeapon->WeaponMesh->AttachToComponent(
		CustomMesh,
		FAttachmentTransformRules::SnapToTargetNotIncludingScale,
		Character->GetWeaponGripSocket());
	const FWeaponData& Data = EquippedWeapon->GetWeaponData();
	EquippedWeapon->WeaponMesh->SetRelativeRotation(Data.WorldGripRotation);
	if (!Data.WorldFit.GripAdjustment.IsZero())
	{
		EquippedWeapon->WeaponMesh->AddWorldOffset(
			EquippedWeapon->WeaponMesh->GetComponentTransform().TransformVector(-Data.WorldFit.GripAdjustment));
	}
}

void UCombatComponent::DropEquippedWeapon()
{
	if (!EquippedWeapon) return;

	// Dropping cancels an in-progress reload.
	if (Character)
	{
		Character->CancelReloadAbility();
	}

	if (PrimaryWeapon == EquippedWeapon) PrimaryWeapon = nullptr;
	if (SecondaryWeapon == EquippedWeapon) SecondaryWeapon = nullptr;
	EquippedWeapon->Dropped();
	EquippedWeapon = nullptr;
	if (Character) Character->bIsEquipped = false;
	UpdateAmmoHUD();

	if (Character)
	{
		Character->LinkAnimLayer(Character->GetDefaultAnimLayer());
	}
}

void UCombatComponent::OnRep_EquippedWeapon()
{
	if (!Character) return;
	bFireButtonPressed = false;
	bUseContinuousRecoil = false;
	if (Character->IsLocallyControlled()) Character->DoShoulderAimEnd();
	Character->OnEquippedWeaponChanged();
	if (!EquippedWeapon)
	{
		Character->LinkAnimLayer(Character->GetDefaultAnimLayer());
		Character->SetMovementFacing(true);
	}
	UpdateAmmoHUD();

	if (EquippedWeapon)
	{
		USkeletalMeshComponent* CustomMesh = Character->GetCustomMesh();
		if (!CustomMesh)
		{
			Character->ResolveCustomMesh();
			CustomMesh = Character->GetCustomMesh();
		}

		if (!CustomMesh)
		{
			UE_LOG(LogTPSCPP, Error, TEXT("'%s' cannot attach the replicated weapon without a valid CustomMesh."), *GetNameSafe(Character));
			return;
		}

		EquippedWeapon->SetWeaponState(EWeaponState::EWS_Equipped);
		AttachEquippedWeapon(CustomMesh);
		Character->SetMovementFacing(Character->IsSprinting());
		Character->LinkAnimLayer(EquippedWeapon->GetAnimLayer());
	}
}



//*****Fire*****//



void UCombatComponent::FireButtonPressed(bool bPressed)
{
	bFireButtonPressed = bPressed;

	if (bPressed)
	{
		if (Character)
		{
			Character->StartWeaponRecoilBurst();
		}

		bUseContinuousRecoil = false;
		ContinuousFireTime = 0.f;

		if (bCanFire && EquippedWeapon)
		{
			Fire();
		}
	}
	else
	{
		// Stop the predicted fire animation right away on the owning client; the server tells the others.
		if (!HasAuthority())
		{
			PlayFireCosmetics(false, HitTarget);
		}

		// Stop the fire animation on the other machines when the button is released
		ServerFire(EquippedWeapon, 0, false, HitTarget);
	}
}

void UCombatComponent::Fire()
{
	if (!EquippedWeapon || EquippedWeapon->IsCycling() || (!EquippedWeapon->bInfiniteAmmo && GetPredictedAmmo() <= 0)) return;

	FVector SurfacePoint, Direction;
	if (!TraceUnderCrosshairs(SurfacePoint, Direction, EquippedWeapon->ShouldApplyAimSpread()))
	{
		UE_LOG(LogTPSCPP, Warning, TEXT("Cannot project shot for %s: local player view unavailable."), *GetNameSafe(Character));
		return;
	}
	HitTarget = SurfacePoint + Direction * 15.;
	if (Character)
	{
		Character->ApplyWeaponRecoil(
			EquippedWeapon->bAutomatic && bFireButtonPressed && bUseContinuousRecoil,
			ContinuousFireTime);
	}

	// Predict the shot locally so the owner sees it immediately: the ammo text and the weapon
	// animation. The server acknowledges requests in order, including rejected shots.
	if (!HasAuthority())
	{
		if (EquippedWeapon->GetWeaponData().bReloadOneAtATime && Character && Character->IsReloading())
		{
			Character->PlayReloadMontage(false, 0.f);
		}
		EquippedWeapon->BeginWeaponCycle();
		++NextShot;
		if (!EquippedWeapon->bInfiniteAmmo) PendingShots.Add(NextShot, EquippedWeapon);
		UpdateAmmoHUD();
		PlayFireCosmetics(true, HitTarget);
	}

	ServerFire(EquippedWeapon, NextShot, true, HitTarget);
	StartFireTimer();
}

void UCombatComponent::StartFireTimer()
{
	if (!EquippedWeapon) return;

	bCanFire = false;
	GetWorld()->GetTimerManager().SetTimer(
		FireTimer,
		this,
		&UCombatComponent::FireTimerFinished,
		EquippedWeapon->GetShotInterval());
}

void UCombatComponent::FireTimerFinished()
{
	if (EquippedWeapon)
	{
		const float Remaining = EquippedWeapon->GetCycleTimeRemaining();
		if (Remaining > 0.f)
		{
			GetWorld()->GetTimerManager().SetTimer(FireTimer, this, &UCombatComponent::FireTimerFinished,
				FMath::Max(Remaining, 0.001f));
			return;
		}
	}
	bCanFire = true;

	if (!EquippedWeapon) return;

	// Automatically start a reload when the magazine is empty
	if (!EquippedWeapon->bInfiniteAmmo && GetPredictedAmmo() <= 0)
	{
		if (Character)
		{
			Character->TryReload();
		}
		return;
	}

	// Continue firing while the button is held and the weapon supports full auto
	if (EquippedWeapon->bAutomatic && bFireButtonPressed)
	{
		bUseContinuousRecoil = true;
		ContinuousFireTime += EquippedWeapon->FireDelay;
		Fire();
	}
}

void UCombatComponent::ClientRejectCycleShot_Implementation(AWeapon* ShotWeapon, float ReloadPosition)
{
	if (!ShotWeapon || ShotWeapon != EquippedWeapon) return;
	ShotWeapon->RejectPredictedCycle();
	if (ReloadPosition >= 0.f && Character && Character->GetActiveReloadPosition() < 0.f)
	{
		Character->PlayReloadMontage(true, ShotWeapon->ReloadTime, ReloadPosition);
	}
}

void UCombatComponent::ServerFire_Implementation(AWeapon* ShotWeapon, uint32 ShotId, bool bPressed, const FVector_NetQuantize& InHitTarget)
{
	if (bPressed) ProcessedShot = ShotId;
	const bool bBlockedByEmptyTube = ShotWeapon && ShotWeapon->GetWeaponData().bReloadOneAtATime
		&& !ShotWeapon->bInfiniteAmmo && ShotWeapon->Ammo <= 0;
	if (!ShotWeapon || ShotWeapon != EquippedWeapon || (bPressed && (ShotWeapon->IsCycling() || bBlockedByEmptyTube)))
	{
		if (bPressed && ShotWeapon && ShotWeapon->UsesWeaponCycle())
		{
			const float Position = ShotWeapon == EquippedWeapon && Character && Character->IsReloading()
				? Character->GetActiveReloadPosition() : -1.f;
			ClientRejectCycleShot(ShotWeapon, Position);
		}
		if (bPressed) SyncMagazineToOwner();
		return;
	}
	if (!bPressed)
	{
		// Stop the fire animation on all machines when the button is released.
		MulticastFire(false, InHitTarget);
		return;
	}

	// Firing interrupts a reload.
	if (Character)
	{
		Character->CancelReloadAbility();
	}

	// The fire ability owns ammo consumption and the fire rate. Broadcast the shot (animation,
	// casing, recoil, projectile) only when the server accepted it.
	const int32 PreviousAmmo = ShotWeapon->Ammo;
	if (Character && Character->TryFireWeapon() && (ShotWeapon->bInfiniteAmmo || ShotWeapon->Ammo < PreviousAmmo)
		&& (!ShotWeapon->UsesWeaponCycle() || ShotWeapon->IsCycling()))
	{
		UE_LOG(LogTPSCPP, VeryVerbose, TEXT("Shot accepted: aim=%s ammo=%d"),
			*UEnum::GetValueAsString(Character->GetAimState()), EquippedWeapon->Ammo);
		MulticastFire(true, InHitTarget);
	}
	else if (ShotWeapon->UsesWeaponCycle())
	{
		ClientRejectCycleShot(ShotWeapon);
	}
	// Accepted finite shots already sent their confirmation through SetAmmo.
	if (ShotWeapon->Ammo == PreviousAmmo) SyncMagazineToOwner();
}

void UCombatComponent::MulticastFire_Implementation(bool bPressed, const FVector_NetQuantize& InHitTarget)
{
	// The owning client has already played its predicted shot locally.
	if (!HasAuthority() && Character && Character->IsLocallyControlled())
	{
		return;
	}

	PlayFireCosmetics(bPressed, InHitTarget);
}

void UCombatComponent::PlayFireCosmetics(bool bPressed, const FVector_NetQuantize& InHitTarget)
{
	if (!EquippedWeapon || !Character)
	{
		return;
	}

	EquippedWeapon->Fire(bPressed, InHitTarget);

	if (bPressed)
	{
		EquippedWeapon->UpdateFiringTime();
		Character->NotifyWeaponFired();
		Character->PlayADSRecoil(1.f / FMath::Max(EquippedWeapon->FireDelay, 0.01f));
		if (UAbilitySystemComponent* ASC = Character->GetAbilitySystemComponent())
		{
			// Prediction or multicast has already delivered this shot to this machine.
			FGameplayCueParameters Parameters;
			Parameters.SourceObject = EquippedWeapon;
			ASC->InvokeGameplayCueEvent(TPSCPPGameplayTags::Cue_Weapon_Recoil, EGameplayCueEvent::Executed, Parameters);
		}
	}
}


bool UCombatComponent::TraceAimSurface(const FVector& Start, const FVector& End, FHitResult& Hit) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WeaponAim), false, Character);
	Params.AddIgnoredActor(EquippedWeapon);
	// An outgoing projectile may cross the sight ray on its first frame.
	auto TraceChannel = [&](ECollisionChannel Channel, FHitResult& Result)
	{
		while (GetWorld()->LineTraceSingleByChannel(Result, Start, End, Channel, Params))
		{
			AActor* Actor = Result.GetActor();
			if (!Actor || !Actor->IsOwnedBy(Character)) return true;
			Params.AddIgnoredActor(Actor);
		}
		return false;
	};
	FHitResult BodyHit;
	const bool bSurface = TraceChannel(ECC_Visibility, Hit);
	const bool bBody = TraceChannel(ECC_SkeletalMesh, BodyHit);
	if (bBody && (!bSurface || BodyHit.Time < Hit.Time))
	{
		Hit = BodyHit;
	}
	return bSurface || bBody;
}

bool UCombatComponent::TraceUnderCrosshairs(FVector& SurfacePoint, FVector& Direction, bool bApplyAimSpread) const
{
	const APlayerController* PC = Cast<APlayerController>(Character->GetController());
	const ULocalPlayer* Player = PC ? PC->GetLocalPlayer() : nullptr;
	FSceneViewProjectionData Projection;
	if (!Player || !Player->ViewportClient || !Player->ViewportClient->Viewport ||
		!Player->GetProjectionData(Player->ViewportClient->Viewport, Projection))
	{
		return false;
	}

	const FIntRect& Rect = Projection.GetConstrainedViewRect();
	FVector2D Pixel = FVector2D(Rect.Min) + FVector2D(Rect.Size()) * 0.5;
	if (bApplyAimSpread)
	{
		const float Spread = CalculateShootingSpread();
		Pixel += FMath::RandPointInCircle(Spread);
		UE_LOG(LogTPSCPP, VeryVerbose, TEXT("Shot trace: aim=%s spread=%.3f px"),
			*UEnum::GetValueAsString(Character->GetAimState()), Spread);
	}

	FVector Origin;
	FSceneView::DeprojectScreenToWorld(Pixel, Rect, Projection.ComputeViewProjectionMatrix().InverseFast(), Origin, Direction);
	SurfacePoint = GetFiringSurface(Origin, Direction);
	return true;
}

FVector UCombatComponent::GetFiringSurface(const FVector& Origin, const FVector& Direction) const
{
	const double NearDistance = FVector::Dist(Origin, Character->GetActorLocation()) + 50.;
	const FVector Start = Origin + Direction * NearDistance;
	const FVector End = Origin + Direction * TRACE_LENGTH;
	FHitResult Hit;
	return TraceAimSurface(Start, End, Hit) ? Hit.ImpactPoint : End;
}

//*****Player HUD*****//



void UCombatComponent::UpdateSpread(float DeltaTime)
{
	// Airborne spread: smoothly ramp to the bonus while in the air and recover to 0 after landing
	const float AirborneTarget = Character->GetCharacterMovement()->IsMovingOnGround()
		? 0.f
		: EquippedWeapon->AirborneSpreadBonus;
	AirborneSpread = FMath::FInterpTo(
		AirborneSpread,
		AirborneTarget,
		DeltaTime,
		EquippedWeapon->SpreadInterpSpeed);

	// Aim reduction: interpolate toward the target reduction for the current aim state
	float TargetAimReduction = 0.f;
	switch (Character->GetAimState())
	{
	case EAimState::Shoulder:
		TargetAimReduction = EquippedWeapon->ShoulderAimSpreadReduction;
		break;
	case EAimState::ADS:
		TargetAimReduction = EquippedWeapon->ADSAimSpreadReduction;
		break;
	default:
		break;
	}
	AimSpreadReduction = FMath::FInterpTo(
		AimSpreadReduction,
		TargetAimReduction,
		DeltaTime,
		EquippedWeapon->SpreadInterpSpeed);
}

float UCombatComponent::CalculateShootingSpread() const
{
	const float Spread = Character->GetVelocity().Size2D() * EquippedWeapon->VelocitySpreadMultiplier
		+ AirborneSpread - AimSpreadReduction;
	switch (Character->GetAimState())
	{
	case EAimState::Hipfire:
		return FMath::Max3(Spread, EquippedWeapon->HipfireMinSpread, 0.f);
	case EAimState::Shoulder:
		return FMath::Max3(Spread, EquippedWeapon->ShoulderMinSpread, 0.f);
	default:
		return FMath::Max(Spread, 0.f);
	}
}

void UCombatComponent::SetHUDCrosshairs()
{
	if (Character == nullptr || Character->Controller == nullptr) return;

	Controller = Controller == nullptr ? Cast<ATPSCPPPlayerController>(Character->Controller) : Controller;
	if (Controller)
	{
		HUD = HUD == nullptr ? Cast<APlayerHUD>(Controller->GetHUD()) : HUD;
		if (HUD)
		{
			FHUDPackage HUDPackage;
			if (EquippedWeapon && Character->GetAimState() != EAimState::ADS)
			{
				HUDPackage.CrosshairCenter = EquippedWeapon->CrosshairsCenter;
				HUDPackage.CrosshairLeft = EquippedWeapon->CrosshairsLeft;
				HUDPackage.CrosshairRight = EquippedWeapon->CrosshairsRight;
				HUDPackage.CrosshairTop = EquippedWeapon->CrosshairsTop;
				HUDPackage.CrosshairBottom = EquippedWeapon->CrosshairsBottom;
			}
			else
			{
				HUDPackage.CrosshairCenter = nullptr;
				HUDPackage.CrosshairLeft = nullptr;
				HUDPackage.CrosshairRight = nullptr;
				HUDPackage.CrosshairTop = nullptr;
				HUDPackage.CrosshairBottom = nullptr;
			}

			HUDPackage.CrosshairSpread = EquippedWeapon ? CalculateShootingSpread() : 0.f;

			HUD->SetHUDPackage(HUDPackage);
		}
	}
}

void UCombatComponent::UpdateAmmoHUD()
{
	if (!Character) return;

	ATPSCPPPlayerController* PlayerController = Character->PlayerController;
	if (!PlayerController)
	{
		PlayerController = Cast<ATPSCPPPlayerController>(Character->GetController());
	}
	Controller = PlayerController;
	if (Controller)
	{
		HUD = HUD == nullptr ? Cast<APlayerHUD>(Controller->GetHUD()) : HUD;
		if (HUD && HUD->CharacterOverlay)
		{
			const int32 Ammo = GetPredictedAmmo();
			const int32 Reserve = EquippedWeapon ? GetReserveAmmo(EquippedWeapon->GetWeaponData().AmmoType) : 0;
			Controller->SetAmmoHUD(Ammo, Reserve);
		}
	}
}

int32 UCombatComponent::GetPredictedAmmo() const
{
	if (!EquippedWeapon) return 0;
	if (HasAuthority()) return EquippedWeapon->Ammo;
	int32 Amount = ConfirmedWeapon == EquippedWeapon ? ConfirmedAmmo : EquippedWeapon->Ammo;
	for (const auto& Pending : PendingShots)
	{
		if (Pending.Value == EquippedWeapon) --Amount;
	}
	return FMath::Max(0, Amount);
}



