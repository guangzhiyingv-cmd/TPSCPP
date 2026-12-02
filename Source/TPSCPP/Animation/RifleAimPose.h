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
	FVector BarrelAxis = FVector::ForwardVector;
	FVector DropInBody = FVector::ZeroVector;
	float RollRadians = 0.f;

	FTransform MoveReceiver(FTransform Gun) const
	{
		const FVector Axis = Gun.TransformVectorNoScale(BarrelAxis);
		Gun.SetRotation(FQuat(Axis, RollRadians) * Gun.GetRotation());
		Gun.AddToTranslation(DropInBody);
		return Gun;
	}
};

struct FRifleAimPose
{
	const USceneComponent* Mesh = nullptr;
	FTransform MuzzleInWrist = FTransform::Identity;
	TOptional<FVector> ContactInWrist;
	bool bShoulderTube = false;
	float ShoulderWeight = 0.f;
	FVector Target = FVector::ZeroVector;
	float AimWeight = 1.f;
	bool bFirstPerson = false;
	TOptional<FVector> LookPivotInWrist;
	// The optical frame is sampled from the unmodified hold, so alignment preserves animated recoil.
	TOptional<FTransform> OpticalEyeInHold;
	FVector ViewForward = FVector::ForwardVector;
	FQuat LookSway = FQuat::Identity;
};
