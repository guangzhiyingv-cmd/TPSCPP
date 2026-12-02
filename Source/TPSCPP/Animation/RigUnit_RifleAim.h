#pragma once

#include "Units/RigUnit.h"
#include "RigUnit_RifleAim.generated.h"

USTRUCT(meta=(DisplayName="Aim Rifle With Right Arm", Category="Character|Arms"))
struct TPSCPP_API FRigUnit_RifleAim : public FRigUnitMutable
{
	GENERATED_BODY()

	UPROPERTY(meta=(Output))
	float SupportWeight = 1.f;

	/** Shoulder patch in the torso frame: forward, right, up (mesh-space cm). */
	UPROPERTY(meta=(Input))
	FVector StockShoulderOffset = FVector(4.20, -.2, -.7);

	UPROPERTY(meta=(Input))
	FVector TubeShoulderOffset = FVector(0., 4.35, -1.55);

	RIGVM_METHOD()
	virtual void Execute() override;

	UPROPERTY(meta=(Input))
	FRigElementKey UpperArm = FRigElementKey(TEXT("Right-arm"), ERigElementType::Bone);
	UPROPERTY(meta=(Input))
	FRigElementKey Elbow = FRigElementKey(TEXT("Right-elbow"), ERigElementType::Bone);
	UPROPERTY(meta=(Input))
	FRigElementKey Wrist = FRigElementKey(TEXT("Right-wrist"), ERigElementType::Bone);
};
