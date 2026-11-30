#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "RifleAimPose.generated.h"

class AWeapon;
class USceneComponent;

USTRUCT()
struct FRifleVisualTarget
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<AWeapon> Weapon = nullptr;
	UPROPERTY()
	FVector_NetQuantize100 Point = FVector::ZeroVector;
	UPROPERTY()
	FVector_NetQuantize100 Eye = FVector::ZeroVector;
};

// Published on the game thread, then copied by each mesh's concurrent rig evaluation.
struct FRifleAimPose
{
	const USceneComponent* Mesh = nullptr;
	FTransform MuzzleInWrist = FTransform::Identity;
	FVector SightInWrist = FVector::ZeroVector;
	FVector Target = FVector::ZeroVector;
	bool bUseSightPivot = false;
	// The optical frame is sampled from the unmodified hold, so alignment preserves animated recoil.
	TOptional<FTransform> OpticalEyeInHold;
	FVector ViewForward = FVector::ForwardVector;
};
