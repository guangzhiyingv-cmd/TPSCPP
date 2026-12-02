#include "Animation/TPSCPPAnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/WallTuckPose.h"
#include "Character/TPSCPPCharacter.h"

namespace
{
class FLocomotionAnimProxy final : public FAnimInstanceProxy
{
public:
	explicit FLocomotionAnimProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	void PreEvaluateAnimation(UAnimInstance* Instance) override
	{
		FAnimInstanceProxy::PreEvaluateAnimation(Instance);
		const auto* Character = Cast<ATPSCPPCharacter>(Instance->TryGetPawnOwner());
		WallPose.Prepare(Character);
		Angle = Character ? Character->GetLeanAngle() : 0.f;
		if (Angle != 0.f)
			Axis = Instance->GetSkelMeshComponent()->GetComponentTransform()
				.InverseTransformVectorNoScale(Character->GetActorForwardVector());
	}

	bool Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* Root) override
	{
		if ((Angle == 0.f && !WallPose.IsActive()) || Root != GetRootNode()) return false;
		EvaluateAnimationNode_WithRoot(Output, Root);
		WallPose.Apply(Output);
		if (Angle != 0.f)
		{
			Bend(Output.Pose, TEXT("spine_01"), .65f);
			Bend(Output.Pose, TEXT("spine_03"), .35f);
		}
		return true;
	}

private:
	void Bend(FCompactPose& Output, FName Name, float Weight) const
	{
		const auto& Bones = Output.GetBoneContainer();
		const auto Spine = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Bones.GetPoseBoneIndexForBoneName(Name)));
		if (!Spine.IsValid()) return;
		FCSPose<FCompactPose> Pose;
		Pose.InitPose(Output);
		const FQuat Parent = Pose.GetComponentSpaceTransform(Output.GetParentBoneIndex(Spine)).GetRotation();
		const FQuat Rotation(Parent.UnrotateVector(Axis), FMath::DegreesToRadians(-Angle * Weight));
		Output[Spine].SetRotation((Rotation * Output[Spine].GetRotation()).GetNormalized());
	}

	FWallTuckPose WallPose;
	float Angle = 0.f;
	FVector Axis = FVector::ForwardVector;
};
}

FAnimInstanceProxy* UTPSCPPAnimInstance::CreateAnimInstanceProxy()
{
	return new FLocomotionAnimProxy(this);
}

void UTPSCPPAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy)
{
	delete static_cast<FLocomotionAnimProxy*>(Proxy);
}
