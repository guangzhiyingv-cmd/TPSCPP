#include "Character/TPSCPPCharacter.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"

void ATPSCPPCharacter::GetFlashExposureView(FVector& Location, FRotator& Rotation) const
{
	const auto* Player = Cast<APlayerController>(GetController());
	if (IsLocallyControlled() && Player && Player->GetViewTarget() == this && Player->PlayerCameraManager &&
		Player->PlayerCameraManager->GetCameraCacheTime() > 0.f)
	{
		Player->GetPlayerViewPoint(Location, Rotation);
		return;
	}

	// Rebuild a remote viewpoint from authoritative aim, stance and camera collision.
	Rotation = GetViewRotation();
	if (bADSFirstPersonView)
	{
		Location = GetADSViewLocation();
		return;
	}

	Rotation = CameraBoom->GetTargetRotation();
	const float ArmLength = CameraBoom->TargetArmLength;
	const FVector Base = CameraBoom->SocketOffset - LastLeanSocketOffset;
	const FVector Origin = CameraBoom->GetComponentLocation() + CameraBoom->TargetOffset;
	const FVector Socket = Base + GetLeanShoulderOffset(Base, ArmLength, Rotation);
	Location = Origin + Rotation.RotateVector(Socket - FVector(ArmLength, 0, 0));
	if (CameraBoom->bDoCollisionTest && ArmLength > 0.f)
	{
		FHitResult Hit;
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(FlashViewBoom), false, this);
		if (GetWorld()->SweepSingleByChannel(Hit, Origin, Location, FQuat::Identity, CameraBoom->ProbeChannel,
			FCollisionShape::MakeSphere(CameraBoom->ProbeSize), Query))
			Location = Hit.Location;
	}
	const FTransform BoomSocket(Rotation, Location, CameraBoom->GetSocketTransform(USpringArmComponent::SocketName).GetScale3D());
	const FTransform FollowView = FollowCamera->GetRelativeTransform() * BoomSocket;
	Rotation = FollowView.Rotator();
	Location = BlendWallShoulderView(FollowView.GetLocation(), Rotation);
}

void ATPSCPPCharacter::AlignAimAtADSCameraCut()
{
	APlayerController* Player = Cast<APlayerController>(Controller);
	if (!Player || !Player->PlayerCameraManager || !Combat) return;

	// The cached POV is the shoulder frame the player actually saw before the cut.
	FVector Eye;
	FRotator View;
	Player->GetPlayerViewPoint(Eye, View);
	const FVector Ray = View.Vector();
	FHitResult Hit;
	FRotator Rotation = Player->GetControlRotation();
	const FVector NeutralEye = FPS_Camera->GetComponentLocation();
	const FVector NewEye = NeutralEye + GetLeanEyeOffset(NeutralEye);
	if (Combat->TraceAimSurface(Eye + Ray * GNearClippingPlane, Eye + Ray * TRACE_LENGTH, Hit))
	{
		const FVector ToHit = Hit.ImpactPoint - NewEye;
		if (FVector::DotProduct(ToHit, Ray) > GNearClippingPlane)
		{
			// Add only parallax, retaining any new look input or recoil since the cached frame.
			const FRotator Correction = (ToHit.Rotation() - View).GetNormalized();
			Rotation.Pitch += Correction.Pitch;
			Rotation.Yaw += Correction.Yaw;
			Player->PlayerCameraManager->LimitViewPitch(Rotation, Player->PlayerCameraManager->ViewPitchMin,
				Player->PlayerCameraManager->ViewPitchMax);
			Player->SetControlRotation(Rotation);
		}
	}
	SaveADSEyePlacement();
	FPS_Camera->SetWorldLocation(NewEye);
}

void ATPSCPPCharacter::SaveADSEyePlacement()
{
	FADSEyePlacement& Placement = ADSEyePlacement.Emplace();
	Placement.RelativeLocation = FPS_Camera->GetRelativeLocation();
	const FRotator ViewYaw(0., GetViewRotation().Yaw, 0.);
	Placement.OffsetInViewYaw = ViewYaw.UnrotateVector(FPS_Camera->GetComponentLocation() - GetActorLocation());
}

FVector ATPSCPPCharacter::GetADSViewLocation() const
{
	const FRotator ViewYaw(0., GetViewRotation().Yaw, 0.);
	const FVector NeutralEye = ADSEyePlacement.IsSet()
		? GetActorLocation() + ViewYaw.RotateVector(ADSEyePlacement->OffsetInViewYaw)
		: FPS_Camera->GetComponentLocation();
	return NeutralEye + GetLeanEyeOffset(NeutralEye);
}

FVector ATPSCPPCharacter::BlendWallShoulderView(const FVector& Location, const FRotator& Rotation) const
{
	if (WallCameraBlendStartedAt < 0.)
		return Location;
	const double Elapsed = GetWorld()->GetTimeSeconds() - WallCameraBlendStartedAt;
	if (Elapsed >= WallCameraBlendTime)
		return Location;
	const FVector Start = GetActorLocation() + FRotator(0., Rotation.Yaw, 0.).RotateVector(WallCameraStart);
	return FMath::Lerp(Start, Location, FMath::SmoothStep(0., double(WallCameraBlendTime), Elapsed));
}

void ATPSCPPCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	if (ADSEyePlacement.IsSet() && FPS_Camera->IsActive())
		FPS_Camera->SetWorldLocation(GetADSViewLocation());

	Super::CalcCamera(DeltaTime, OutResult);
	if (FollowCamera->IsActive())
		OutResult.Location = BlendWallShoulderView(OutResult.Location, OutResult.Rotation);
	if (IsLocallyControlled()) UpdateLocalRifleAim(DeltaTime, OutResult);
}
