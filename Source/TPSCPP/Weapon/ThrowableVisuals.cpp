#include "Weapon/ThrowableField.h"
#include "Weapon/ThrowableFieldCue.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameState/TPSCPPGameState.h"

void UThrowableFieldCue::HandleGameplayCue(AActor *Target, EGameplayCueEvent::Type Type, const FGameplayCueParameters &)
{
	if (Type == EGameplayCueEvent::Executed)
		if (auto *Field = Cast<AThrowableField>(Target))
			Field->PlayFieldVisuals();
}

void AThrowableField::StartVisualClock()
{
	if (HasAuthority())
	{
		ApplyVisualClockOffset(0.);
		return;
	}

	GetWorld()->GameStateSetEvent.AddUObject(this, &ThisClass::SetVisualGameState);
	SetVisualGameState(GetWorld()->GetGameState());
}

void AThrowableField::SetVisualGameState(AGameStateBase* NewGameState)
{
	auto* NewClock = Cast<ATPSCPPGameState>(NewGameState);
	if (NewClock && NewClock == VisualGameState.Get()) return;
	if (auto* Previous = VisualGameState.Get())
		Previous->ServerClockUpdated.RemoveAll(this);

	// A replacement GameState has its own time origin and samples.
	VisualGameState = NewClock;
	VisualClockOffset.Reset();
	for (const auto& Entry : VisualMaterials)
		if (auto* Material = Entry.Material.Get())
			Material->SetScalarParameterValue(TEXT("Duration"), 0.f);
	if (Light) Light->SetIntensity(0.f);
	for (UStaticMeshComponent* Chip : Shards) Chip->SetVisibility(false);

	if (!NewClock) return;
	NewClock->ServerClockUpdated.AddUObject(this, &ThisClass::ApplyVisualClockOffset);
	double Offset;
	if (NewClock->TryGetServerClockOffset(Offset))
		ApplyVisualClockOffset(Offset);
}

void AThrowableField::ApplyVisualClockOffset(double Offset)
{
	const bool bFirstSample = !VisualClockOffset.IsSet();
	if (!bFirstSample && FMath::Abs(*VisualClockOffset - Offset) < .02) return;

	VisualClockOffset = Offset;
	for (const auto& Entry : VisualMaterials)
	{
		auto* Material = Entry.Material.Get();
		if (!Material) continue;
		const float Delay = Entry.Delay;
		Material->SetScalarParameterValue(TEXT("Start"), State.Start - Offset + Delay);
		if (bFirstSample)
			Material->SetScalarParameterValue(TEXT("Duration"), State.Duration - Delay);
	}
}

void AThrowableField::EndPlay(const EEndPlayReason::Type Reason)
{
	if (GetWorld()) GetWorld()->GameStateSetEvent.RemoveAll(this);
	if (auto* StateClock = VisualGameState.Get())
		StateClock->ServerClockUpdated.RemoveAll(this);
	Super::EndPlay(Reason);
}

void AThrowableField::AddVolume(FVector Center, FVector Extent, UMaterialInterface *Material, float Delay,
                                const FThrowableGroundPatch *Patch)
{
	if (!ensure(VolumeMesh && Material))
		return;
	const FVector2D Slope = Patch ? FVector2D(-Patch->Normal.X / Patch->Normal.Z, -Patch->Normal.Y / Patch->Normal.Z)
	                              : FVector2D::ZeroVector;
	const double FloorPad = Extent.X * FMath::Abs(Slope.X) + Extent.Y * FMath::Abs(Slope.Y);
	// Extend both ends of the proxy while the material keeps the original floor and flame height.
	Extent.Z += FloorPad;
	auto *Mesh = NewObject<UStaticMeshComponent>(this);
	Mesh->SetupAttachment(RootComponent);
	Mesh->SetRelativeLocation(Center - GetActorLocation());
	Mesh->SetRelativeScale3D(Extent / 50.);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCastShadow(false);
	Mesh->SetStaticMesh(VolumeMesh);
	auto *MID = UMaterialInstanceDynamic::Create(Material, Mesh);
	MID->SetScalarParameterValue(TEXT("Duration"), 0.f);
	VisualMaterials.Add({MID, Delay});
	MID->SetVectorParameterValue(TEXT("Extent"), FLinearColor(Extent.X, Extent.Y, Extent.Z, 1));
	if (Patch)
	{
		auto Edges = [&](int32 First) {
			return FLinearColor(Patch->Edge[First] / 255.f, Patch->Edge[First + 2] / 255.f,
			                    Patch->Edge[First + 4] / 255.f, Patch->Edge[First + 6] / 255.f);
		};
		MID->SetVectorParameterValue(TEXT("AxisEdges"), Edges(0));
		MID->SetVectorParameterValue(TEXT("DiagonalEdges"), Edges(1));
		MID->SetVectorParameterValue(TEXT("FloorSlope"), FLinearColor(Slope.X, Slope.Y, FloorPad, 0));
	}
	Mesh->SetMaterial(0, MID);
	Mesh->RegisterComponent();
}

