#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/ActorComponent.h"
#include "ThrowableField.generated.h"

class AGameStateBase;
class ATPSCPPGameState;
class UMaterialInstanceDynamic;

UENUM()
enum class EThrowableEffect : uint8 { Smoke, Flash, Fire };

USTRUCT()
struct FThrowableGroundPatch
{
	GENERATED_BODY()
	UPROPERTY() FVector_NetQuantize Center;
	UPROPERTY() FVector_NetQuantizeNormal Normal;
	// Distances to the reachable edge in eighth-turn increments, as fractions of the radius.
	UPROPERTY() uint8 Edge[8] = {};
};

USTRUCT()
struct FThrowableFieldState
{
	GENERATED_BODY()
	UPROPERTY() EThrowableEffect Effect = EThrowableEffect::Smoke;
	UPROPERTY() double Start = 0.;
	UPROPERTY() float Duration = 0.f;
	UPROPERTY() TArray<FThrowableGroundPatch> Ground;
};

// Server contact sampling is independent of each viewer's rendering frame rate.
UCLASS()
class UFireContactComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UFireContactComponent();
	void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
};

UCLASS()
class AThrowableField : public AActor
{
	GENERATED_BODY()
public:
	AThrowableField();
	void InitializeField(EThrowableEffect Effect, AController* Source, FVector Origin);
	void PlayFieldVisuals();
	void ApplyFireContact(float SampleSeconds);
	const FThrowableFieldState& GetState() const { return State; }
	bool CoversFeet(FVector Feet) const;
	void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
protected:
	void BeginPlay() override;
	void EndPlay(const EEndPlayReason::Type Reason) override;
	void Tick(float DeltaSeconds) override;
	UPROPERTY(EditDefaultsOnly, Category="Smoke") float SmokeSeconds = 14.f;
	UPROPERTY(EditDefaultsOnly, Category="Smoke") FVector SmokeExtent = FVector(355,325,185);
	UPROPERTY(EditDefaultsOnly, Category="Fire") float FireSeconds = 7.f;
	UPROPERTY(EditDefaultsOnly, Category="Fire") float PatchRadius = 105.f;
	UPROPERTY(EditDefaultsOnly, Category="Fire") float FireDamagePerSecond = 22.f;
	UPROPERTY(EditDefaultsOnly, Category="Flash") float ExposureRadius = 1500.f;
	UPROPERTY(EditDefaultsOnly, Category="Flash") float RecoverySeconds = 3.1f;
	UPROPERTY(EditDefaultsOnly, Category="Presentation") TObjectPtr<UStaticMesh> VolumeMesh;
	UPROPERTY(EditDefaultsOnly, Category="Presentation") TObjectPtr<UMaterialInterface> SmokeMaterial;
	UPROPERTY(EditDefaultsOnly, Category="Presentation") TObjectPtr<UMaterialInterface> FlashMaterial;
	UPROPERTY(EditDefaultsOnly, Category="Presentation") TObjectPtr<UMaterialInterface> FireMaterial;
	UPROPERTY(EditDefaultsOnly, Category="Presentation") TObjectPtr<UMaterialInterface> GlassMaterial;
private:
	UPROPERTY(ReplicatedUsing=OnRep_State) FThrowableFieldState State;
	TWeakObjectPtr<AController> SourceController;
	bool bPresented = false;
	UFUNCTION() void OnRep_State();
	void FindGroundPatches(FVector Origin);
	void ExposePlayers();
	void StartVisualClock();
	void SetVisualGameState(AGameStateBase* NewGameState);
	void ApplyVisualClockOffset(double Offset);
	TWeakObjectPtr<ATPSCPPGameState> VisualGameState;
	TOptional<double> VisualClockOffset;
	struct FFieldVisualMaterial
	{
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		float Delay = 0.f;
	};
	TArray<FFieldVisualMaterial> VisualMaterials;
	void AddVolume(FVector Center, FVector Extent, UMaterialInterface* Material, float Delay = 0.f, const FThrowableGroundPatch* Patch = nullptr);
	UPROPERTY(Transient) TObjectPtr<class UPointLightComponent> Light;
	UPROPERTY(Transient) TArray<TObjectPtr<class UStaticMeshComponent>> Shards;
};
