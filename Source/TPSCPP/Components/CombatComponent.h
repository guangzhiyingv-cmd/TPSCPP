// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Weapon/Weapon.h"
#include "TimerManager.h"
#include "Engine/NetSerialization.h"
#include "CombatComponent.generated.h"

#define TRACE_LENGTH 80000.f


UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class TPSCPP_API UCombatComponent : public UActorComponent
{
	GENERATED_BODY()

public:	
	// Sets default values for this component's properties
	UCombatComponent();

	/** Equip the given weapon: set its state to Equipped, attach it to the character's hand socket, and store the reference. */
	void EquipWeapon(AWeapon* WeaponToEquip);

	/** Drop the currently equipped weapon so it falls as a physical pickup. */
	void DropEquippedWeapon();

	/** Set the weapon the owner is currently overlapping (server authority). */
	void SetOverlappingWeapon(AWeapon* Weapon);

	/** Get the weapon the owner is currently overlapping. */
	AWeapon* GetOverlappingWeapon() const { return OverlappingWeapon; }

	/** Get the weapon currently equipped by the owner. */
	AWeapon* GetEquippedWeapon() const { return EquippedWeapon; }

	/** Updates the ammo text in the player HUD. */
	void UpdateAmmoHUD();

	UFUNCTION(BlueprintPure, Category="Ammo")
	int32 GetReserveAmmo(EAmmoType Type) const;
	UFUNCTION(BlueprintPure, Category="Ammo")
	int32 GetPredictedAmmo() const;
	int32 AddReserveAmmo(EAmmoType Type, int32 Amount);
	void SyncMagazineToOwner();
	bool TransferReloadAmmo(AWeapon& Weapon);
	void Interact();
	class AAmmoPickup* FindAmmoPickup() const;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	friend class ATPSCPPCharacter;

protected:
	// Called when the game starts
	virtual void BeginPlay() override;

	void SetHUDCrosshairs();

private:
	class ATPSCPPCharacter* Character;
	class ATPSCPPPlayerController* Controller;
	class APlayerHUD* HUD;

	UPROPERTY(ReplicatedUsing = OnRep_EquippedWeapon)
	AWeapon* EquippedWeapon;

	UFUNCTION()
	void OnRep_EquippedWeapon();

	void AttachEquippedWeapon(USkeletalMeshComponent* CustomMesh) const;

	void FireButtonPressed(bool bPressed);
	bool bFireButtonPressed;
	/** True after automatic fire continues from the first shot. */
	bool bUseContinuousRecoil = false;
	/** Time accumulated while holding automatic fire. Used as the recoil curve X value. */
	float ContinuousFireTime = 0.f;
	bool bCanFire = true;
	FTimerHandle FireTimer;

	UPROPERTY(EditDefaultsOnly, Category="Ammo")
	TMap<EAmmoType, FReserveAmmoRule> AmmoRules;
	UPROPERTY(ReplicatedUsing=OnRep_Reserves)
	TArray<int32> Reserves;
	UFUNCTION()
	void OnRep_Reserves();
	void ClearReserves();

	uint32 NextShot = 0;
	uint32 ProcessedShot = 0;
	TMap<uint32, TWeakObjectPtr<AWeapon>> PendingShots;
	TWeakObjectPtr<AWeapon> ConfirmedWeapon;
	int32 ConfirmedAmmo = 0;
	UFUNCTION(Client, Reliable)
	void ClientAmmoSnapshot(AWeapon* Weapon, int32 NewAmmo, uint32 ThroughShot);

	/** True when the owning character runs on the authority. */
	bool HasAuthority() const { return GetOwner() != nullptr && GetOwner()->HasAuthority(); }

	void Fire();
	void StartFireTimer();
	void FireTimerFinished();

	UFUNCTION(Server,Reliable)
	void ServerFire(AWeapon* ShotWeapon, uint32 ShotId, bool bPressed, const FVector_NetQuantize& InHitTarget);

	UFUNCTION(Client, Reliable)
	void ClientRejectCycleShot(AWeapon* ShotWeapon, float ReloadPosition = -1.f);

	UFUNCTION(NetMulticast, Reliable)
	void MulticastFire(bool bPressed, const FVector_NetQuantize& InHitTarget);

	/** Plays (or stops) the fire presentation locally: weapon animation, fire reaction and ADS recoil. */
	void PlayFireCosmetics(bool bPressed, const FVector_NetQuantize& InHitTarget);

	FVector GetFiringSurface(const FVector& Origin, const FVector& Direction) const;
	bool TraceAimSurface(const FVector& Start, const FVector& End, FHitResult& Hit) const;
	bool TraceUnderCrosshairs(FVector& SurfacePoint, FVector& Direction, bool bApplyAimSpread) const;

	/** Current airborne spread bonus, interpolated each frame. */
	float AirborneSpread = 0.f;

	/** Current aim spread reduction, interpolated toward the aim state's target each frame. */
	float AimSpreadReduction = 0.f;
	
	void UpdateSpread(float DeltaTime);
	float CalculateShootingSpread() const;

	/** Replicated only to the owning client when it changes. */
	UPROPERTY(ReplicatedUsing = OnRep_OverlappingWeapon)
	AWeapon* OverlappingWeapon;

	FVector_NetQuantize HitTarget;

	UFUNCTION()
	void OnRep_OverlappingWeapon(AWeapon* LastWeapon);
};
