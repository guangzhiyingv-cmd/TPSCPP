#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HandGrenade.generated.h"

class ATPSCPPCharacter;
class USphereComponent;
class UProjectileMovementComponent;
class UAnimSequence;
class UParticleSystem;

UCLASS()
class TPSCPP_API AHandGrenade : public AActor
{
	GENERATED_BODY()
public:
	AHandGrenade();
	bool Hold(ATPSCPPCharacter& Holder);
	void Arm();
	void Release(FVector Direction, bool Drop);
	bool IsArmed() const { return bCommitted; }
	bool HasFuse() const { return FuseEndsAt > 0.f; }
	float RemainingSeconds() const;
	void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
	enum class ETrigger { OnPress, AfterRelease, OnImpact };
	ETrigger Trigger = ETrigger::OnPress;
	// Returns the lifetime of a shell that continues to emit after activation.
	virtual float ApplyPayload(const FVector& Center);
	void FinishPayload(const FVector& Center);
	void StartFuse();
	void LifeSpanExpired() override;
	TWeakObjectPtr<AController> Thrower;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USphereComponent> Collision;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProjectileMovementComponent> Flight;
	UPROPERTY(EditDefaultsOnly, Category="Grenade|Timing", meta=(ClampMin=".1")) float FuseSeconds = 4.f;
	UPROPERTY(EditDefaultsOnly, Category="Grenade|Flight") float ThrowSpeed = 1450.f;
	UPROPERTY(EditDefaultsOnly, Category="Grenade|Flight") float UpwardSpeed = 230.f;
	UPROPERTY(EditDefaultsOnly, Category="Grenade|Damage") float BaseDamage = 140.f;
	UPROPERTY(EditDefaultsOnly, Category="Grenade|Damage") float InnerRadius = 160.f;
	UPROPERTY(EditDefaultsOnly, Category="Grenade|Damage") float OuterRadius = 550.f;
	UPROPERTY(EditDefaultsOnly, Category="Grenade|Presentation") TObjectPtr<UParticleSystem> Explosion;
	UPROPERTY(EditDefaultsOnly, Category="Grenade|Presentation") TObjectPtr<USoundBase> ExplosionSound;
	UPROPERTY(EditDefaultsOnly, Category="Grenade|Presentation") TObjectPtr<UAnimSequence> TossAnimation;
	UPROPERTY(EditDefaultsOnly, Category="Grenade|Presentation") FVector GripOffset = FVector::ZeroVector;
	UPROPERTY(EditDefaultsOnly, Category="Grenade|Presentation") float TossReleasePhase = .47f;
private:
	UPROPERTY(Replicated) float FuseEndsAt = 0.f;
	UPROPERTY(Replicated) bool bCommitted = false;
	bool bSpent = false;
	UFUNCTION(NetMulticast, Reliable) void MulticastToss(ATPSCPPCharacter* Holder, bool Release);
	UFUNCTION(NetMulticast, Reliable) void MulticastExplosion(FVector_NetQuantize Center);
};
