#include "Animation/FirstPersonSourceAnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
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
        const float Alpha = Anim.Progress;
        Base = Anim.bUseLower ? Anim.Poses.Lower : Anim.Poses.Raise;
        if (Alpha >= 1.f) Base = Anim.Poses.Hold;
        BaseTime = 0.f;
        if (Base && Alpha < 1.f)
        {
            const float Phase = Anim.bUseLower ? 1.f - Alpha : Alpha;
            BaseTime = Phase * Base->GetPlayLength();
        }
        Fire = Anim.Poses.FireAdditive;
        ShotTime = Anim.FireTime;
        if (Fire && ShotTime >= 0.f)
        {
            Anim.FireTime += DeltaSeconds;
            if (Anim.FireTime > Fire->GetPlayLength()) Anim.FireTime = -1.f;
        }
    }

    virtual bool Evaluate(FPoseContext& Output) override
    {
        Output.ResetToRefPose();
        if (!Base) return true;
        FAnimationPoseData Pose(Output);
        Base->GetAnimationPose(Pose, FAnimExtractContext(double(BaseTime)));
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

void UFirstPersonSourceAnimInstance::SetAimProgress(float Value, bool bLower)
{
    Progress = FMath::Clamp(Value, 0.f, 1.f);
    bUseLower = bLower;
}

void UFirstPersonSourceAnimInstance::TriggerFire()
{
    FireTime = 0.f;
}
