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
struct FWeaponCyclePose
{
	const USceneComponent* Body = nullptr;
	TOptional<FVector> GripInWrist;
	FTransform GunInWrist = FTransform::Identity;
	TOptional<FTransform> HeldGunInBody;
	TOptional<FVector> BoltInWrist;
	FQuat BoltRotationInWrist = FQuat::Identity;
	float HandWeight = 0.f;
};

struct FRifleAimPose
{
	const USceneComponent* Mesh = nullptr;
	FTransform MuzzleInWrist = FTransform::Identity;
	FVector Target = FVector::ZeroVector;
	bool bFirstPerson = false;
	TOptional<FVector> LookPivotInWrist;
	// The optical frame is sampled from the unmodified hold, so alignment preserves animated recoil.
	TOptional<FTransform> OpticalEyeInHold;
	FVector ViewForward = FVector::ForwardVector;
	FQuat LookSway = FQuat::Identity;
};
