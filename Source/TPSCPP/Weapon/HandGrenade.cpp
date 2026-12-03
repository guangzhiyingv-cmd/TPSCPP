#include "Weapon/HandGrenade.h"
#include "Character/TPSCPPCharacter.h"
#include "AbilitySystem/TPSCPPGameplayCueTypes.h"
#include "AbilitySystem/TPSCPPGameplayTags.h"
#include "GameplayCueManager.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameMode/TPSCPPGameMode.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Particles/ParticleSystem.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

AHandGrenade::AHandGrenade()
{
	bReplicates = true;
	SetReplicateMovement(true);
	SetNetUpdateFrequency(45.f);
	Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
	SetRootComponent(Collision);
	Collision->InitSphereRadius(4.f);
	Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Collision->SetCollisionResponseToAllChannels(ECR_Ignore);
	Collision->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Collision->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(Collision);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Flight = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Flight"));
	Flight->SetUpdatedComponent(Collision);
	Flight->bAutoActivate = false;
	Flight->bShouldBounce = true;
	Flight->Bounciness = .38f;
	Flight->Friction = .55f;
	Flight->bForceSubStepping = true;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(TEXT("/Game/Weapons/Grenade/Mesh/SM_grenade"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Toss(TEXT("/Game/Assets/Lyra_Anim/Actions/MM_Rifle_GrenadeToss"));
	static ConstructorHelpers::FObjectFinder<UParticleSystem> FX(TEXT("/Game/Assets/MilitaryWeapSilver/FX/P_Grenade_Explosion_01"));
	static ConstructorHelpers::FObjectFinder<USoundBase> Sound(TEXT("/Game/Assets/MilitaryWeapSilver/Sound/GrenadeLauncher/Cues/GrenadeLauncher_Explosion_Cue"));
	Body->SetStaticMesh(Mesh.Object);
	if (Mesh.Object) Body->SetRelativeLocation(-Mesh.Object->GetBounds().Origin);
	TossAnimation = Toss.Object;
	Explosion = FX.Object;
	ExplosionSound = Sound.Object;
}

bool AHandGrenade::Hold(ATPSCPPCharacter& Holder)
{
	Thrower = Holder.GetController();
	auto* Mesh = Holder.GetCustomMesh();
	const FName Socket = Holder.GetThrowableGripSocket();
	if (!ensureMsgf(Mesh && Mesh->DoesSocketExist(Socket), TEXT("%s missing throwable grip %s"), *Holder.GetName(), *Socket.ToString()))
		return false;
	if (!AttachToComponent(Mesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, Socket)) return false;
	SetActorRelativeLocation(GripOffset);
	ForceNetUpdate();
	return true;
}

void AHandGrenade::Arm()
{
	bCommitted = true;
	if (Trigger == ETrigger::OnPress) StartFuse();
	MulticastToss(Cast<ATPSCPPCharacter>(GetInstigator()), false);
	ForceNetUpdate();
}

void AHandGrenade::StartFuse()
{
	const float Duration = FMath::Max(.1f, FuseSeconds);
	const auto* State = GetWorld()->GetGameState();
	FuseEndsAt = (State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds()) + Duration;
	SetLifeSpan(Duration);
}

float AHandGrenade::RemainingSeconds() const
{
	const auto* State = GetWorld()->GetGameState();
	return HasFuse() && State ? FMath::Max(0.f, FuseEndsAt - State->GetServerWorldTimeSeconds()) : 0.f;
}

void AHandGrenade::Release(FVector Direction, bool Drop)
{
	auto* Holder = Cast<ATPSCPPCharacter>(GetInstigator());
	const FVector Hand = GetActorLocation();
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	SetOwner(nullptr);
	if (Holder)
	{
		FVector Start = Holder->GetActorLocation();
		Start.Z = Hand.Z;
		FHitResult Wall;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(GrenadeRelease), false, Holder);
		Params.AddIgnoredActor(this);
		if (GetWorld()->SweepSingleByChannel(Wall, Start, Hand, FQuat::Identity, ECC_Visibility,
			FCollisionShape::MakeSphere(Collision->GetScaledSphereRadius()), Params))
			SetActorLocation(Wall.Location + Wall.Normal);
		if (!Drop) MulticastToss(Holder, true);
	}
	Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Flight->Velocity = Drop ? FVector::ZeroVector : Direction * ThrowSpeed + FVector::UpVector * UpwardSpeed;
	if (Trigger == ETrigger::AfterRelease) StartFuse();
	Flight->Activate();
	ForceNetUpdate();
}

void AHandGrenade::LifeSpanExpired()
{
	if (bSpent) Super::LifeSpanExpired();
	else FinishPayload();
}

void AHandGrenade::FinishPayload()
{
	if (!HasAuthority() || bSpent) return;
	bSpent = true;
	// The spent projectile must not occlude its own payload's visibility or floor queries.
	Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	const FVector Center = GetActorLocation();
	if (auto* Holder = Cast<ATPSCPPCharacter>(GetAttachParentActor()))
	{
		MulticastToss(Holder, true);
		Holder->GetCombat()->GrenadeExpired(this);
	}
	auto* Mode = GetWorld()->GetAuthGameMode<ATPSCPPGameMode>();
	if (!Mode || !Mode->IsRoom() || Mode->IsMatchInProgress())
	{
		const float EmissionSeconds = ApplyPayload(Center);
		if (EmissionSeconds > 0.f)
		{
			Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			SetLifeSpan(EmissionSeconds);
			return;
		}
	}
	Destroy();
}

float AHandGrenade::ApplyPayload(const FVector& Center)
{
	MulticastExplosion(Center);
	UGameplayStatics::ApplyRadialDamageWithFalloff(this, BaseDamage, 0.f, Center, InnerRadius, OuterRadius,
		1.f, UDamageType::StaticClass(), {}, this, Thrower.Get(), ECC_Visibility);
	return 0.f;
}

void AHandGrenade::MulticastToss_Implementation(ATPSCPPCharacter* Holder, bool Release)
{
	if (!Holder || !TossAnimation || GetNetMode() == NM_DedicatedServer) return;
	auto* Anim = Holder->GetMesh()->GetAnimInstance();
	if (!Anim) return;
	const float PoseTime = TossAnimation->GetPlayLength() * FMath::Clamp(TossReleasePhase, 0.f, .95f);
	UAnimMontage* Montage = Anim->PlaySlotAnimationAsDynamicMontage(TossAnimation, TEXT("UpperBody"),
		.1f, .16f, 1.f, 1, -1.f, Release ? PoseTime : FMath::Max(0.f, PoseTime - .1f));
	if (Montage && !Release) Anim->Montage_SetPlayRate(Montage, 0.f);
}

void AHandGrenade::MulticastExplosion_Implementation(FVector_NetQuantize Center)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	auto* Source = NewObject<UTPSCPPCueImpactFXSource>(this);
	Source->Particles = Explosion;
	Source->Sound = ExplosionSound;
	FGameplayCueParameters Params;
	Params.Location = Center;
	Params.Normal = FVector::UpVector;
	Params.SourceObject = Source;
	UGameplayCueManager::ExecuteGameplayCue_NonReplicated(this, TPSCPPGameplayTags::Cue_Weapon_Impact, Params);
}

void AHandGrenade::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AHandGrenade, FuseEndsAt);
	DOREPLIFETIME(AHandGrenade, bCommitted);
}
