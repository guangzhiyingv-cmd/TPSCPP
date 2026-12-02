#include "Character/TPSCPPCharacter.h"
#include "Misc/ScopeRWLock.h"
#include "Weapon/Weapon.h"

void ATPSCPPCharacter::UpdateWeaponCyclePresentation()
{
    AWeapon* Weapon = Combat ? Combat->GetEquippedWeapon() : nullptr;
    const bool bEquippedCycleWeapon = Weapon && Weapon->UsesWeaponCycle() && Weapon->GetOwner() == this && !bEliminated;
    const double Elapsed = bEquippedCycleWeapon ? Weapon->GetCycleElapsed() : -1.0;
    if (Elapsed < 0.)
    {
        ReleaseWeaponCycleView(WorldCycleView);
        ReleaseWeaponCycleView(LocalCycleView);
        return;
    }

    const FWeaponCycleSettings& Cycle = Weapon->GetWeaponData().Cycle;
    const double Phase = (Elapsed - Cycle.Delay) / Cycle.Duration;
    const bool bMoving = Phase >= 0. && Phase < 1.;
    const bool bShowLocal = FirstPersonWeapon == Weapon && IsShowingFirstPersonWeapon();
    if (bMoving || WorldCycleView.Gun.IsValid())
    {
        Weapon->SampleCycleMesh(*Weapon->GetWeaponMesh(), Elapsed);
    }
    if (bShowLocal && (bMoving || LocalCycleView.Gun.IsValid()))
    {
        Weapon->SampleCycleMesh(*ViewModelWeapon, Elapsed);
    }

    if (bMoving)
    {
        UpdateWeaponCycleView(WorldCycleView, *Weapon, GetCustomMesh(), Weapon->GetWeaponMesh(), Phase);
        if (bShowLocal) UpdateWeaponCycleView(LocalCycleView, *Weapon, FirstPersonBody, ViewModelWeapon, Phase);
        else ReleaseWeaponCycleView(LocalCycleView);
        Weapon->UpdateCycleEffects(bShowLocal ? *ViewModelWeapon : *Weapon->GetWeaponMesh(), Elapsed);
    }
    else
    {
        ReleaseWeaponCycleView(WorldCycleView);
        ReleaseWeaponCycleView(LocalCycleView);
    }
}

void ATPSCPPCharacter::UpdateWeaponCycleView(FWeaponCycleView& View, const AWeapon& Weapon,
    USkeletalMeshComponent* Body, USkeletalMeshComponent* Gun, double Phase)
{
    if (!Body || !Gun || Gun->GetAttachParent() != Body) return;
    if (View.Gun.Get() != Gun || View.Body.Get() != Body)
    {
        ReleaseWeaponCycleView(View);
        View.Gun = Gun;
        View.Body = Body;
        View.Socket = Gun->GetAttachSocketName();
        View.RestAttachment = Gun->GetRelativeTransform();
        if (&View == &LocalCycleView && !Weapon.GetWeaponData().Cycle.RightHandBone.IsNone())
        {
            // Carry the gun on the view rig while the actual right wrist leaves its grip.
            View.HeldGunInBody = Gun->GetComponentTransform().GetRelativeTransform(Body->GetComponentTransform());
            Gun->AttachToComponent(Body, FAttachmentTransformRules::KeepWorldTransform);
            Gun->SetRelativeTransform(*View.HeldGunInBody);
        }
    }

    const FWeaponCycleSettings& Cycle = Weapon.GetWeaponData().Cycle;
    const FTransform GunInWrist = View.RestAttachment * Body->GetSocketTransform(View.Socket, RTS_ParentBoneSpace);
    FWeaponCyclePose Pose;
    Pose.Body = Body;
    Pose.GunInWrist = GunInWrist;
    Pose.HeldGunInBody = View.HeldGunInBody;
    const FName Support = Weapon.GetWeaponData().SupportHandSocket;
    FTransform Grip;
    if (&View == &WorldCycleView)
    {
        if (Weapon.GetWorldSupportHandTransform(Grip))
            Pose.GripInWrist = GunInWrist.TransformPosition(Grip.GetLocation());
    }
    else if (Gun->DoesSocketExist(Support))
    {
        Pose.GripInWrist = GunInWrist.TransformPosition(Gun->GetSocketTransform(Support, RTS_Component).GetLocation());
    }

    if (!Cycle.RightHandBone.IsNone() && Gun->DoesSocketExist(Cycle.RightHandBone))
    {
        const FTransform Bolt = Gun->GetSocketTransform(Cycle.RightHandBone, RTS_Component);
        const float Motion = FMath::SmoothStep(0., .43, Phase) * (1. - FMath::SmoothStep(.53, 1., Phase));
        FTransform Muzzle;
        if (Weapon.GetMuzzleTransform(Gun, RTS_Component, Muzzle))
        {
            Pose.BarrelAxis = Muzzle.GetRotation().GetAxisX();
            Pose.RollRadians = FMath::DegreesToRadians(Cycle.BoltBodyRoll * Motion);
            Pose.DropInBody = Body->GetComponentTransform().InverseTransformVector(
                FVector::DownVector * (Cycle.BoltBodyDrop * Motion));
            if (View.HeldGunInBody)
            {
                FTransform Receiver = Pose.MoveReceiver(*View.HeldGunInBody);
                static const FName Ocular(TEXT("ADS_Ocular"));
                if (Gun->DoesSocketExist(Ocular))
                {
                    // Roll about the eyepiece and keep the optical exit pupil in view.
                    const FVector Pivot = Gun->GetSocketTransform(Ocular, RTS_Component).GetLocation();
                    const FVector EyeGoal = View.HeldGunInBody->TransformPosition(Pivot) +
                        Cycle.ScopedDropFraction * Pose.DropInBody;
                    Receiver.AddToTranslation(EyeGoal - Receiver.TransformPosition(Pivot));
                }
                Pose.HeldGunInBody = Receiver;
                Gun->SetRelativeTransform(*Pose.HeldGunInBody);
            }
        }
        Pose.BoltInWrist = GunInWrist.TransformPosition(Bolt.TransformPositionNoScale(Cycle.RightHandOffset));
        Pose.HandWeight = FMath::SmoothStep(0.f, .16f, float(Phase)) * (1.f - FMath::SmoothStep(.84f, 1.f, float(Phase)));
        Pose.BoltRotationInWrist = GunInWrist.GetRotation() * Bolt.GetRotation() *
            Cycle.RightHandGripRotation.Quaternion() * GunInWrist.GetRotation().Inverse();
        if (!View.HeldGunInBody && !View.BoneFinalized.IsValid())
        {
            const bool bLocal = &View == &LocalCycleView;
            View.BoneFinalized = Body->RegisterOnBoneTransformsFinalizedDelegate(
                FOnBoneTransformsFinalizedMultiCast::FDelegate::CreateUObject(this, &ATPSCPPCharacter::FinalizeWeaponCycleView, bLocal));
        }
    }
    FWriteScopeLock Lock(RiflePoseLock);
    View.Pose = Pose;
}

