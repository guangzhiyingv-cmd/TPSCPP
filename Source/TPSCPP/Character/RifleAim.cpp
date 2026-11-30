#include "Character/TPSCPPCharacter.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/ScopeRWLock.h"
#include "Weapon/Weapon.h"

namespace
{
FRifleAimPose BuildPose(const AWeapon& Weapon, USkeletalMeshComponent* Body, USkeletalMeshComponent* Gun,
	const FVector& Target, const FVector& Sight, bool bFirstPerson)
{
	FRifleAimPose Pose;
	FTransform Muzzle;
	if (!Body || !Gun || Gun->GetAttachParent() != Body || !Weapon.GetMuzzleTransform(Gun, RTS_Component, Muzzle))
	{
		return Pose;
	}
	const FTransform GunInWrist = Gun->GetRelativeTransform() *
		Body->GetSocketTransform(Gun->GetAttachSocketName(), RTS_ParentBoneSpace);
	Pose.Mesh = Body;
	Pose.MuzzleInWrist = Muzzle * GunInWrist;
	Pose.SightInWrist = GunInWrist.TransformPosition(Sight);
	Pose.Target = Body->GetComponentTransform().InverseTransformPosition(Target);
	Pose.bUseSightPivot = bFirstPerson;
	return Pose;
}
}

FVector ATPSCPPCharacter::GetVisualRiflePoint(AWeapon* Gun, const FVector& Eye, const FVector& Surface)
{
	const double Now = GetWorld()->GetTimeSeconds();
	const FVector Ray = Surface - Eye;
	const double Depth = Ray.Length();
	if (Depth <= UE_SMALL_NUMBER || RifleDepthBlendDuration <= 0.f)
	{
		RifleDepthBlend.Reset();
		return Surface;
	}
	if (!RifleDepthBlend || RifleDepthBlend->Weapon != Gun ||
		Now - RifleDepthBlend->LastTime > RifleDepthBlendDuration)
	{
		FRifleDepthBlend& Fresh = RifleDepthBlend.Emplace();
		Fresh.Weapon = Gun;
		Fresh.LastSurface = Fresh.LastVisualPoint = Surface;
		Fresh.LastTime = Now;
		return Surface;
	}

	FRifleDepthBlend& Blend = RifleDepthBlend.GetValue();
	// Measure both surfaces from the same eye so moving the camera isn't itself a depth jump.
	const double OldDepth = FVector::Distance(Eye, Blend.LastSurface);
	if (FMath::Max(OldDepth, Depth) > RifleDepthJumpRatio * FMath::Min(OldDepth, Depth))
	{
		const double VisualDepth = FVector::Distance(Eye, Blend.LastVisualPoint);
		Blend.StartInverseDepth = 1. / FMath::Max(VisualDepth, 1.);
		Blend.StartTime = Now;
	}
	FVector VisualPoint = Surface;
	const double T = (Now - Blend.StartTime) / RifleDepthBlendDuration;
	if (Blend.StartInverseDepth > 0. && T < 1.)
	{
		const double Weight = FMath::SmoothStep(0., 1., T);
		const double InverseDepth = FMath::Lerp(Blend.StartInverseDepth, 1. / Depth, Weight);
		VisualPoint = Eye + Ray / (Depth * InverseDepth);
	}
	else
	{
		Blend.StartInverseDepth = 0.;
	}
	Blend.LastTime = Now;
	Blend.LastSurface = Surface;
	Blend.LastVisualPoint = VisualPoint;
	return VisualPoint;
}

void ATPSCPPCharacter::UpdateRifleAim()
{
	AWeapon* Gun = Combat ? Combat->GetEquippedWeapon() : nullptr;
	const bool bAim = Gun && Gun->GetWeaponData().bUseRifleAimRig && !bEliminated && !IsReloading() && !IsSprinting();
	USkeletalMeshComponent* DesiredLateMesh = IsLocallyControlled() && bAim ? GetCustomMesh() : nullptr;
	if (DesiredLateMesh != LateRifleMesh.Get())
	{
		if (USkeletalMeshComponent* Previous = LateRifleMesh.Get())
			Previous->SetTickGroup(PreviousRifleMeshTickGroup);
		LateRifleMesh = DesiredLateMesh;
		if (DesiredLateMesh)
		{
			PreviousRifleMeshTickGroup = DesiredLateMesh->PrimaryComponentTick.TickGroup;
			DesiredLateMesh->SetTickGroup(TG_PostUpdateWork);
		}
	}
	if (DesiredLateMesh) return; // Both local meshes consume the final view in CalcCamera.

	FRifleAimPose Pose;
	if (bAim && RifleVisualTarget.Weapon == Gun)
	{
		const FVector Point = GetVisualRiflePoint(Gun, RifleVisualTarget.Eye, RifleVisualTarget.Point);
		Pose = BuildPose(*Gun, CustomMesh, Gun->WeaponMesh, Point, FVector::ZeroVector, false);
	}
	else
	{
		RifleDepthBlend.Reset();
	}
	FWriteScopeLock Lock(RiflePoseLock);
	WorldRiflePose = Pose;
}

