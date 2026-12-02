// Fill out your copyright notice in the Description page of Project Settings.


#include "Weapon/Weapon.h"
#include "GameMode/TPSCPPGameMode.h"
#include "Flow/RoomRules.h"
#include "GameFramework/Character.h"
#include "TPSCPPCharacter.h"
#include "Net/UnrealNetwork.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Animation/AnimationAsset.h"
#include "Animation/AnimMontage.h"
#include "Curves/CurveFloat.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "Particles/ParticleSystem.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "Weapon/Casing.h"

namespace
{
	template <typename TObjectType>
	TObjectType* LoadSoftObject(const TSoftObjectPtr<TObjectType>& SoftObject)
	{
		return SoftObject.IsNull() ? nullptr : SoftObject.LoadSynchronous();
	}
}

AWeapon::AWeapon()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;

	WeaponMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("WeaponMesh"));
	SetRootComponent(WeaponMesh);

	WeaponMesh->SetCollisionResponseToAllChannels(ECollisionResponse::ECR_Block);
	WeaponMesh->SetCollisionResponseToChannel(ECollisionChannel::ECC_Pawn, ECollisionResponse::ECR_Ignore);
	WeaponMesh->SetCollisionResponseToChannel(ECollisionChannel::ECC_Camera, ECollisionResponse::ECR_Ignore);
	WeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	AreaSphere = CreateDefaultSubobject<USphereComponent>(TEXT("AreaSphere"));
	AreaSphere->SetupAttachment(RootComponent);
	AreaSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	AreaSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	PickupWidget = CreateDefaultSubobject<UWidgetComponent>(TEXT("PickupWidget"));
	PickupWidget->SetupAttachment(GetRootComponent());
	PickupWidget->SetRelativeLocation(FVector(0, 0, 90));
	PickupWidget->SetWidgetSpace(EWidgetSpace::Screen);
	PickupWidget->SetDrawSize(FVector2D(150.f, 40.f));
	PickupWidget->SetVisibility(false);

	Ammo = MagCapacity;
}

bool AWeapon::GetObstructedShotMuzzle(FTransform& Muzzle) const
{
	const ATPSCPPCharacter* Character = Cast<ATPSCPPCharacter>(GetOwner());
	return Character && Character->ResolveWallShot(*this, Muzzle);
}

bool AWeapon::GetSupportHandTransform(FTransform& OutMeshSpace) const
{
	const FName Socket = WeaponData.SupportHandSocket;
	if (!WeaponMesh || Socket.IsNone() || !WeaponMesh->DoesSocketExist(Socket)) return false;
	OutMeshSpace = WeaponMesh->GetSocketTransform(Socket, RTS_Component);
	return true;
}

bool AWeapon::GetWorldSupportHandTransform(FTransform& OutMeshSpace) const
{
	const FWorldWeaponFit& Fit = WeaponData.WorldFit;
	if (Fit.Contact == EWorldHoldContact::ShoulderTube)
	{
		OutMeshSpace = FTransform(Fit.SupportWrist);
		return true;
	}
	if (!GetSupportHandTransform(OutMeshSpace)) return false;
	OutMeshSpace.AddToTranslation(FVector::ForwardVector * Fit.SupportSlide);
	return true;
}

bool AWeapon::GetMuzzleTransform(const USkeletalMeshComponent* Mesh, ERelativeTransformSpace Space, FTransform& OutTransform) const
{
	if (!Mesh || !Mesh->DoesSocketExist(WeaponData.MuzzleSocket)) return false;
	OutTransform = Mesh->GetSocketTransform(WeaponData.MuzzleSocket, Space);
	return true;
}

void AWeapon::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	ApplyWeaponData(true);
}

