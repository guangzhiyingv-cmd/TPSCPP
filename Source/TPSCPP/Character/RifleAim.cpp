#include "Character/TPSCPPCharacter.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/ScopeRWLock.h"
#include "Weapon/Weapon.h"

namespace
{
FRifleAimPose BuildWorldPose(const AWeapon& Weapon, USkeletalMeshComponent* Body, USkeletalMeshComponent* Gun,
	const FVector& Target, const FTransform& Attachment, float ShoulderWeight)
{
	FRifleAimPose Pose;
	FTransform Muzzle;
	if (!Body || !Gun || Gun->GetAttachParent() != Body || !Weapon.GetMuzzleTransform(Gun, RTS_Component, Muzzle))
	{
		return Pose;
	}
	const FTransform GunInWrist = Attachment *
		Body->GetSocketTransform(Gun->GetAttachSocketName(), RTS_ParentBoneSpace);
	const FWorldWeaponFit& Fit = Weapon.GetWeaponData().WorldFit;
	if (Fit.Contact != EWorldHoldContact::Animation)
	{
		Pose.ContactInWrist = GunInWrist.TransformPosition(Fit.ContactPoint);
		Pose.ShoulderWeight = Fit.Contact == EWorldHoldContact::ClearanceOnly ? 0.f : ShoulderWeight;
		Pose.bShoulderTube = Fit.Contact == EWorldHoldContact::ShoulderTube;
	}
	Pose.Mesh = Body;
	Pose.MuzzleInWrist = Muzzle * GunInWrist;
	Pose.Target = Body->GetComponentTransform().InverseTransformPosition(Target);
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

void ATPSCPPCharacter::UpdateRifleAim(float DeltaTime)
{
	AWeapon* Gun = Combat ? Combat->GetEquippedWeapon() : nullptr;
	const bool bSprint = Gun && IsSprinting();
	const bool bShoulder = Gun && AimState != EAimState::Hipfire && !bSprint && !IsReloading();
	WorldShoulderWeight = FMath::FInterpConstantTo(WorldShoulderWeight, bShoulder ? 1.f : 0.f,
		DeltaTime, 1.f / FMath::Max(.01f, ArmRecoveryDuration));
	const bool bShellReload = Gun && Gun->GetWeaponData().bReloadOneAtATime && IsReloading();
	const float Step = DeltaTime / FMath::Max(.01f, ArmRecoveryDuration);
	if (bSprint) SprintAimReturn = 0.f;
	else if (!Gun) SprintAimReturn = 1.f;
	else if (SprintAimReturn < 1.f)
	{
		// The final pelvis can still be turning relative to the capsule, especially on observers.
		const FVector HipLine = GetMesh()->GetSocketLocation(TEXT("thigh_r")) - GetMesh()->GetSocketLocation(TEXT("thigh_l"));
		const FVector BodyForward = FVector::CrossProduct(HipLine, FVector::UpVector);
		const FVector Ray = IsLocallyControlled() ? GetBaseAimRotation().Vector() :
			(RifleVisualTarget.Point - RifleVisualTarget.Eye);
		const float YawError = FMath::Abs(FRotator::NormalizeAxis(BodyForward.Rotation().Yaw - Ray.Rotation().Yaw));
		const float Allowed = 1.f - FMath::SmoothStep(0.f, SprintRecoveryCone, YawError);
		// Once inside the front cone, close the last few degrees even with a moving target.
		const float Goal = YawError < 10.f ? 1.f : Allowed;
		SprintAimReturn = FMath::Clamp(Goal, SprintAimReturn - Step, SprintAimReturn + Step);
	}
	{
		FWriteScopeLock Lock(RiflePoseLock);
		ShellGripReturn = bShellReload ? 0.f : FMath::Min(1.f, ShellGripReturn + Step);
	}
	const bool bAim = Gun && Gun->GetWeaponData().bUseRifleAimRig && !bEliminated && !IsReloading() && !bSprint;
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
		Pose = BuildWorldPose(*Gun, CustomMesh, Gun->WeaponMesh, Point, GetWeaponRestAttachment(Gun->WeaponMesh), WorldShoulderWeight);
	}
	else
	{
		RifleDepthBlend.Reset();
	}
	FWriteScopeLock Lock(RiflePoseLock);
	Pose.AimWeight = (1.f - WallTuckAlpha) * FMath::Min(SprintAimReturn, ShellGripReturn);
	WorldRiflePose = Pose;
}

void ATPSCPPCharacter::UpdateLocalRifleAim(float DeltaTime, const FMinimalViewInfo& View)
{
	const FVector2D LookInput = PendingADSLookInput;
	PendingADSLookInput = FVector2D::ZeroVector;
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
	FRifleAimPose WorldPose = BuildWorldPose(*Gun, CustomMesh, Gun->WeaponMesh, VisualPoint, GetWeaponRestAttachment(Gun->WeaponMesh), WorldShoulderWeight);
	FRifleAimPose FirstPose;
	if (FirstPersonWeapon == Gun && FPS_Camera->IsActive() && AimState == EAimState::ADS && !IsWeaponObstructed())
	{
		const FTransform GunInWrist = GetWeaponRestAttachment(ViewModelWeapon) *
			FirstPersonBody->GetSocketTransform(FirstPersonGripSocket, RTS_ParentBoneSpace);
		FirstPose.Mesh = FirstPersonBody;
		FirstPose.bFirstPerson = true;
		if (!bHasOpticalSight)
		{
			FirstPose.LookPivotInWrist = GunInWrist.TransformPosition(Gun->GetWeaponData().SightTipLocation);
		}
		else if (FirstPersonOpticalEyeInHold)
		{
			const FTransform& Body = FirstPersonBody->GetComponentTransform();
			FirstPose.OpticalEyeInHold = FirstPersonOpticalEyeInHold;
			FirstPose.Target = Body.InverseTransformPosition(FPS_Camera->GetComponentLocation());
			FirstPose.ViewForward = Body.InverseTransformVectorNoScale(FPS_Camera->GetForwardVector());
			FTransform Muzzle;
			if (Gun->GetMuzzleTransform(ViewModelWeapon, RTS_Component, Muzzle))
			{
				FirstPose.LookPivotInWrist = GunInWrist.TransformPosition(Muzzle.GetLocation());
			}
		}
	}
	if (FirstPose.Mesh && DeltaTime > UE_SMALL_NUMBER)
	{
		const FVector2D Rate = LookInput / (DeltaTime * FMath::Max(1.f, ADSLookSwayFullSpeed));
		// The pivot is forward of the visible rear of the gun. Turning toward the input
		// swings the rear the opposite way in the viewport.
		const FVector2D Goal(FMath::Clamp(Rate.X, -1.0, 1.0) * ADSLookSwayMaxAngle.X,
			FMath::Clamp(Rate.Y, -1.0, 1.0) * ADSLookSwayMaxAngle.Y);

		// Integrate the critically damped spring for the whole frame, including a slow frame.
		const double Frequency = 2.0 / FMath::Max(0.005f, ADSLookSwaySmoothingTime);
		const FVector2D Error = ADSLookSway - Goal;
		const FVector2D Drift = (ADSLookSwayVelocity + Error * Frequency) * DeltaTime;
		const double Decay = FMath::Exp(-Frequency * DeltaTime);
		ADSLookSway = Goal + (Error + Drift) * Decay;
		ADSLookSwayVelocity = (ADSLookSwayVelocity - Drift * Frequency) * Decay;

		const FQuat ViewInMesh = FirstPose.Mesh->GetComponentTransform().InverseTransformRotation(View.Rotation.Quaternion());
		const FQuat SwayInView = FRotator(ADSLookSway.Y, ADSLookSway.X, 0.0).Quaternion();
		FirstPose.LookSway = ViewInMesh * SwayInView * ViewInMesh.Inverse();
	}
	FWriteScopeLock Lock(RiflePoseLock);
	WorldPose.AimWeight = (1.f - WallTuckAlpha) * FMath::Min(SprintAimReturn, ShellGripReturn);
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

bool ATPSCPPCharacter::ReadRifleAimPose(const USceneComponent* EvaluatedMesh, FRifleAimPose& OutPose, float& OutGripWeight) const
{
	FReadScopeLock Lock(RiflePoseLock);
	OutGripWeight = EvaluatedMesh == CustomMesh ? FMath::SmoothStep(0.f, 1.f, ShellGripReturn) : 1.f;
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
