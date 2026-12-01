#include "Character/TPSCPPCharacter.h"
#include "Animation/FirstPersonBodyAnimInstance.h"
#include "Animation/FirstPersonSourceAnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/Image.h"
#include "Components/ScopeReticleComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "PlayerController/TPSCPPPlayerController.h"
#include "Weapon/Weapon.h"
#include "TPSCPP.h"
#include "Misc/ScopeRWLock.h"

namespace
{
const FName OcularSocket(TEXT("ADS_Ocular"));
const FName EyeSocket(TEXT("ADS_Eye"));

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
    if (!Poses.Hold || !Poses.FireAdditive || !Poses.FireAdditive->IsValidAdditive())
    {
        UE_LOG(LogTPSCPP, Error, TEXT("Incomplete first-person poses for %s"), *Weapon->GetName());
        return;
    }
    if (!CustomMesh->DoesSocketExist(FirstPersonGripSocket))
    {
        UE_LOG(LogTPSCPP, Error, TEXT("Cannot place weapon grip for %s on %s"), *Weapon->GetName(), *CustomMesh->GetName());
        return;
    }

    if (!FirstPersonSource)
    {
        FirstPersonSource = CreateLocalMesh(*this, TEXT("FirstPersonSource"), *FirstPersonLeanPivot);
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
    FTransform Grip = FTransform::Identity;
    const bool bHasGrip = Weapon->GetSupportHandTransform(Grip);
    if (bHasGrip)
    {
        Grip = Grip * Attachment * FirstPersonBody->GetSocketTransform(FirstPersonGripSocket, RTS_ParentBoneSpace);
    }
    BodyAnim->SetLeftHandGrip(Grip, bHasGrip);
    SourceAnim->Configure(Poses);
    SourceAnim->SetAimProgress(1.f);
    EvaluateLocalPose(*FirstPersonSource);
    EvaluateLocalPose(*FirstPersonBody);

    ViewModelWeapon->AttachToComponent(FirstPersonBody, FAttachmentTransformRules::SnapToTargetIncludingScale, FirstPersonGripSocket);
    ViewModelWeapon->SetRelativeTransform(Attachment);
    FirstPersonOpticalEyeInHold.Reset();
    const auto* GunMesh = Weapon->GetWeaponMesh();
    const bool bOcular = GunMesh->DoesSocketExist(OcularSocket);
    const bool bEye = GunMesh->DoesSocketExist(EyeSocket);
    bHasOpticalSight = bOcular || bEye;
    if (bHasOpticalSight)
    {
        const FTransform Ocular = GunMesh->GetSocketTransform(OcularSocket, RTS_Component);
        const FVector Axis = Ocular.GetRotation().GetAxisX();
        const FVector ToEye = GunMesh->GetSocketTransform(EyeSocket, RTS_Component).GetLocation() - Ocular.GetLocation();
        const double Relief = -FVector::DotProduct(ToEye, Axis);
        if (bOcular && bEye && Relief > UE_SMALL_NUMBER && (ToEye + Relief * Axis).IsNearlyZero(0.01))
        {
            const FTransform GunInBody = ViewModelWeapon->GetComponentTransform().GetRelativeTransform(FirstPersonBody->GetComponentTransform());
            const FTransform EyeInGun(Ocular.GetRotation(), Ocular.GetLocation() - Axis * Relief);
            FirstPersonOpticalEyeInHold = EyeInGun * GunInBody;
        }
        else
        {
            UE_LOG(LogTPSCPP, Warning, TEXT("%s: place ADS_Eye behind ADS_Ocular on its local X axis; skipping first-person optical alignment."), *Weapon->GetName());
        }
    }
    // Keep the authored sight picture, moving the entire rig rather than pulling the rifle out of the wrist.
    const FTransform HoldInSource = ViewModelWeapon->GetComponentTransform().GetRelativeTransform(FirstPersonSource->GetComponentTransform());
    const FTransform SightAligned(FPSWeaponRelativeRotation, Weapon->FPSWeaponRelativeLocation, Poses.GripOffset.GetScale3D());
    FirstPersonSource->SetRelativeTransform(HoldInSource.Inverse() * SightAligned);
    FirstPersonWeapon = Weapon;
    SetFirstPersonPose(0.f);
    EvaluateLocalPose(*FirstPersonSource);
    EvaluateLocalPose(*FirstPersonBody);
}

bool ATPSCPPCharacter::IsShowingFirstPersonWeapon() const
{
    return IsLocallyControlled() && ViewModelWeapon->IsVisible();
}

void ATPSCPPCharacter::ConfigureScopeShadow(const AWeapon& Weapon)
{
    UMaterialInterface* Material = Weapon.GetWeaponData().ScopeShadowMaterial;
    const USkeletalMesh* Aperture = ScopeMask->GetSkeletalMeshAsset();
    if (Material && Aperture && !ViewModelWeapon->DoesSocketExist(EyeSocket))
    {
        UE_LOG(LogTPSCPP, Warning, TEXT("%s: scope shadow requires ADS_Eye."), *Weapon.GetName());
        Material = nullptr;
    }

    ScopeMask->SetOnlyOwnerSee(true);
    ScopeMask->SetRenderInMainPass(Material && Aperture);
    ScopeMask->SetMaterial(0, Material);
    if (!Material || !Aperture) return;

    const FBoxSphereBounds Bounds = Aperture->GetBounds();
    const FVector IdealEye = ScopeMask->GetComponentTransform().InverseTransformPosition(
        ViewModelWeapon->GetSocketLocation(EyeSocket));
    // Material primitive data: aperture center/radius in 0..3, calibrated eye in 4..6.
    ScopeMask->SetCustomPrimitiveDataVector4(0, FVector4(Bounds.Origin, FMath::Min(Bounds.BoxExtent.Y, Bounds.BoxExtent.Z)));
    ScopeMask->SetCustomPrimitiveDataVector3(4, IdealEye);
    ScopeMask->SetTranslucentSortPriority(WorldScopeReticle ? WorldScopeReticle->TranslucencySortPriority + 1 : 1);
}

void ATPSCPPCharacter::PrepareWorldScopeReticle(AWeapon* Weapon)
{
    USkeletalMesh* Aperture = ScopeMask ? ScopeMask->GetSkeletalMeshAsset() : nullptr;
    UTexture2D* Texture = Weapon->ScopeReticleTexture;
    if (!Texture || !Aperture) return;

    if (!WorldScopeReticle)
    {
        WorldScopeReticle = NewObject<UScopeReticleComponent>(this, TEXT("WorldScopeReticle"));
        WorldScopeReticle->SetupAttachment(ScopeMask);
        WorldScopeReticle->SetWidgetSpace(EWidgetSpace::World);
        WorldScopeReticle->SetBlendMode(EWidgetBlendMode::Transparent);
        WorldScopeReticle->SetBackgroundColor(FLinearColor::Transparent);
        WorldScopeReticle->SetOnlyOwnerSee(true);
        WorldScopeReticle->SetWindowFocusable(false);
        WorldScopeReticle->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        WorldScopeReticle->SetGenerateOverlapEvents(false);
        WorldScopeReticle->SetCastShadow(false);
        WorldScopeReticle->SetManuallyRedraw(true);
        WorldScopeReticle->SetVisibility(false);
        WorldScopeReticle->RegisterComponent();
        WorldScopeReticle->SetComponentTickEnabled(false);

        WorldScopeReticleImage = NewObject<UImage>(this);
        WorldScopeReticle->SetSlateWidget(WorldScopeReticleImage->TakeWidget());
    }

    const FBoxSphereBounds Bounds = Aperture->GetBounds();
    const double Radius = FMath::Min(Bounds.BoxExtent.Y, Bounds.BoxExtent.Z);
    const double Width = 2.0 * Radius * ScopeReticleDiameterFraction;
    const int32 Resolution = FMath::Max(Texture->GetSizeX(), Texture->GetSizeY());
    WorldScopeReticle->SetMaterial(0, Weapon->GetWeaponData().ScopeReticleWorldMaterial);
    WorldScopeReticleImage->SetBrushFromTexture(Texture);
    WorldScopeReticle->SetDrawSize(FVector2D(Resolution, Resolution));
    WorldScopeReticle->SetAperture(Bounds.Origin, Radius);
    if (FirstPersonWeapon == Weapon) WorldScopeReticle->AddTickPrerequisiteComponent(FirstPersonBody);
    WorldScopeReticle->SetRelativeRotation(FRotator(0.f, 180.f, 0.f));
    WorldScopeReticle->SetRelativeScale3D(FVector(Width / Resolution));
    WorldScopeReticle->RequestRenderUpdate();
    LocalScopeWeapon = Weapon;
}

void ATPSCPPCharacter::UpdateScopeReticleVisibility(bool bShouldShow)
{
    if (bScopeReticleVisible == bShouldShow) return;
    bScopeReticleVisible = bShouldShow;

    if (LocalScopeWeapon && WorldScopeReticle)
    {
        WorldScopeReticle->SetVisibility(bShouldShow);
        WorldScopeReticle->SetComponentTickEnabled(bShouldShow);
        if (bShouldShow)
        {
            WorldScopeReticle->AlignToViewCenter();
            WorldScopeReticle->RequestRenderUpdate();
        }
        return;
    }

    // Retain the HUD path for optics configured without a physical aperture.
    if (ATPSCPPPlayerController* Player = Cast<ATPSCPPPlayerController>(Controller))
    {
        AWeapon* Weapon = Combat ? Combat->GetEquippedWeapon() : nullptr;
        Player->SetScopeReticleHUD(bShouldShow && Weapon ? Weapon->ScopeReticleTexture : nullptr);
    }
}

void ATPSCPPCharacter::OnEquippedWeaponChanged()
{
    ReleaseWeaponCycleView(WorldCycleView);
    ReleaseWeaponCycleView(LocalCycleView);
    AWeapon* PresentedWeapon = LocalScopeWeapon ? LocalScopeWeapon.Get() : FirstPersonWeapon.Get();
    if (!PresentedWeapon || PresentedWeapon == Combat->GetEquippedWeapon()) return;
    if (AimState == EAimState::ADS) DoADSEnd();
    else FinishLocalADSView();
}

void ATPSCPPCharacter::SetFirstPersonPose(float Alpha)
{
    if (auto* Anim = Cast<UFirstPersonSourceAnimInstance>(FirstPersonSource->GetAnimInstance()))
    {
        Anim->SetAimProgress(Alpha);
    }
}

void ATPSCPPCharacter::ReleaseFirstPersonWeapon()
{
    ReleaseWeaponCycleView(LocalCycleView);
    if (!FirstPersonWeapon) return;
    FirstPersonWeapon->WeaponMesh->SetVisibility(true);
    ViewModelWeapon->AttachToComponent(FirstPersonLeanPivot, FAttachmentTransformRules::SnapToTargetIncludingScale);
    FirstPersonBody->SetVisibility(false);
    FirstPersonBody->SetComponentTickEnabled(false);
    FirstPersonSource->SetComponentTickEnabled(false);
    {
        FWriteScopeLock Lock(RiflePoseLock);
        LocalRiflePose = {};
    }
    FirstPersonWeapon = nullptr;
}