void AWeapon::ApplyWeaponData(bool bInitializeRuntimeState)
{
	const UDataTable* ResolvedDataTable = WeaponDataRow.DataTable;
	if (!ResolvedDataTable && !DefaultWeaponDataTable.IsNull())
	{
		ResolvedDataTable = DefaultWeaponDataTable.LoadSynchronous();
	}

	if (!ResolvedDataTable)
	{
		UE_LOG(LogTemp, Error, TEXT("'%s' could not resolve a weapon data table."), *GetNameSafe(this));
		return;
	}

	FName ResolvedRowName = WeaponDataRow.RowName;
	if (ResolvedRowName.IsNone())
	{
		FString ClassName = GetClass()->GetName();
		ClassName.RemoveFromEnd(TEXT("_C"));
		ResolvedRowName = FName(*ClassName);
	}

	const FWeaponData* Row = ResolvedDataTable->FindRow<FWeaponData>(
		ResolvedRowName,
		TEXT("AWeapon::ApplyWeaponData"),
		true);

	if (!Row)
	{
		UE_LOG(
			LogTemp,
			Error,
			TEXT("'%s' could not find weapon data row '%s'."),
			*GetNameSafe(this),
			*ResolvedRowName.ToString());
		return;
	}

	WeaponData = *Row;

	const bool bHasMeshOverride = !WeaponData.WeaponMesh.IsNull();
	if (bHasMeshOverride && WeaponMesh)
	{
		WeaponMesh->SetSkeletalMeshAsset(LoadSoftObject(WeaponData.WeaponMesh));
	}

	FireAnim = WeaponData.FireAnim.IsNull()
		? FireAnim
		: LoadSoftObject(WeaponData.FireAnim);

	ReloadMontage = WeaponData.ReloadMontage.IsNull()
		? ReloadMontage
		: LoadSoftObject(WeaponData.ReloadMontage);

	AnimLayer = WeaponData.AnimLayer
		? WeaponData.AnimLayer
		: AnimLayer;
	CasingClass = WeaponData.CasingClass
		? WeaponData.CasingClass
		: CasingClass;
	EjectImpulseStrength = WeaponData.EjectImpulseStrength;
	bPrewarmFireAssets = WeaponData.bPrewarmFireAssets;
	PrewarmSpawnCount = WeaponData.PrewarmSpawnCount;
	PrewarmSpawnDepth = WeaponData.PrewarmSpawnDepth;
	FireDelay = WeaponData.FireDelay;
	bAutomatic = WeaponData.bAutomatic;
	Damage = WeaponData.Damage;
	PelletCount = FMath::Max(WeaponData.PelletCount, 1);
	PelletSpreadMaxAngleDegrees = FMath::Max(WeaponData.PelletSpreadMaxAngleDegrees, 0.f);
	CurrentPelletSpreadAngleDegrees = PelletSpreadMaxAngleDegrees;
	VelocitySpreadMultiplier = WeaponData.VelocitySpreadMultiplier;
	ShoulderAimSpreadReduction = WeaponData.ShoulderAimSpreadReduction;
	ADSAimSpreadReduction = WeaponData.ADSAimSpreadReduction;
	HipfireMinSpread = WeaponData.HipfireMinSpread;
	ShoulderMinSpread = WeaponData.ShoulderMinSpread;
	AirborneSpreadBonus = WeaponData.AirborneSpreadBonus;
	SpreadInterpSpeed = WeaponData.SpreadInterpSpeed;
	MagCapacity = FMath::Max(WeaponData.MagCapacity, 1);
	if (bInitializeRuntimeState || !bWeaponDataInitialized)
	{
		Ammo = MagCapacity;
	}
	bWeaponDataInitialized = true;
	ReloadTime = WeaponData.ReloadTime;
	bInfiniteAmmo = WeaponData.bInfiniteAmmo;
	ADSTimelinePlayRate = WeaponData.ADSTimelinePlayRate;
	FPSWeaponRelativeLocation = WeaponData.FPSWeaponRelativeLocation;
	ADSFOV = WeaponData.ADSFOV;
	ADSSensitivity = WeaponData.ADSSensitivity;
	SingleShotHorizontalRecoil = WeaponData.SingleShotHorizontalRecoil;
	SingleShotVerticalRecoil = WeaponData.SingleShotVerticalRecoil;
	AutoRecoilHorizontalCurve = WeaponData.AutoRecoilHorizontalCurve.IsNull()
		? AutoRecoilHorizontalCurve
		: LoadSoftObject(WeaponData.AutoRecoilHorizontalCurve);
	AutoRecoilVerticalCurve = WeaponData.AutoRecoilVerticalCurve.IsNull()
		? AutoRecoilVerticalCurve
		: LoadSoftObject(WeaponData.AutoRecoilVerticalCurve);
	HorizontalRecoilPerturbation = WeaponData.HorizontalRecoilPerturbation;
	VerticalRecoilPerturbation = WeaponData.VerticalRecoilPerturbation;
	RecoilRecoverySpeed = WeaponData.RecoilRecoverySpeed;
	RecoilRecoveryDelay = WeaponData.RecoilRecoveryDelay;
	VerticalRecoilRecoveryMultiplier = WeaponData.VerticalRecoilRecoveryMultiplier;
	CrosshairsCenter = WeaponData.CrosshairsCenter.IsNull()
		? CrosshairsCenter
		: LoadSoftObject(WeaponData.CrosshairsCenter);
	CrosshairsLeft = WeaponData.CrosshairsLeft.IsNull()
		? CrosshairsLeft
		: LoadSoftObject(WeaponData.CrosshairsLeft);
	CrosshairsRight = WeaponData.CrosshairsRight.IsNull()
		? CrosshairsRight
		: LoadSoftObject(WeaponData.CrosshairsRight);
	CrosshairsTop = WeaponData.CrosshairsTop.IsNull()
		? CrosshairsTop
		: LoadSoftObject(WeaponData.CrosshairsTop);
	CrosshairsBottom = WeaponData.CrosshairsBottom.IsNull()
		? CrosshairsBottom
		: LoadSoftObject(WeaponData.CrosshairsBottom);

	ScopeMaskMesh = WeaponData.ScopeMaskMesh.IsNull()
		? ScopeMaskMesh
		: LoadSoftObject(WeaponData.ScopeMaskMesh);
	ScopeMaskSocket = WeaponData.ScopeMaskSocket;
	ScopeMaskRelativeTransform = WeaponData.ScopeMaskRelativeTransform;
	ScopeMaskStencilBit = WeaponData.ScopeMaskStencilBit;
	ScopeReticleTexture = WeaponData.ScopeReticleTexture.IsNull()
		? ScopeReticleTexture
		: LoadSoftObject(WeaponData.ScopeReticleTexture);
}

