#include "Weapon/ThrowableField.h"
#include "AbilitySystem/TPSCPPGameplayTags.h"
#include "Character/TPSCPPCharacter.h"
#include "PlayerController/TPSCPPPlayerController.h"
#include "GameplayCueManager.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"
#include "Components/CapsuleComponent.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"
#include "Materials/MaterialInterface.h"

namespace
{
FCollisionResponseParams FireGeometry()
{
	FCollisionResponseParams Response(ECR_Ignore);
	Response.CollisionResponse.SetResponse(ECC_WorldStatic, ECR_Block);
	Response.CollisionResponse.SetResponse(ECC_WorldDynamic, ECR_Block);
	Response.CollisionResponse.SetResponse(ECC_PhysicsBody, ECR_Block);
	return Response;
}
}

AThrowableField::AThrowableField()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("FieldOrigin")));
	PrimaryActorTick.bCanEverTick = true;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Smoke(TEXT("/Game/Weapons/Throwables/M_SmokeVolume"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Flash(TEXT("/Game/Weapons/Throwables/M_FlashVolume"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Fire(TEXT("/Game/Weapons/Throwables/M_FireVolume"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BottleGlass(TEXT("/Game/Weapons/Throwables/M_BottleBody"));
	VolumeMesh = Cube.Object;
	SmokeMaterial = Smoke.Object;
	FlashMaterial = Flash.Object;
	FireMaterial = Fire.Object;
	GlassMaterial = BottleGlass.Object;
}
void AThrowableField::InitializeField(EThrowableEffect Effect, AController *Source, FVector Origin)
{
	State.Effect = Effect;
	SourceController = Source;
	State.Start = GetWorld()->GetTimeSeconds();
	State.Duration = Effect == EThrowableEffect::Smoke  ? SmokeSeconds
	                 : Effect == EThrowableEffect::Fire ? FireSeconds
	                                                    : .55f;
	if (Effect == EThrowableEffect::Fire)
		FindGroundPatches(Origin);
	SetLifeSpan(State.Duration);
}
void AThrowableField::FindGroundPatches(FVector Origin)
{
	const auto Geometry = FireGeometry();
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(FireGround), false, this);
	auto GroundAt = [&](FVector P, float Depth, FHitResult &Hit) {
		return GetWorld()->LineTraceSingleByChannel(Hit, P, P - FVector::UpVector * Depth, ECC_Visibility, Query, Geometry) &&
		       Hit.ImpactNormal.Z >= .62;
	};
	FHitResult Base;
	if (!GroundAt(Origin + FVector::UpVector * 4., 4000.f, Base))
		return;
	auto WalkFloor = [&](FHitResult Previous, FVector Direction, float Range, TArray<FHitResult> *Steps) {
		const FVector Step = Direction * (Range / 6.f);
		for (int32 J = 0; J < 6; ++J)
		{
			const FVector Ahead = Previous.ImpactPoint + Step;
			FHitResult Next;
			if (!GroundAt(Ahead + FVector::UpVector * 38, 76.f, Next))
				break;
			const float Height = FMath::Max(Previous.ImpactPoint.Z, Next.ImpactPoint.Z) + 12.f;
			if (GetWorld()->LineTraceTestByChannel(FVector(Previous.ImpactPoint.X, Previous.ImpactPoint.Y, Height),
			                                       FVector(Next.ImpactPoint.X, Next.ImpactPoint.Y, Height),
			                                       ECC_Visibility, Query, Geometry))
				break;
			const float Rise = FVector::DotProduct(Next.ImpactPoint - Previous.ImpactPoint, Previous.ImpactNormal);
			if (FMath::Abs(Rise) > 10.f)
			{
				if (!Steps)
					break; // The footprint on each tread ends at its riser.
				Steps->Add(Next);
			}
			Previous = Next;
		}
		return Previous;
	};
	auto AddPatch = [&](const FHitResult &Floor) {
		auto &Patch = State.Ground.AddDefaulted_GetRef();
		Patch.Center = Floor.ImpactPoint;
		Patch.Normal = Floor.ImpactNormal;
		for (int32 I = 0; I < 8; ++I)
		{
			const float A = I * UE_PI / 4.f;
			const auto Edge = WalkFloor(Floor, FVector(FMath::Cos(A), FMath::Sin(A), 0), PatchRadius, nullptr);
			Patch.Edge[I] = FMath::Clamp(
			    FMath::RoundToInt(255.f * FVector::Dist2D(Floor.ImpactPoint, Edge.ImpactPoint) / PatchRadius), 0, 255);
		}
	};
	AddPatch(Base);
	// Walk the floor in short segments. Each candidate must be reachable around solid geometry.
	for (int32 I = 0; I < 8; ++I)
	{
		const float Angle = I * UE_TWO_PI / 8.f + .17f;
		TArray<FHitResult> Steps;
		const auto Floor =
		    WalkFloor(Base, FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0), PatchRadius * 1.45f, &Steps);
		for (const auto &Tread : Steps)
		{
			const bool AlreadyCovered = State.Ground.ContainsByPredicate([&](const FThrowableGroundPatch &Patch) {
				return FMath::Abs(Patch.Center.Z - Tread.ImpactPoint.Z) < 10.f &&
				       FVector::DistSquared2D(Patch.Center, Tread.ImpactPoint) < FMath::Square(PatchRadius * .38f);
			});
			if (!AlreadyCovered)
				AddPatch(Tread);
		}
		if (FVector::DistSquared2D(Floor.ImpactPoint, Base.ImpactPoint) > FMath::Square(PatchRadius * .55f))
			AddPatch(Floor);
	}
}
bool AThrowableField::CoversFeet(FVector Feet) const
{
	const double Age = GetWorld()->GetTimeSeconds() - State.Start;
	const auto Geometry = FireGeometry();
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(FireContact), false, this);
	for (int32 I = 0; I < State.Ground.Num(); ++I)
	{
		const auto &Patch = State.Ground[I];
		const FVector P = Patch.Center;
		const FVector Offset = Feet - P;
		const float Above = FVector::DotProduct(Offset, Patch.Normal) / Patch.Normal.Z;
		bool Outside = false;
		for (int32 D = 0; D < 8; ++D)
		{
			const float A = D * UE_PI / 4.f;
			if (Offset.X * FMath::Cos(A) + Offset.Y * FMath::Sin(A) > PatchRadius * Patch.Edge[D] / 255.f)
			{
				Outside = true;
				break;
			}
		}
		if (Age < (I ? .27f : 0.f) || Outside || FMath::Abs(Above) > 20 ||
		    FVector::DistSquared2D(Feet, P) > FMath::Square(PatchRadius * .93f))
			continue;
		if (!GetWorld()->LineTraceTestByChannel(P + FVector::UpVector * 18, Feet + FVector::UpVector * 18,
		                                       ECC_Visibility, Query, Geometry))
			return true;
	}
	return false;
}
void AThrowableField::ExposePlayers()
{
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		auto *PC = Cast<ATPSCPPPlayerController>(It->Get());
		auto *Pawn = PC ? Cast<ATPSCPPCharacter>(PC->GetPawn()) : nullptr;
		if (!Pawn || Pawn->IsEliminated())
			continue;
		FVector Eye;
		FRotator View;
		Pawn->GetFlashExposureView(Eye, View);
		const FVector To = GetActorLocation() - Eye;
		FCollisionQueryParams Trace(SCENE_QUERY_STAT(FlashExposure), false, Pawn);
		Trace.AddIgnoredActor(GetInstigator());
		if (To.Size() >= ExposureRadius)
			continue;
		FHitResult Blocker;
		if (GetWorld()->LineTraceSingleByChannel(Blocker, Eye, GetActorLocation(), ECC_Visibility, Trace))
		{
			UE_LOG(LogTemp, Verbose, TEXT("Flash occluded for %s by %s (%s)"), *Pawn->GetName(),
			       *GetNameSafe(Blocker.GetActor()), *GetNameSafe(Blocker.GetComponent()));
			continue;
		}
		const float Facing = FVector::DotProduct(View.Vector(), To.GetSafeNormal());
		const float Weight = FMath::Lerp(.13f, 1.f, FMath::SmoothStep(-.3f, .8f, Facing));
		const float Strength = Weight * (1.f - FMath::SmoothStep(150.f, ExposureRadius, float(To.Size())));
		if (Strength > .01f)
			PC->ClientFlashExposure(State.Start, Strength, RecoverySeconds);
	}
}
UFireContactComponent::UFireContactComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickInterval = .125f;
}

