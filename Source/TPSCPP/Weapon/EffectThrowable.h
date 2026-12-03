#pragma once
#include "Weapon/HandGrenade.h"
#include "Weapon/ThrowableField.h"
#include "AbilitySystem/Abilities/GA_HandGrenade.h"
#include "EffectThrowable.generated.h"

UCLASS(Abstract)
class AEffectThrowable : public AHandGrenade
{
	GENERATED_BODY()
protected:
	void SetBodyAsset(UStaticMesh* Asset);
	float ApplyPayload(const FVector& Center) override;
	EThrowableEffect Effect = EThrowableEffect::Smoke;
	UPROPERTY(EditDefaultsOnly, Category="Throwable") TSubclassOf<AThrowableField> FieldClass = AThrowableField::StaticClass();
};

UCLASS()
class ASmokeGrenade : public AEffectThrowable
{
	GENERATED_BODY()
public:
	ASmokeGrenade();
};
UCLASS()
class AFlashGrenade : public AEffectThrowable
{
	GENERATED_BODY()
public:
	AFlashGrenade();
};
UCLASS()
class AFireBottle : public AEffectThrowable
{
	GENERATED_BODY()
public:
	AFireBottle();
protected:
	void BeginPlay() override;
	UFUNCTION() void OnContact(const FHitResult& Hit, const FVector& Velocity);
};
UCLASS()
class UGA_SmokeGrenade : public UGA_HandGrenade
{
	GENERATED_BODY()
public:
	UGA_SmokeGrenade();
};
UCLASS()
class UGA_FlashGrenade : public UGA_HandGrenade
{
	GENERATED_BODY()
public:
	UGA_FlashGrenade();
};
UCLASS()
class UGA_FireBottle : public UGA_HandGrenade
{
	GENERATED_BODY()
public:
	UGA_FireBottle();
};
