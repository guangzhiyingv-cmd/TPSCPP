#include "Animation/FirstPersonSourceAnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/WallTuckPose.h"
#include "Character/TPSCPPCharacter.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AnimSequence.h"
#include "AnimationRuntime.h"

struct FFirstPersonSourceProxy : public FAnimInstanceProxy
{
    explicit FFirstPersonSourceProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

    virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override
    {
        FAnimInstanceProxy::PreUpdate(Instance, DeltaSeconds);
        auto& Anim = *CastChecked<UFirstPersonSourceAnimInstance>(Instance);
        WallPose.Prepare(Cast<ATPSCPPCharacter>(Instance->TryGetPawnOwner()));
        const float Alpha = Anim.Progress;
        Base = Anim.Poses.Raise;
        if (Alpha >= 1.f) Base = Anim.Poses.Hold;
        BaseTime = 0.f;
        if (Base && Alpha < 1.f)
        {
            BaseTime = Alpha * Base->GetPlayLength();
        }
        Fire = Anim.Poses.FireAdditive;
        ShotTime = Anim.FireTime;
        if (Fire && ShotTime >= 0.f)
        {
            Anim.FireTime += DeltaSeconds / FMath::Max(0.01f, Anim.Poses.FireDurationScale);
            if (Anim.FireTime > Fire->GetPlayLength()) Anim.FireTime = -1.f;
        }
    }

    virtual bool Evaluate(FPoseContext& Output) override
    {
        Output.ResetToRefPose();
        if (!Base) return true;
        FAnimationPoseData Pose(Output);
        Base->GetAnimationPose(Pose, FAnimExtractContext(double(BaseTime)));
        WallPose.Apply(Output);
        if (Fire && ShotTime >= 0.f && Fire->IsValidAdditive())
        {
            FPoseContext Additive(Output, true);
            Additive.ResetToAdditiveIdentity();
            FAnimationPoseData Shot(Additive);
            Fire->GetAnimationPose(Shot, FAnimExtractContext(double(ShotTime)));
            FAnimationRuntime::AccumulateAdditivePose(Pose, Shot, 1.f, AAT_LocalSpaceBase);
            Output.Pose.NormalizeRotations();
        }
        return true;
    }

    FWallTuckPose WallPose;
    UAnimSequence* Base = nullptr;
    UAnimSequence* Fire = nullptr;
    float BaseTime = 0.f;
    float ShotTime = -1.f;
};

FAnimInstanceProxy* UFirstPersonSourceAnimInstance::CreateAnimInstanceProxy()
{
    return new FFirstPersonSourceProxy(this);
}

void UFirstPersonSourceAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy)
{
    delete static_cast<FFirstPersonSourceProxy*>(Proxy);
}

void UFirstPersonSourceAnimInstance::Configure(const FFirstPersonWeaponPoses& InPoses)
{
    Poses = InPoses;
    FireTime = -1.f;
}

void UFirstPersonSourceAnimInstance::SetAimProgress(float Value)
{
    Progress = FMath::Clamp(Value, 0.f, 1.f);
}

void UFirstPersonSourceAnimInstance::TriggerFire()
{
    FireTime = 0.f;
}
