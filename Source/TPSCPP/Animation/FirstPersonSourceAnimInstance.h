#pragma once

#include "Animation/AnimInstance.h"
#include "Weapon/WeaponData.h"
#include "FirstPersonSourceAnimInstance.generated.h"

/** Samples the local mannequin independently of the replicated locomotion graph. */
UCLASS(Transient)
class UFirstPersonSourceAnimInstance : public UAnimInstance
{
    GENERATED_BODY()

public:
    void Configure(const FFirstPersonWeaponPoses& InPoses);
    void SetAimProgress(float Value, bool bLower);
    void TriggerFire();

protected:
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;

private:
    friend struct FFirstPersonSourceProxy;

    UPROPERTY(Transient)
    FFirstPersonWeaponPoses Poses;

    float Progress = 0.f;
    float FireTime = -1.f;
    bool bUseLower = false;
};
