#include "Animation/WallTuckPose.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "Character/TPSCPPCharacter.h"

void FWallTuckPose::Prepare(const ATPSCPPCharacter* Character)
{
	Clip = Character ? Character->GetWallTuckSequence() : nullptr;
	Phase = Character ? Character->GetWallTuckAlpha() : 0.f;
}

void FWallTuckPose::Apply(FPoseContext& Output) const
{
	if (!IsActive()) return;
	FPoseContext Additive(Output, true);
	Additive.ResetToAdditiveIdentity();
	FAnimationPoseData Sample(Additive), Pose(Output);
	Clip->GetAnimationPose(Sample, FAnimExtractContext(double(Phase * Clip->GetPlayLength())));
	FAnimationRuntime::AccumulateAdditivePose(Pose, Sample, 1.f, AAT_LocalSpaceBase);
	Output.Pose.NormalizeRotations();
}
