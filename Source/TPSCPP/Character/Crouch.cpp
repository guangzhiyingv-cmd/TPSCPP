#include "Character/TPSCPPCharacter.h"
#include "AbilitySystem/TPSCPPGameplayTags.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"

void ATPSCPPCharacter::ToggleGroundCrouch()
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (bEliminated || !Movement->IsMovingOnGround()) return;

	bSprintAfterStanding = false;
	if (Movement->bWantsToCrouch)
	{
		UnCrouch();
		return;
	}

	if (IsSprinting()) DoSprintEnd();
	// Crouch() ignores an already short capsule. A second tap under a ceiling cancels pending stand.
	if (bIsCrouched) Movement->bWantsToCrouch = true;
	else Crouch();
}

void ATPSCPPCharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	SetStateTag(TPSCPPGameplayTags::State_Crouching, !bEliminated);
	if (IsLocallyControlled()) AddCrouchCameraOffset(ScaledHalfHeightAdjust);
}

void ATPSCPPCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	SetStateTag(TPSCPPGameplayTags::State_Crouching, false);
	if (IsLocallyControlled()) AddCrouchCameraOffset(-ScaledHalfHeightAdjust);
}

void ATPSCPPCharacter::AddCrouchCameraOffset(float Delta)
{
	// Only contribute the change so ledge presentation can share the boom's target offset.
	CrouchCameraOffset += Delta;
	CameraBoom->TargetOffset.Z += Delta;
	FPS_Camera->AddWorldOffset(FVector::UpVector * Delta);
	if (ADSEyePlacement)
	{
		ADSEyePlacement->OffsetInViewYaw.Z += Delta;
		ADSEyePlacement->RelativeLocation += FPS_Camera->GetAttachParent()->GetComponentTransform()
			.InverseTransformVector(FVector::UpVector * Delta);
	}
}

void ATPSCPPCharacter::UpdateCrouchPresentation(float DeltaTime)
{
	if (bSprintAfterStanding && !bIsCrouched && !GetCharacterMovement()->bWantsToCrouch)
	{
		bSprintAfterStanding = false;
		if (!HasAuthority()) GetCharacterMovement()->FlushServerMoves();
		DoSprintStart();
	}

	if (!FMath::IsNearlyZero(CrouchCameraOffset))
	{
		const float Remaining = CrouchCameraBlendTime > 0.f ?
			CrouchCameraOffset * FMath::Exp(-5.f * DeltaTime / CrouchCameraBlendTime) : 0.f;
		AddCrouchCameraOffset((FMath::Abs(Remaining) < .01f ? 0.f : Remaining) - CrouchCameraOffset);
	}
}
