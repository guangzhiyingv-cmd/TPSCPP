#include "Character/TPSCPPCharacter.h"
#include "Animation/FirstPersonBodyAnimInstance.h"
#include "Animation/FirstPersonSourceAnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Weapon/Weapon.h"
#include "TPSCPP.h"
#include "Misc/ScopeRWLock.h"

namespace
{
USkeletalMeshComponent* CreateLocalMesh(ATPSCPPCharacter& Character, FName Name, USceneComponent& Parent)
{
    auto* Mesh = NewObject<USkeletalMeshComponent>(&Character, Name);
    Mesh->SetupAttachment(&Parent);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetGenerateOverlapEvents(false);
    Mesh->SetCastShadow(false);
    Mesh->SetOnlyOwnerSee(true);
    Mesh->SetVisibility(false);
    Mesh->SetDisablePostProcessBlueprint(true);
    Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Mesh->bEnableUpdateRateOptimizations = false;
    // Sample the hand rig after the player camera has published this frame's aim.
    Mesh->SetTickGroup(TG_PostUpdateWork);
    Mesh->SetForcedLOD(1);
    Mesh->RegisterComponent();
    Mesh->AddTickPrerequisiteComponent(&Parent);
    return Mesh;
}

void EvaluateLocalPose(USkeletalMeshComponent& Mesh)
{
    Mesh.TickAnimation(0.f, false);
    Mesh.RefreshBoneTransforms();
}
}

void ATPSCPPCharacter::PrepareFirstPersonWeapon(AWeapon* Weapon)
{
    if (!Weapon || !FirstPersonBodyClass || !CustomMesh) return;
    const auto& Poses = Weapon->GetWeaponData().FirstPersonPoses;
    if (!Poses.Raise) return;
    if (!Poses.Hold || !Poses.Lower || !Poses.FireAdditive || !Poses.FireAdditive->IsValidAdditive())
    {
        UE_LOG(LogTPSCPP, Error, TEXT("Incomplete first-person poses for %s"), *Weapon->GetName());
        return;
    }
    if (!CustomMesh->DoesSocketExist(FirstPersonGripSocket) || !Weapon->WeaponMesh->DoesSocketExist(TEXT("LeftHandSocket")))
    {
        UE_LOG(LogTPSCPP, Error, TEXT("Cannot place rifle grip for %s on %s"), *Weapon->GetName(), *CustomMesh->GetName());
        return;
    }

    if (!FirstPersonSource)
    {
        FirstPersonSource = CreateLocalMesh(*this, TEXT("FirstPersonSource"), *FPS_Camera);
        FirstPersonSource->AddTickPrerequisiteComponent(ADSTimeline);
        FirstPersonBody = CreateLocalMesh(*this, TEXT("FirstPersonBody"), *FirstPersonSource);
    }
    FirstPersonSource->SetComponentTickEnabled(true);
    FirstPersonBody->SetComponentTickEnabled(true);
    FirstPersonSource->SetRelativeTransform(FTransform::Identity);
    FirstPersonSource->SetSkeletalMeshAsset(GetMesh()->GetSkeletalMeshAsset());
    FirstPersonSource->SetAnimInstanceClass(UFirstPersonSourceAnimInstance::StaticClass());
    FirstPersonBody->SetSkeletalMeshAsset(CustomMesh->GetSkeletalMeshAsset());
    FirstPersonBody->SetRelativeTransform(CustomMesh->GetRelativeTransform());
    FirstPersonBody->SetAnimInstanceClass(FirstPersonBodyClass);
    FirstPersonBody->SetOverlayMaterial(CustomMesh->GetOverlayMaterial());
    for (int32 Index = 0; Index < CustomMesh->GetNumMaterials(); ++Index)
    {
        FirstPersonBody->SetMaterial(Index, CustomMesh->GetMaterial(Index));
    }
    for (const FName Bone : FirstPersonHiddenBones)
    {
        if (FirstPersonBody->GetBoneIndex(Bone) != INDEX_NONE)
            FirstPersonBody->HideBoneByName(Bone, PBO_None);
    }

    auto* SourceAnim = Cast<UFirstPersonSourceAnimInstance>(FirstPersonSource->GetAnimInstance());
    auto* BodyAnim = Cast<UFirstPersonBodyAnimInstance>(FirstPersonBody->GetAnimInstance());
    if (!SourceAnim || !BodyAnim)
    {
        UE_LOG(LogTPSCPP, Error, TEXT("Cannot initialize first-person poses for %s with %s"),
            *GetNameSafe(CustomMesh->GetSkeletalMeshAsset()), *GetNameSafe(FirstPersonBodyClass.Get()));
        FirstPersonSource->SetComponentTickEnabled(false);
        FirstPersonBody->SetComponentTickEnabled(false);
        return;
    }

    // Keep the character at its authored size even when the appearance scales its hand socket.
    FTransform Attachment = Poses.GripOffset;
    const FTransform SocketInView = FirstPersonBody->GetSocketTransform(FirstPersonGripSocket)
        .GetRelativeTransform(FPS_Camera->GetComponentTransform());
    Attachment.SetScale3D(Attachment.GetScale3D() * FTransform::GetSafeScaleReciprocal(SocketInView.GetScale3D()));
    const FTransform Grip = Weapon->WeaponMesh->GetSocketTransform(TEXT("LeftHandSocket"), RTS_Component)
        * Attachment * FirstPersonBody->GetSocketTransform(FirstPersonGripSocket, RTS_ParentBoneSpace);
    BodyAnim->SetLeftHandGrip(Grip, true);
    SourceAnim->Configure(Poses);
    SourceAnim->SetAimProgress(1.f, false);
    EvaluateLocalPose(*FirstPersonSource);
    EvaluateLocalPose(*FirstPersonBody);

    ViewModelWeapon->AttachToComponent(FirstPersonBody, FAttachmentTransformRules::SnapToTargetIncludingScale, FirstPersonGripSocket);
    ViewModelWeapon->SetRelativeTransform(Attachment);
    // Keep the authored sight picture, moving the entire rig rather than pulling the rifle out of the wrist.
    const FTransform HoldInSource = ViewModelWeapon->GetComponentTransform().GetRelativeTransform(FirstPersonSource->GetComponentTransform());
    const FTransform SightAligned(FPSWeaponRelativeRotation, Weapon->FPSWeaponRelativeLocation, Poses.GripOffset.GetScale3D());
    FirstPersonSource->SetRelativeTransform(HoldInSource.Inverse() * SightAligned);
    FirstPersonWeapon = Weapon;
    bUseLowerClip = false;
    SetFirstPersonPose(0.f);
    EvaluateLocalPose(*FirstPersonSource);
    EvaluateLocalPose(*FirstPersonBody);
}