void AWeapon::SetAreaSphereCollisionEnabled(bool bEnabled)
{
	AreaSphere->SetCollisionEnabled(bEnabled ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
}

void AWeapon::SetMapPickupAvailable(bool Available)
{
	// A hidden placement must still replicate its visibility to players already in range.
	if (!Available) bPlacementWasAlwaysRelevant = bAlwaysRelevant;
	bAlwaysRelevant = Available ? bPlacementWasAlwaysRelevant : true;
	SetActorHiddenInGame(!Available);
	SetAreaSphereCollisionEnabled(Available);
	ForceNetUpdate();
}

void AWeapon::BeginPlay()
{
	Super::BeginPlay();

	if (const auto* Mode = GetWorld()->GetAuthGameMode<ATPSCPPGameMode>();
		Mode && Mode->IsRoom() && !GetOwner() && !GetDefault<URoomRules>()->AllowsGun(*this))
	{
		Destroy();
		return;
	}

	// Refresh cached presentation data before the weapon becomes active. This makes PIE use the
	// current DataTable asset even when an already-loaded editor world actor still holds stale
	// transient values from an earlier data-table edit.
	ApplyWeaponData(false);
	if (WeaponMesh && WeaponMesh->GetSkeletalMeshAsset() && !WeaponData.SupportHandSocket.IsNone()
		&& !WeaponMesh->DoesSocketExist(WeaponData.SupportHandSocket))
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: missing support-hand socket %s on %s; keeping the animated hand pose."),
			*GetName(), *WeaponData.SupportHandSocket.ToString(), *GetNameSafe(WeaponMesh->GetSkeletalMeshAsset()));
	}

	if (HasAuthority())
	{
		AreaSphere->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		AreaSphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);

		AreaSphere->OnComponentBeginOverlap.AddDynamic(this, &AWeapon::OnSphereOverlap);
		AreaSphere->OnComponentEndOverlap.AddDynamic(this, &AWeapon::OnSphereEndOverlap);
	}

	// Deferred to the next tick so prewarming does not slow down level loading.
	if (bPrewarmFireAssets)
	{
		GetWorldTimerManager().SetTimerForNextTick(this, &AWeapon::PrewarmFireAssets);
	}
}

