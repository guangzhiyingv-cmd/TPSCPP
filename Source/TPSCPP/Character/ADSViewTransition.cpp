#include "Character/TPSCPPCharacter.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Weapon/Weapon.h"

void ATPSCPPCharacter::BeginADSViewBlend()
{
	APlayerController* Player = Cast<APlayerController>(Controller);
	const AWeapon* Weapon = Combat->GetEquippedWeapon();
	if (!Player || !Player->PlayerCameraManager || !Weapon || !CameraCurveFloat || !ADSWeaponCurveFloat)
	{
		return;
	}

	EndADSViewBlend();
	FVector StartEye;
	FRotator StartView;
	Player->GetPlayerViewPoint(StartEye, StartView);
	FADSViewBlend& Blend = ADSViewBlend.Emplace();
	Blend.EyeRelativeLocation = FPS_Camera->GetRelativeLocation();
	Blend.StartOffset = StartEye - FPS_Camera->GetComponentLocation();
	Blend.LastAimDirection = StartView;
	Blend.StartTime = GetWorld()->GetTimeSeconds();
	Blend.Duration = (CameraTimeline->GetTimelineLength() - CameraTimeline->GetPlaybackPosition()) /
		CameraTimeline->GetPlayRate() + ADSTimeline->GetTimelineLength() / Weapon->ADSTimelinePlayRate;

	const FVector Direction = StartView.Vector();
	const FVector FarPoint = StartEye + Direction * TRACE_LENGTH;
	FHitResult Hit;
	Blend.AimPoint = Combat->TraceAimSurface(StartEye, FarPoint, Hit) ? Hit.ImpactPoint : FarPoint;
	Blend.bHasAimPoint = FVector::DotProduct(Blend.AimPoint - FPS_Camera->GetComponentLocation(), Direction) > GNearClippingPlane;
}

void ATPSCPPCharacter::EndADSViewBlend()
{
	if (ADSViewBlend.IsSet())
	{
		FPS_Camera->SetRelativeLocation(ADSViewBlend->EyeRelativeLocation);
		ADSViewBlend.Reset();
	}
}

void ATPSCPPCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);
	ApplyADSViewBlend(OutResult);
	if (IsLocallyControlled()) UpdateLocalRifleAim(OutResult);
}

void ATPSCPPCharacter::ApplyADSViewBlend(FMinimalViewInfo& OutResult)
{
	if (!ADSViewBlend.IsSet())
	{
		return;
	}
	APlayerController* Player = Cast<APlayerController>(Controller);
	if (!Player || !Player->IsLocalController())
	{
		EndADSViewBlend();
		return;
	}

	FADSViewBlend& Blend = ADSViewBlend.GetValue();
	const FTransform Parent = FPS_Camera->GetAttachParent()->GetSocketTransform(FPS_Camera->GetAttachSocketName());
	const FVector EndEye = Parent.TransformPosition(Blend.EyeRelativeLocation);
	const float Alpha = FMath::Clamp((GetWorld()->GetTimeSeconds() - Blend.StartTime) /
		FMath::Max(Blend.Duration, UE_SMALL_NUMBER), 0.0, 1.0);
	const FVector Eye = EndEye + (1.f - FMath::SmoothStep(0.f, 1.f, Alpha)) * Blend.StartOffset;
	FRotator Rotation = Player->GetControlRotation();
	if (Blend.bHasAimPoint && AimState == EAimState::ADS)
	{
		const FVector ToPoint = Blend.AimPoint - Eye;
		if (FVector::DotProduct(ToPoint, Blend.LastAimDirection.Vector()) > GNearClippingPlane)
		{
			const FRotator Direction = ToPoint.Rotation();
			const FRotator Correction = (Direction - Blend.LastAimDirection).GetNormalized();
			// Apply just this frame's parallax. Look input and recoil already live in ControlRotation.
			Rotation.Pitch += Correction.Pitch;
			Rotation.Yaw += Correction.Yaw;
			Player->PlayerCameraManager->LimitViewPitch(Rotation, Player->PlayerCameraManager->ViewPitchMin,
				Player->PlayerCameraManager->ViewPitchMax);
			Player->SetControlRotation(Rotation);
			Blend.LastAimDirection = Direction;
		}
		else
		{
			Blend.bHasAimPoint = false;
		}
	}
	OutResult.Location = Eye;
	OutResult.Rotation = Rotation;
	if (FPS_Camera->IsActive())
	{
		FPS_Camera->SetWorldLocationAndRotation(Eye, Rotation);
	}
	if (Alpha >= 1.f && !bPendingADS)
	{
		EndADSViewBlend();
	}
}