void AThrowableField::PlayFieldVisuals()
{
	if (State.Effect == EThrowableEffect::Smoke)
	{
		AddVolume(GetActorLocation() + FVector::UpVector * (SmokeExtent.Z * .82), SmokeExtent, SmokeMaterial);
		StartVisualClock();
		SetActorTickEnabled(false);
		return;
	}
	const bool Fire = State.Effect == EThrowableEffect::Fire;
	if (Fire)
	{
		for (int32 I = 0; I < State.Ground.Num(); ++I)
		{
			const float Height = I == 0 ? 90.f : 70.f;
			const auto &Patch = State.Ground[I];
			AddVolume(FVector(Patch.Center) + FVector::UpVector * (Height - 3),
			          FVector(PatchRadius, PatchRadius, Height), FireMaterial, I ? .27f : 0.f, &Patch);
		}
		FRandomStream Rand(402);
		for (int32 I = 0; I < 10; ++I)
		{
			auto *Chip = NewObject<UStaticMeshComponent>(this);
			Chip->SetupAttachment(RootComponent);
			Chip->SetStaticMesh(VolumeMesh);
			Chip->SetRelativeScale3D(FVector(.012, .028, .035) * Rand.FRandRange(.55f, 1.3f));
			Chip->SetMaterial(0, GlassMaterial);
			Chip->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Chip->SetCastShadow(false);
			Chip->SetVisibility(false);
			Chip->RegisterComponent();
			Shards.Add(Chip);
		}
	}
	else
		AddVolume(GetActorLocation(), FVector(98), FlashMaterial);
	Light = NewObject<UPointLightComponent>(this);
	Light->SetupAttachment(RootComponent);
	if (Fire && !State.Ground.IsEmpty())
		Light->SetRelativeLocation(FVector(State.Ground[0].Center) - GetActorLocation() + FVector::UpVector * 48);
	Light->SetLightColor(Fire ? FLinearColor(1, .25f, .04f) : FLinearColor(1, .94f, .83f));
	Light->SetCastShadows(false);
	Light->SetAttenuationRadius(Fire ? 390.f : 920.f);
	Light->SetIntensity(0.f);
	Light->RegisterComponent();
	StartVisualClock();
}
void AThrowableField::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!VisualClockOffset.IsSet()) return;
	const float Age = FMath::Max(0., GetWorld()->GetTimeSeconds() + *VisualClockOffset - State.Start);

	if (Light)
	{
		const float Value = State.Effect == EThrowableEffect::Flash
		                        ? 120000.f * FMath::Exp(-Age * 24.f)
		                        : (2300.f + 260.f * FMath::Sin(Age * 14) + 130.f * FMath::Sin(Age * 27)) *
		                              FMath::Clamp(State.Duration - Age, 0.f, 1.f);
		Light->SetIntensity(Value);
	}
	for (int32 I = 0; I < Shards.Num(); ++I)
	{
		auto *Chip = Shards[I].Get();
		if (Age > .6f)
		{
			Chip->DestroyComponent();
			continue;
		}
		if (!Chip->IsVisible()) Chip->SetVisibility(true);
		const float A = I * 2.4f;
		Chip->SetRelativeLocation(FVector(FMath::Cos(A) * 130 * Age, FMath::Sin(A) * 130 * Age,
		                                  FMath::Max(0.f, Age * (180 + I * 8) - 490 * Age * Age)));
		Chip->SetRelativeRotation(FRotator(Age * 415, I * 37 + Age * 270, Age * 152));
	}
	if (Age > .6f)
		Shards.Reset();
}
