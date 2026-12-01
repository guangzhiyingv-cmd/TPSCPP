#include "Animation/RigUnit_WeaponCycle.h"
#include "Character/TPSCPPCharacter.h"
#include "Rigs/RigHierarchy.h"
#include "TwoBoneIK.h"

namespace
{
void PlaceHand(URigHierarchy& Hierarchy, const FRigElementKey& Upper, const FRigElementKey& Elbow,
    const FRigElementKey& Wrist, const FVector& Target, const FQuat& Rotation, bool bSupportHand)
{
    FTransform Shoulder = Hierarchy.GetGlobalTransform(Upper);
    FTransform Joint = Hierarchy.GetGlobalTransform(Elbow);
    FTransform Hand = Hierarchy.GetGlobalTransform(Wrist);
    if (Hand.GetLocation().Equals(Target, 0.001) && Hand.GetRotation().Equals(Rotation, UE_KINDA_SMALL_NUMBER)) return;
    AnimationCore::SolveTwoBoneIK(Shoulder, Joint, Hand, Joint.GetLocation(), Target, bSupportHand, 1., 1.08);
    Hand.SetRotation(Rotation);
    Hierarchy.SetGlobalTransform(Upper, Shoulder, false, true);
    Hierarchy.SetGlobalTransform(Elbow, Joint, false, true);
    Hierarchy.SetGlobalTransform(Wrist, Hand, false, true);
}
}

FRigUnit_WeaponCycle_Execute()
{
    const ATPSCPPCharacter* Character = Cast<ATPSCPPCharacter>(ExecuteContext.GetOwningActor());
    URigHierarchy* Hierarchy = ExecuteContext.Hierarchy;
    const USceneComponent* Body = ExecuteContext.GetOwningComponent();
    FWeaponCyclePose Pose;
    if (!Character || !Hierarchy || !Character->ReadWeaponCyclePose(Body, Pose)) return;

    static const FRigElementKey RightUpper(TEXT("Right-arm"), ERigElementType::Bone);
    static const FRigElementKey RightElbow(TEXT("Right-elbow"), ERigElementType::Bone);
    static const FRigElementKey RightWrist(TEXT("Right-wrist"), ERigElementType::Bone);
    static const FRigElementKey LeftUpper(TEXT("Left-arm"), ERigElementType::Bone);
    static const FRigElementKey LeftElbow(TEXT("Left-elbow"), ERigElementType::Bone);
    static const FRigElementKey LeftWrist(TEXT("Left-wrist"), ERigElementType::Bone);
    const FTransform Right = Hierarchy->GetGlobalTransform(RightWrist);
    FTransform Holder = Right;
    if (Pose.HeldGunInBody)
    {
        Holder = Pose.GunInWrist.Inverse() * *Pose.HeldGunInBody;
    }
    else if (Pose.BoltInWrist)
    {
        const FTransform Gun = Pose.MoveReceiver(Pose.GunInWrist * Right);
        Character->SetWeaponCycleAnchor(Body, Gun);
        Holder = Pose.GunInWrist.Inverse() * Gun;
    }
    if (Pose.GripInWrist)
    {
        const FQuat LeftRotation = Hierarchy->GetGlobalTransform(LeftWrist).GetRotation();
        PlaceHand(*Hierarchy, LeftUpper, LeftElbow, LeftWrist, Holder.TransformPosition(*Pose.GripInWrist), LeftRotation, true);
    }
    if (Pose.BoltInWrist)
    {
        const FVector Target = FMath::Lerp(Right.GetLocation(), Holder.TransformPosition(*Pose.BoltInWrist), Pose.HandWeight);
        const FQuat Rotation = FQuat::Slerp(Right.GetRotation(), Holder.GetRotation() * Pose.BoltRotationInWrist, Pose.HandWeight);
        PlaceHand(*Hierarchy, RightUpper, RightElbow, RightWrist, Target, Rotation, false);
    }
}
