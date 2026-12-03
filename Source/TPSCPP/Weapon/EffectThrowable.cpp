#include "Weapon/EffectThrowable.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SphereComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "UObject/ConstructorHelpers.h"

UGA_SmokeGrenade::UGA_SmokeGrenade()
{
	GrenadeClass = ASmokeGrenade::StaticClass();
}
UGA_FlashGrenade::UGA_FlashGrenade()
{
	GrenadeClass = AFlashGrenade::StaticClass();
}
UGA_FireBottle::UGA_FireBottle()
{
	GrenadeClass = AFireBottle::StaticClass();
}

void AEffectThrowable::SetBodyAsset(UStaticMesh *Asset)
{
	Body->SetStaticMesh(Asset);
	Body->SetRelativeLocation(FVector::ZeroVector);
}

ASmokeGrenade::ASmokeGrenade()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(TEXT("/Game/Weapons/Throwables/SM_Smoke"));
	SetBodyAsset(Mesh.Object);
	Trigger = ETrigger::AfterRelease;
	FuseSeconds = 1.25f;
}
AFlashGrenade::AFlashGrenade()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(TEXT("/Game/Weapons/Throwables/SM_Flash"));
	SetBodyAsset(Mesh.Object);
	Effect = EThrowableEffect::Flash;
	FuseSeconds = 2.f;
}
AFireBottle::AFireBottle()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(TEXT("/Game/Weapons/Throwables/SM_Bottle"));
	SetBodyAsset(Mesh.Object);
	Effect = EThrowableEffect::Fire;
	Trigger = ETrigger::OnImpact;
	Collision->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	Collision->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
	Flight->bShouldBounce = false;
}
void AFireBottle::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		Collision->IgnoreActorWhenMoving(GetInstigator(), true);
		Flight->OnProjectileStop.AddDynamic(this, &ThisClass::OnContact);
	}
}
void AFireBottle::OnContact(const FHitResult &Hit)
{
	if (Hit.bBlockingHit && IsArmed() && !GetAttachParentActor())
		FinishPayload(Hit.ImpactPoint + Hit.ImpactNormal);
}
float AEffectThrowable::ApplyPayload(const FVector &Center)
{
	if (!ensure(FieldClass))
		return 0.f;
	FTransform At(Center);
	auto *Field = GetWorld()->SpawnActorDeferred<AThrowableField>(FieldClass, At, nullptr, GetInstigator(),
	                                                              ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Field)
		return 0.f;
	Field->InitializeField(Effect, Thrower.Get(), Center);
	Field->FinishSpawning(At);
	if (Effect == EThrowableEffect::Smoke)
	{
		// Keep emitting from the moving canister when its fuse expires before the first bounce.
		Field->SetReplicateMovement(true);
		Field->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);
		return Field->GetState().Duration;
	}
	return 0.f;
}