void ATPSCPPCharacter::UpdateLocalRifleAim(const FMinimalViewInfo& View)
{
	AWeapon* Gun = Combat ? Combat->GetEquippedWeapon() : nullptr;
	if (!Gun || !Gun->GetWeaponData().bUseRifleAimRig || IsReloading() || IsSprinting() || bEliminated) return;

	const FVector Direction = View.Rotation.Vector();
	const FVector Point = Combat->GetFiringSurface(View.Location + Direction * GNearClippingPlane, Direction);
	const double Now = GetWorld()->GetTimeSeconds();
	const double Elapsed = Now - LastAimSendTime;
	const bool bNewWeapon = RifleVisualTarget.Weapon != Gun;
	const bool bRayChanged = !RifleVisualTarget.Point.Equals(Point, 0.1) ||
		!RifleVisualTarget.Eye.Equals(View.Location, 0.1);
	if (bNewWeapon || Elapsed >= 0.25 || (Elapsed >= 0.05 && bRayChanged))
	{
		RifleVisualTarget.Weapon = Gun;
		RifleVisualTarget.Point = Point;
		RifleVisualTarget.Eye = View.Location;
		if (!HasAuthority()) ServerUpdateRifleTarget(RifleVisualTarget);
		LastAimSendTime = Now;
	}
	const FVector VisualPoint = GetVisualRiflePoint(Gun, View.Location, Point);
	FRifleAimPose WorldPose = BuildPose(*Gun, CustomMesh, Gun->WeaponMesh, VisualPoint, FVector::ZeroVector, false);
	FRifleAimPose FirstPose;
	if (FirstPersonWeapon == Gun && FPS_Camera->IsActive() && AimState == EAimState::ADS)
	{
		if (!bHasOpticalSight)
		{
			FirstPose = BuildPose(*Gun, FirstPersonBody, ViewModelWeapon, VisualPoint, Gun->GetWeaponData().SightTipLocation, true);
		}
		else if (FirstPersonOpticalEyeInHold)
		{
			const FTransform& Body = FirstPersonBody->GetComponentTransform();
			FirstPose.Mesh = FirstPersonBody;
			FirstPose.OpticalEyeInHold = FirstPersonOpticalEyeInHold;
			FirstPose.Target = Body.InverseTransformPosition(FPS_Camera->GetComponentLocation());
			FirstPose.ViewForward = Body.InverseTransformVectorNoScale(FPS_Camera->GetForwardVector());
		}
	}
	FWriteScopeLock Lock(RiflePoseLock);
	WorldRiflePose = WorldPose;
	LocalRiflePose = FirstPose;
}

void ATPSCPPCharacter::ServerUpdateRifleTarget_Implementation(const FRifleVisualTarget& Sample)
{
	AWeapon* Gun = Sample.Weapon;
	if (Gun && Combat && Gun == Combat->GetEquippedWeapon() && Gun->GetWeaponData().bUseRifleAimRig &&
		!Sample.Eye.ContainsNaN() && !Sample.Point.ContainsNaN() &&
		FVector::DistSquared(Sample.Point, GetActorLocation()) <= FMath::Square(TRACE_LENGTH + 1000.f) &&
		FVector::DistSquared(Sample.Eye, Sample.Point) <= FMath::Square(TRACE_LENGTH + 1000.f))
	{
		RifleVisualTarget = Sample;
	}
}

bool ATPSCPPCharacter::ReadRifleAimPose(const USceneComponent* EvaluatedMesh, FRifleAimPose& OutPose) const
{
	FReadScopeLock Lock(RiflePoseLock);
	if (EvaluatedMesh && EvaluatedMesh == WorldRiflePose.Mesh)
	{
		OutPose = WorldRiflePose;
		return true;
	}
	if (EvaluatedMesh && EvaluatedMesh == LocalRiflePose.Mesh)
	{
		OutPose = LocalRiflePose;
		return true;
	}
	return false;
}