void AWeapon::PrewarmFireAssets()
{
	UWorld* World = GetWorld();
	if (!World || !CasingClass)
	{
		return;
	}

	const FVector PrewarmLocation = GetPrewarmLocation();
	for (int32 Index = 0; Index < PrewarmSpawnCount; ++Index)
	{
		// Spawning and destroying forces class load, component registration and physics creation
		// to happen now instead of on the first real shot.
		if (ACasing* PrewarmCasing = World->SpawnActor<ACasing>(CasingClass, PrewarmLocation, FRotator::ZeroRotator))
		{
			PrewarmCasing->Destroy();
		}
	}
}

void AWeapon::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AWeapon, WeaponState);
	DOREPLIFETIME_CONDITION(AWeapon, Ammo, COND_OwnerOnly);
	DOREPLIFETIME(AWeapon, CycleShotTime);
	DOREPLIFETIME(AWeapon, PelletCount);
	DOREPLIFETIME(AWeapon, PelletSpreadMaxAngleDegrees);
	DOREPLIFETIME(AWeapon, CurrentPelletSpreadAngleDegrees);
}

void AWeapon::SetPelletSpreadAngleDegrees(float NewAngle)
{
	CurrentPelletSpreadAngleDegrees = FMath::Clamp(
		NewAngle,
		0.f,
		PelletSpreadMaxAngleDegrees);
}

void AWeapon::SetPelletSpreadMaxAngleDegrees(float NewMaxAngle)
{
	PelletSpreadMaxAngleDegrees = FMath::Max(NewMaxAngle, 0.f);
	CurrentPelletSpreadAngleDegrees = FMath::Min(
		CurrentPelletSpreadAngleDegrees,
		PelletSpreadMaxAngleDegrees);
}

void AWeapon::OnSphereOverlap(
	UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex,
	bool bFromSweep,
	const FHitResult& SweepResult)
{
	if (!HasAuthority())
	{
		return;
	}

	if (ATPSCPPCharacter* OverlappingCharacter = Cast<ATPSCPPCharacter>(OtherActor))
	{
		if (UCombatComponent* Combat = OverlappingCharacter->GetCombat())
		{
			Combat->SetOverlappingWeapon(this);
		}
	}
}

void AWeapon::OnSphereEndOverlap(
	UPrimitiveComponent* OverlappedComponent,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex)
{
	if (!HasAuthority()) return;

	if (ATPSCPPCharacter* OverlappingCharacter = Cast<ATPSCPPCharacter>(OtherActor))
	{
		if (UCombatComponent* Combat = OverlappingCharacter->GetCombat())
		{
			Combat->SetOverlappingWeapon(nullptr);
		}
	}
}

void AWeapon::ShowPickupWidget(bool bShowWidget)
{
	if (PickupWidget)
	{
		PickupWidget->SetVisibility(bShowWidget);
	}
}

UAnimMontage* AWeapon::GetReloadMontage() const
{
	if (!ReloadMontage && !bWarnedMissingReloadMontage)
	{
		bWarnedMissingReloadMontage = true;
		UE_LOG(LogTemp, Warning,
			TEXT("'%s' has no ReloadMontage in its weapon data row: falling back to the character's reload montage."),
			*GetNameSafe(this));
	}

	return ReloadMontage;
}

