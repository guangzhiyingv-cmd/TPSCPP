#pragma once

#include "Animation/AnimInstance.h"
#include "FirstPersonBodyAnimInstance.generated.h"

UCLASS()
class UFirstPersonBodyAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	// Called by the local presentation when its rifle attachment or grip state changes.
	void SetLeftHandGrip(const FTransform& GripInRightWrist, bool bEnabled);

protected:
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Rifle Grip")
	FTransform GripRelativeToWrist = FTransform::Identity;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "Rifle Grip")
	FVector GripXAxis = FVector::ForwardVector;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "Rifle Grip")
	FVector GripZAxis = FVector::UpVector;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "Rifle Grip")
	bool bGripEnabled = false;
};
