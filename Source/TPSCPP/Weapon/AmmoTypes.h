#pragma once

#include "CoreMinimal.h"
#include "AmmoTypes.generated.h"

UENUM(BlueprintType)
enum class EAmmoType : uint8
{
	Rifle, Pistol, Shell, Sniper, Rocket, Count UMETA(Hidden)
};

USTRUCT(BlueprintType)
struct FReserveAmmoRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0"))
	int32 Starting = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0"))
	int32 Capacity = 0;
};
