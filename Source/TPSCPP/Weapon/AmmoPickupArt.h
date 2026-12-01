#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Weapon/AmmoTypes.h"
#include "AmmoPickupArt.generated.h"

class UStaticMesh;
class UTexture2D;

USTRUCT(BlueprintType)
struct FAmmoPickupAppearance
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pickup")
	TObjectPtr<UStaticMesh> Mesh;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Pickup")
	TSoftObjectPtr<UTexture2D> Icon;
};

UCLASS()
class TPSCPP_API UAmmoPickupArt : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, Category="Pickup")
	TMap<EAmmoType, FAmmoPickupAppearance> Appearances;
};
