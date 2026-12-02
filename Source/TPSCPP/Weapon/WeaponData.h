#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Weapon/AmmoTypes.h"
#include "WeaponData.generated.h"

class AProjectile;
class ACasing;
class UAnimInstance;
class UAnimSequence;
class UAnimationAsset;
class UAnimMontage;
class UCameraShakeBase;
class UCurveFloat;
class UMaterialInterface;
class UParticleSystem;
class USkeletalMesh;
class USoundBase;
class UTexture2D;

USTRUCT(BlueprintType)
struct FWeaponCycleSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0", Units = "s"))
	float Delay = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0", Units = "s"))
	float Duration = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0", ClampMax = "1"))
	float EjectFraction = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0", ClampMax = "1"))
	float ClipStartFraction = 0.f;

	/** The right hand follows this bone when configured. Otherwise the left follows the support socket. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FName RightHandBone;

	/** Grip point in centimetres along the animated bone's local axes. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FVector RightHandOffset = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FRotator RightHandGripRotation = FRotator::ZeroRotator;

	/** Receiver movement while the right hand operates the bolt. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (Units = "Degrees"))
	float BoltBodyRoll = 4.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0", Units = "cm"))
	float BoltBodyDrop = 0.7f;

	/** Fraction of the vertical stroke seen through a high-power eyepiece. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0", ClampMax = "1"))
	float ScopedDropFraction = .14f;

	/** Mechanical cycle sound, starting on the same timeline as the weapon animation. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TObjectPtr<USoundBase> Sound;
};

USTRUCT(BlueprintType)
struct FFirstPersonWeaponPoses
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TObjectPtr<UAnimSequence> Raise;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TObjectPtr<UAnimSequence> Hold;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TObjectPtr<UAnimSequence> Lower;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TObjectPtr<UAnimSequence> FireAdditive;

	/** Scales the playback duration of the first-person firing pose. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta = (ClampMin = "0.01"))
	float FireDurationScale = 1.f;

	/** Weapon placement relative to the visible character's grip socket. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FTransform GripOffset;
};

UENUM(BlueprintType)
enum class EWorldHoldContact : uint8
{
	Animation,
	Stock,
	ShoulderTube,
	ClearanceOnly
};

USTRUCT(BlueprintType)
struct FWorldWeaponFit
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	EWorldHoldContact Contact = EWorldHoldContact::Animation;

	/** Move the right hand on the weapon in mesh space, preserving the wrist-to-gun attachment. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(Units="cm"))
	FVector GripAdjustment = FVector::ZeroVector;

	/** Contact on the rendered weapon, in mesh component space (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FVector ContactPoint = FVector::ZeroVector;

	/** Offset along the weapon mesh X axis from the animated support socket. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(Units="cm"))
	float SupportSlide = 0.f;

	/** Support wrist on shoulder-carried weapons without a shared hand socket. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(EditCondition="Contact == EWorldHoldContact::ShoulderTube"))
	FVector SupportWrist = FVector::ZeroVector;
};

USTRUCT(BlueprintType)
struct TPSCPP_API FWeaponData : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
	TSoftObjectPtr<USkeletalMesh> WeaponMesh;

	/** Shared firing and presentation origin, with local +X along the barrel. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
	FName MuzzleSocket = TEXT("MuzzleFlash");

	/** Set to None to use the support hand from the animation. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
	FName SupportHandSocket = TEXT("LeftHandSocket");

	/** Rotation of the world weapon relative to the character's right-hand socket. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
	FRotator WorldGripRotation = FRotator::ZeroRotator;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Visual")
	FWorldWeaponFit WorldFit;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
	TSoftObjectPtr<UAnimationAsset> FireAnim;

	/** Additive firing pose on the world character's upper-body slot. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recoil")
	TObjectPtr<UAnimMontage> CharacterFireMontage;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recoil")
	TSubclassOf<UCameraShakeBase> FireCameraShake;

	/** Montage played when the character reloads this weapon. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
	TSoftObjectPtr<UAnimMontage> ReloadMontage;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Visual")
	TSubclassOf<UAnimInstance> AnimLayer;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effects")
	TSubclassOf<ACasing> CasingClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effects", meta = (ClampMin = 0))
	float EjectImpulseStrength = 500.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effects")
	TSoftObjectPtr<UParticleSystem> HitParticles;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effects")
	TSoftObjectPtr<USoundBase> HitSound;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Prewarm")
	bool bPrewarmFireAssets = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Prewarm", meta = (ClampMin = 0))
	int32 PrewarmSpawnCount = 1;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Prewarm")
	float PrewarmSpawnDepth = 10000.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = 0.01))
	float FireDelay = 0.15f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cycle")
	FWeaponCycleSettings Cycle;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon")
	bool bAutomatic = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = 0))
	float Damage = 20.f;

	/** Number of independent traces fired by one shot. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = 1))
	int32 PelletCount = 1;

	/** Maximum pellet deviation from the aim direction, in degrees. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon", meta = (ClampMin = 0))
	float PelletSpreadMaxAngleDegrees = 0.f;

	/** Spread added per unit of ground speed. Drives the crosshair size and the shot randomization. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spread", meta = (ClampMin = 0))
	float VelocitySpreadMultiplier = 0.1f;

	/** Spread subtracted while shoulder aiming. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spread", meta = (ClampMin = 0))
	float ShoulderAimSpreadReduction = 8.f;

	/** Spread subtracted while aiming down sights. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spread", meta = (ClampMin = 0))
	float ADSAimSpreadReduction = 16.f;

	/** Minimum spread while hip firing. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spread", meta = (ClampMin = 0))
	float HipfireMinSpread = 10.f;

	/** Minimum spread while shoulder aiming. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spread", meta = (ClampMin = 0))
	float ShoulderMinSpread = 5.f;

	/** Extra spread ramped in while airborne. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spread", meta = (ClampMin = 0))
	float AirborneSpreadBonus = 20.f;

	/** Interpolation speed of the airborne and aim spread terms. Higher = faster. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Spread", meta = (ClampMin = 0.1))
	float SpreadInterpSpeed = 8.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ammo")
	EAmmoType AmmoType = EAmmoType::Rifle;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ammo", meta = (ClampMin = 1))
	int32 MagCapacity = 30;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ammo", meta = (ClampMin = 0.01))
	float ReloadTime = 2.f;

	/** The reload montage loops Insert -> Seat and exits through Finish. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ammo")
	bool bReloadOneAtATime = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ammo")
	bool bInfiniteAmmo = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ADS")
	float ADSTimelinePlayRate = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ADS")
	FFirstPersonWeaponPoses FirstPersonPoses;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rifle Aim")
	bool bUseRifleAimRig = false;

	/** Sight tip in weapon mesh space, used as the pivot for first-person aim. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Rifle Aim", meta=(EditCondition="bUseRifleAimRig", Units="cm"))
	FVector SightTipLocation = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ADS")
	FVector FPSWeaponRelativeLocation = FVector(30.f, 0.f, -20.f);

	/** Slot overrides used only on the owner's ADS weapon. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ADS")
	TMap<FName, TObjectPtr<UMaterialInterface>> FirstPersonMaterialOverrides;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ADS", meta = (ClampMin = 1, ClampMax = 160))
	float ADSFOV = 70.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ADS", meta = (ClampMin = 0.1, ClampMax = 5.0))
	float ADSSensitivity = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recoil", meta = (ClampMin = 0))
	float SingleShotHorizontalRecoil = 0.05f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recoil", meta = (ClampMin = 0))
	float SingleShotVerticalRecoil = 0.3f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recoil")
	TSoftObjectPtr<UCurveFloat> AutoRecoilHorizontalCurve;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recoil")
	TSoftObjectPtr<UCurveFloat> AutoRecoilVerticalCurve;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recoil", meta = (ClampMin = 0))
	float HorizontalRecoilPerturbation = 0.01f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recoil", meta = (ClampMin = 0))
	float VerticalRecoilPerturbation = 0.05f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recoil", meta = (ClampMin = 0))
	float RecoilRecoverySpeed = 4.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recoil", meta = (ClampMin = 0))
	float RecoilRecoveryDelay = 0.1f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Recoil", meta = (ClampMin = 0, ClampMax = 1))
	float VerticalRecoilRecoveryMultiplier = 0.7f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crosshairs")
	TSoftObjectPtr<UTexture2D> CrosshairsCenter;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crosshairs")
	TSoftObjectPtr<UTexture2D> CrosshairsLeft;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crosshairs")
	TSoftObjectPtr<UTexture2D> CrosshairsRight;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crosshairs")
	TSoftObjectPtr<UTexture2D> CrosshairsTop;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crosshairs")
	TSoftObjectPtr<UTexture2D> CrosshairsBottom;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Projectile")
	TSubclassOf<AProjectile> ProjectileClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Projectile")
	TSoftObjectPtr<UParticleSystem> TracerParticleSystem;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Projectile", meta = (ClampMin = 0))
	float ProjectileInitialSpeed = 15000.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Projectile", meta = (ClampMin = 0))
	float ProjectileMaxSpeed = 15000.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Projectile", meta = (ClampMin = 0))
	float ExplosionRadius = 500.f;

	/** Skeletal mesh drawn only to CustomDepth while aiming: it marks the scope area the post process magnifies. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scope")
	TSoftObjectPtr<USkeletalMesh> ScopeMaskMesh;

	/** Socket on the weapon mesh the scope mask attaches to. Empty uses the relative transform alone. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scope")
	FName ScopeMaskSocket;

	/** Offset of the scope mask from that socket, or from the view model root when no socket is set. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scope")
	FTransform ScopeMaskRelativeTransform;

	/** CustomDepth stencil value used by the scope mask mesh and the scope post process. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scope", meta = (ClampMin = 0, ClampMax = 255))
	int32 ScopeMaskStencilBit = 1;

	/** Reticle shown through the scope once the player is fully aimed down sights. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scope")
	TSoftObjectPtr<UTexture2D> ScopeReticleTexture;

	/** Optional world widget surface material. The SlateUI parameter receives the drawn reticle. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scope")
	TObjectPtr<UMaterialInterface> ScopeReticleWorldMaterial;

	/** Optional translucent surface drawn on the local optical aperture. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Scope")
	TObjectPtr<UMaterialInterface> ScopeShadowMaterial;
};