void ATPSCPPCharacter::ReleaseWeaponCycleView(FWeaponCycleView& View)
{
    if (!View.Gun.IsValid() && !View.Body.IsValid()) return;
    if (USkeletalMeshComponent* Body = View.Body.Get())
    {
        if (View.BoneFinalized.IsValid()) Body->UnregisterOnBoneTransformsFinalizedDelegate(View.BoneFinalized);
        if (USkeletalMeshComponent* Gun = View.Gun.Get(); Gun && Gun->GetAttachParent() == Body)
        {
            if (View.HeldGunInBody)
            {
                Gun->AttachToComponent(Body, FAttachmentTransformRules::KeepWorldTransform, View.Socket);
            }
            if (View.HeldGunInBody || View.BoneFinalized.IsValid()) Gun->SetRelativeTransform(View.RestAttachment);
        }
    }
    FWriteScopeLock Lock(RiflePoseLock);
    View = {};
}

void ATPSCPPCharacter::FinalizeWeaponCycleView(bool bLocal)
{
    FWeaponCycleView& View = bLocal ? LocalCycleView : WorldCycleView;
    TOptional<FTransform> Anchor;
    {
        FWriteScopeLock Lock(RiflePoseLock);
        Anchor = View.AnchoredGun;
        View.AnchoredGun.Reset();
    }
    if (Anchor && View.Gun.IsValid() && View.Body.IsValid())
    {
        const FTransform Socket = View.Body->GetSocketTransform(View.Socket, RTS_Component);
        View.Gun->SetRelativeTransform(Anchor->GetRelativeTransform(Socket));
    }
}

bool ATPSCPPCharacter::ReadWeaponCyclePose(const USceneComponent* Body, FWeaponCyclePose& OutPose) const
{
    FReadScopeLock Lock(RiflePoseLock);
    for (const FWeaponCycleView* View : {&LocalCycleView, &WorldCycleView})
    {
        if (Body && Body == View->Pose.Body)
        {
            OutPose = View->Pose;
            return true;
        }
    }
    return false;
}

void ATPSCPPCharacter::SetWeaponCycleAnchor(const USceneComponent* Body, const FTransform& GunInBody) const
{
    FWriteScopeLock Lock(RiflePoseLock);
    const FWeaponCycleView& View = Body == LocalCycleView.Pose.Body ? LocalCycleView : WorldCycleView;
    if (Body == View.Pose.Body) View.AnchoredGun = GunInBody;
}

FTransform ATPSCPPCharacter::GetWeaponRestAttachment(const USkeletalMeshComponent* Gun) const
{
    if (Gun == LocalCycleView.Gun.Get()) return LocalCycleView.RestAttachment;
    if (Gun == WorldCycleView.Gun.Get()) return WorldCycleView.RestAttachment;
    return Gun->GetRelativeTransform();
}
