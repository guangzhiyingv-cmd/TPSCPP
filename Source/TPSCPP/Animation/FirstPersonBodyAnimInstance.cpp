#include "Animation/FirstPersonBodyAnimInstance.h"

void UFirstPersonBodyAnimInstance::SetLeftHandGrip(const FTransform& GripInRightWrist, bool bEnabled)
{
	GripRelativeToWrist = GripInRightWrist;
	GripXAxis = GripInRightWrist.GetRotation().GetAxisX();
	GripZAxis = GripInRightWrist.GetRotation().GetAxisZ();
	bGripEnabled = bEnabled;
}
