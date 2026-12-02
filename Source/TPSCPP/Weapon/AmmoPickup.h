#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Weapon/AmmoTypes.h"
#include "AmmoPickup.generated.h"

UCLASS()
class TPSCPP_API AAmmoPickup : public AActor
{
	GENERATED_BODY()
public:
	AAmmoPickup();
	virtual void BeginPlay() override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PostInitializeComponents() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, ReplicatedUsing=ApplyAppearance, Category="Ammo")
	EAmmoType AmmoType = EAmmoType::Rifle;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Replicated, Category="Ammo", meta=(ClampMin="1"))
	int32 Quantity = 30;

	void Collect(class UCombatComponent& Combat);
	void SetMapQuantity(int32 Amount);

	UPROPERTY(EditDefaultsOnly, Category="Appearance")
	TObjectPtr<class UAmmoPickupArt> PickupArt;

private:
	bool bPlacementWasAlwaysRelevant = false;
	UFUNCTION()
	void ApplyAppearance();

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<class USphereComponent> PickupArea;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<class UStaticMeshComponent> Box;
};
