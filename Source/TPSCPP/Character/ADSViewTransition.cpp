#include "Character/TPSCPPCharacter.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"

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
	FADSEyePlacement& Placement = ADSEyePlacement.Emplace();
	Placement.RelativeLocation = FPS_Camera->GetRelativeLocation();
	Placement.OffsetInViewYaw = FRotator(0., Rotation.Yaw, 0.).UnrotateVector(NeutralEye - GetActorLocation());
	FPS_Camera->SetWorldLocation(NewEye);
}

void ATPSCPPCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	if (ADSEyePlacement.IsSet() && FPS_Camera->IsActive())
	{
		const FRotator ViewYaw(0., GetViewRotation().Yaw, 0.);
		const FVector NeutralEye = GetActorLocation() + ViewYaw.RotateVector(ADSEyePlacement->OffsetInViewYaw);
		FPS_Camera->SetWorldLocation(NeutralEye + GetLeanEyeOffset(NeutralEye));
	}
	Super::CalcCamera(DeltaTime, OutResult);
	if (WallCameraRemaining > 0.f && FollowCamera->IsActive())
	{
		WallCameraRemaining = FMath::Max(0.f, WallCameraRemaining - DeltaTime);
		const FVector Start = GetActorLocation() + FRotator(0., OutResult.Rotation.Yaw, 0.).RotateVector(WallCameraStart);
		OutResult.Location = FMath::Lerp(OutResult.Location, Start,
			FMath::SmoothStep(0.f, WallCameraBlendTime, WallCameraRemaining));
	}
	if (IsLocallyControlled()) UpdateLocalRifleAim(DeltaTime, OutResult);
}
