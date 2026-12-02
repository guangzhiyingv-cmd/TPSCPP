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
	SupportWeight = 1.f;
	if (!Character || !Hierarchy || !Character->ReadRifleAimPose(ExecuteContext.GetOwningComponent(), Pose, SupportWeight))
	{
		return;
	}
	const bool bSway = Pose.LookPivotInWrist.IsSet() && !Pose.LookSway.Equals(FQuat::Identity, UE_SMALL_NUMBER);
	if (Pose.bFirstPerson && !Pose.OpticalEyeInHold && !bSway)
	{
		return;
	}
	FTransform Arm = Hierarchy->GetGlobalTransform(UpperArm);
	FTransform Joint = Hierarchy->GetGlobalTransform(Elbow);
	FTransform Hand = Hierarchy->GetGlobalTransform(Wrist);
	FVector Pivot = Arm.GetLocation();
	FVector TargetPivot = Pivot;
	FQuat Aim = FQuat::Identity;
	if (Pose.OpticalEyeInHold)
	{
		Pivot = Pose.OpticalEyeInHold->GetLocation();
		TargetPivot = Pose.Target;
		Aim = FQuat::FindBetweenNormals(Pose.OpticalEyeInHold->GetRotation().GetAxisX(), Pose.ViewForward);
	}
	else if (!Pose.bFirstPerson)
	{
		if (Pose.AimWeight <= UE_SMALL_NUMBER) return;
		const FTransform Muzzle = Pose.MuzzleInWrist * Hand;
		Aim = FQuat::Slerp(FQuat::Identity, AimAboutPivot(Muzzle, Pivot, Pose.Target), Pose.AimWeight);
		if (Pose.ContactInWrist)
		{
			const FVector Left = Hierarchy->GetGlobalTransform(FRigElementKey(TEXT("Left-arm"), ERigElementType::Bone)).GetLocation();
			const FVector Chest = Hierarchy->GetGlobalTransform(FRigElementKey(TEXT("Chest"), ERigElementType::Bone)).GetLocation();
			const FVector Neck = Hierarchy->GetGlobalTransform(FRigElementKey(TEXT("Neck"), ERigElementType::Bone)).GetLocation();
			const FVector Right = (Pivot - Left).GetSafeNormal();
			const FVector Forward = FVector::CrossProduct(Right, Neck - Chest).GetSafeNormal();
			const FVector Up = FVector::CrossProduct(Forward, Right);
			const FVector Offset = Pose.bShoulderTube ? TubeShoulderOffset : StockShoulderOffset;
			const FVector Anchor = Pivot + Forward * Offset.X + Right * Offset.Y + Up * Offset.Z;
			const FVector Normal = Pose.bShoulderTube ? Up : Forward;
			const FVector Contact = Hand.TransformPosition(*Pose.ContactInWrist);
			const FVector AimedContact = Pivot + Aim.RotateVector(Contact - Pivot);
			const FVector Gap = Anchor - AimedContact;
			FVector Clearance = Normal * FMath::Max(0., FVector::DotProduct(Gap, Normal));
			if (Pose.bShoulderTube)
			{
				Clearance += Right * FMath::Max(0., FVector::DotProduct(Gap, Right));
			}
			const FVector Move = FMath::Lerp(Clearance, Gap, Pose.ShoulderWeight) * Pose.AimWeight;
			if (!Move.IsNearlyZero())
			{
				Pivot = Contact;
				TargetPivot = AimedContact + Move;
				FTransform Shifted = Muzzle;
				Shifted.AddToTranslation(TargetPivot - Contact);
				Aim = FQuat::Slerp(FQuat::Identity, AimAboutPivot(Shifted, TargetPivot, Pose.Target), Pose.AimWeight);
			}
		}
	}

	if (bSway)
	{
		// Locate the muzzle or front sight after optical alignment, then rotate about that point.
		const FVector LookPivot = TargetPivot + Aim.RotateVector(Hand.TransformPosition(*Pose.LookPivotInWrist) - Pivot);
		TargetPivot = LookPivot + Pose.LookSway.RotateVector(TargetPivot - LookPivot);
		Aim = Pose.LookSway * Aim;
	}

	const FVector WristGoal = TargetPivot + Aim.RotateVector(Hand.GetLocation() - Pivot);
	const FVector ElbowGoal = TargetPivot + Aim.RotateVector(Joint.GetLocation() - Pivot);
	const FQuat WristRotation = Aim * Hand.GetRotation();
	AnimationCore::SolveTwoBoneIK(Arm, Joint, Hand, ElbowGoal, WristGoal, false, 1., 1.);
	Hand.SetRotation(WristRotation);
	if (!Pose.bFirstPerson && !Hand.GetLocation().Equals(WristGoal, 0.001))
	{
		const FQuat Correction = AimAboutPivot(Pose.MuzzleInWrist * Hand, Hand.GetLocation(), Pose.Target);
		Hand.SetRotation(FQuat::Slerp(FQuat::Identity, Correction, Pose.AimWeight) * WristRotation);
	}
	Hierarchy->SetGlobalTransform(UpperArm, Arm, false, true);
	Hierarchy->SetGlobalTransform(Elbow, Joint, false, true);
	Hierarchy->SetGlobalTransform(Wrist, Hand, false, true);
}