bool ATPSCPPCharacter::IsShowingFirstPersonWeapon() const
{
    return IsLocallyControlled() && ViewModelWeapon->IsVisible();
}

void ATPSCPPCharacter::OnEquippedWeaponChanged()
{
    if (!FirstPersonWeapon || FirstPersonWeapon == Combat->GetEquippedWeapon()) return;
    if (AimState == EAimState::ADS) DoADSEnd();
    FinishLocalADSView();
}

void ATPSCPPCharacter::SetFirstPersonPose(float Alpha)
{
    if (auto* Anim = Cast<UFirstPersonSourceAnimInstance>(FirstPersonSource->GetAnimInstance()))
    {
        Anim->SetAimProgress(Alpha, bLoweringFirstPerson && bUseLowerClip);
    }
}

void ATPSCPPCharacter::ReleaseFirstPersonWeapon()
{
    if (!FirstPersonWeapon) return;
    FirstPersonWeapon->WeaponMesh->SetVisibility(true);
    ViewModelWeapon->AttachToComponent(FPS_Camera, FAttachmentTransformRules::SnapToTargetIncludingScale);
    FirstPersonBody->SetVisibility(false);
    FirstPersonBody->SetComponentTickEnabled(false);
    FirstPersonSource->SetComponentTickEnabled(false);
    {
        FWriteScopeLock Lock(RiflePoseLock);
        LocalRiflePose = {};
    }
    FirstPersonWeapon = nullptr;
    bUseLowerClip = false;
}

void ATPSCPPCharacter::FinishADSWeaponTimeline()
{
    if (bLoweringFirstPerson) FinishLocalADSView();
}