void UFireContactComponent::TickComponent(float DeltaTime, ELevelTick TickType,
                                          FActorComponentTickFunction *TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	CastChecked<AThrowableField>(GetOwner())->ApplyFireContact(DeltaTime);
}

void AThrowableField::ApplyFireContact(float SampleSeconds)
{
	for (TActorIterator<ATPSCPPCharacter> It(GetWorld()); It; ++It)
	{
		if (IsActorBeingDestroyed())
			break;
		if (It->IsEliminated())
			continue;
		const FVector Feet =
		    It->GetActorLocation() - FVector::UpVector * It->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		if (CoversFeet(Feet))
			UGameplayStatics::ApplyDamage(*It, SampleSeconds * FireDamagePerSecond, SourceController.Get(), this,
			                              UDamageType::StaticClass());
	}
}

void AThrowableField::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority() && State.Effect == EThrowableEffect::Flash)
		ExposePlayers();
	if (HasAuthority() && State.Effect == EThrowableEffect::Fire && !State.Ground.IsEmpty())
		NewObject<UFireContactComponent>(this)->RegisterComponent();
	if (GetNetMode() == NM_DedicatedServer)
		SetActorTickEnabled(false);
	OnRep_State();
}
void AThrowableField::OnRep_State()
{
	if (GetNetMode() == NM_DedicatedServer || !State.Duration || bPresented)
		return;
	bPresented = true;
	FGameplayCueParameters Cue;
	Cue.Location = GetActorLocation();
	UGameplayCueManager::ExecuteGameplayCue_NonReplicated(this, TPSCPPGameplayTags::Cue_Throwable_Field, Cue);
}
void AThrowableField::GetLifetimeReplicatedProps(TArray<FLifetimeProperty> &OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AThrowableField, State);
}