void AWeapon::Fire(bool bPlay, const FVector& HitTarget)
{
	USkeletalMeshComponent* TargetMesh = WeaponMesh;
	ATPSCPPCharacter* OwnerCharacter = Cast<ATPSCPPCharacter>(GetOwner());

	// ADS: play on the first-person view model instead of the third-person mesh
	if (OwnerCharacter)
	{
		if (OwnerCharacter->IsShowingFirstPersonWeapon())
		{
			if (USkeletalMeshComponent* ViewModel = OwnerCharacter->GetViewModelWeapon())
			{
				TargetMesh = ViewModel;
			}
		}
	}

	if (!TargetMesh) return;

	if (bPlay)
	{
		if (FireAnim && !UsesWeaponCycle())
		{
			TargetMesh->PlayAnimation(FireAnim, false);
		}
	}
	else
	{
		//TargetMesh->Stop();
	}

	if (bPlay && WeaponMesh && !UsesWeaponCycle())
	{
		EjectCasing(*WeaponMesh);
	}
}

void AWeapon::OnRep_WeaponState()
{
	if (WeaponState == EWeaponState::EWS_Dropped && UsesWeaponCycle())
	{
		SampleCycleMesh(*WeaponMesh, WeaponData.Cycle.Delay + WeaponData.Cycle.Duration);
	}
	switch (WeaponState)
	{
	case EWeaponState::EWS_Equipped:
		ShowPickupWidget(false);
		WeaponMesh->SetSimulatePhysics(false);
		WeaponMesh->SetEnableGravity(false);
		WeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		break;
	case EWeaponState::EWS_Dropped:
		WeaponMesh->SetSimulatePhysics(true);
		WeaponMesh->SetEnableGravity(true);
		WeaponMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		break;
	default:
		break;
	}
}

void AWeapon::SetWeaponState(EWeaponState State)
{
	WeaponState = State;
	switch (WeaponState)
	{
	case EWeaponState::EWS_Equipped:
		ShowPickupWidget(false);
		AreaSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		WeaponMesh->SetSimulatePhysics(false);
		WeaponMesh->SetEnableGravity(false);
		WeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		TimeLastEquipped = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		break;
	case EWeaponState::EWS_Dropped:
		if (HasAuthority())
		{
			AreaSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		}
		WeaponMesh->SetSimulatePhysics(true);
		WeaponMesh->SetEnableGravity(true);
		WeaponMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		break;
	default:
		break;
	}
}

void AWeapon::UpdateFiringTime()
{
	if (const UWorld* World = GetWorld())
	{
		TimeLastFired = World->GetTimeSeconds();
	}
}

float AWeapon::GetTimeSinceLastInteractedWith() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0.f;
	}

	const double WorldTime = World->GetTimeSeconds();
	double Result = WorldTime - TimeLastEquipped;

	if (TimeLastFired > 0.0)
	{
		Result = FMath::Min(Result, WorldTime - TimeLastFired);
	}

	return static_cast<float>(Result);
}

void AWeapon::Dropped()
{
	if (UsesWeaponCycle())
	{
		SampleCycleMesh(*WeaponMesh, WeaponData.Cycle.Delay + WeaponData.Cycle.Duration);
	}
	SetWeaponState(EWeaponState::EWS_Dropped);
	WeaponMesh->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	SetOwner(nullptr);
}

void AWeapon::SetAmmo(int32 NewAmmo)
{
	if (!HasAuthority()) return;
	Ammo = FMath::Clamp(NewAmmo, 0, MagCapacity);
	if (ATPSCPPCharacter* Holder = Cast<ATPSCPPCharacter>(GetOwner()))
	{
		if (UCombatComponent* Combat = Holder->GetCombat(); Combat && Combat->GetEquippedWeapon() == this)
		{
			Combat->SyncMagazineToOwner();
		}
	}
}

void AWeapon::OnRep_Ammo()
{
	if (ATPSCPPCharacter* OwnerCharacter = Cast<ATPSCPPCharacter>(GetOwner()))
	{
		if (UCombatComponent* Combat = OwnerCharacter->GetCombat())
		{
			Combat->UpdateAmmoHUD();
		}
	}
}

