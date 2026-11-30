#include "Animation/RigUnit_RifleAim.h"
#include "Character/TPSCPPCharacter.h"
#include "Rigs/RigHierarchy.h"
#include "TwoBoneIK.h"

namespace
{
// Rotating the arm also moves the muzzle. Find the point along its original ray
// that is at exactly the target's radius about the pivot, then rotate it onto target.
FQuat AimAboutPivot(const FTransform& Muzzle, const FVector& Pivot, const FVector& Target)
{
	const FVector Axis = Muzzle.GetRotation().GetAxisX();
	const FVector Offset = Muzzle.GetLocation() - Pivot;
	const FVector ToTarget = Target - Pivot;
	const double Along = FVector::DotProduct(Offset, Axis);
	const double RadiusSq = ToTarget.SizeSquared() - (Offset - Axis * Along).SizeSquared();
	if (RadiusSq <= 0. || FMath::Sqrt(RadiusSq) <= Along)
	{
		return FQuat::Identity;
	}
	return FQuat::FindBetweenVectors(Offset + Axis * (FMath::Sqrt(RadiusSq) - Along), ToTarget);
}
}

FRigUnit_RifleAim_Execute()
{
	const ATPSCPPCharacter* Character = Cast<ATPSCPPCharacter>(ExecuteContext.GetOwningActor());
	FRifleAimPose Pose;
	URigHierarchy* Hierarchy = ExecuteContext.Hierarchy;
	if (!Character || !Hierarchy || !Character->ReadRifleAimPose(ExecuteContext.GetOwningComponent(), Pose))
	{
		return;
	}
	FTransform Arm = Hierarchy->GetGlobalTransform(UpperArm);
	FTransform Joint = Hierarchy->GetGlobalTransform(Elbow);
	FTransform Hand = Hierarchy->GetGlobalTransform(Wrist);
	FVector Pivot, TargetPivot;
	FQuat Aim;
	if (Pose.OpticalEyeInHold)
	{
		Pivot = Pose.OpticalEyeInHold->GetLocation();
		TargetPivot = Pose.Target;
		Aim = FQuat::FindBetweenNormals(Pose.OpticalEyeInHold->GetRotation().GetAxisX(), Pose.ViewForward);
	}
	else
	{
		Pivot = Pose.bUseSightPivot ? Hand.TransformPosition(Pose.SightInWrist) : Arm.GetLocation();
		TargetPivot = Pivot;
		Aim = AimAboutPivot(Pose.MuzzleInWrist * Hand, Pivot, Pose.Target);
	}
	const FVector WristGoal = TargetPivot + Aim.RotateVector(Hand.GetLocation() - Pivot);
	const FVector ElbowGoal = TargetPivot + Aim.RotateVector(Joint.GetLocation() - Pivot);
	const FQuat WristRotation = Aim * Hand.GetRotation();
	AnimationCore::SolveTwoBoneIK(Arm, Joint, Hand, ElbowGoal, WristGoal, false, 1., 1.);
	Hand.SetRotation(WristRotation);
	// If the sight pivot puts the wrist beyond reach, finish aiming about the reachable wrist.
	if (!Pose.OpticalEyeInHold && !Hand.GetLocation().Equals(WristGoal, 0.001))
	{
		Hand.SetRotation(AimAboutPivot(Pose.MuzzleInWrist * Hand, Hand.GetLocation(), Pose.Target) * WristRotation);
	}
	Hierarchy->SetGlobalTransform(UpperArm, Arm, false, true);
	Hierarchy->SetGlobalTransform(Elbow, Joint, false, true);
	Hierarchy->SetGlobalTransform(Wrist, Hand, false, true);
}
