#include "Animation/TPSCPPAnimInstance.h"

#include "Animation/AnimNode_StateMachine.h"
#include "Animation/AnimSequence.h"
#include "Animation/TurnaroundAnimLayer.h"
#include "Character/TPSCPPCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

void UTPSCPPAnimInstance::UpdateDirectionalStart(const ATPSCPPCharacter* Character, float DeltaSeconds)
{
	UTurnaroundAnimLayer* Layer = Cast<UTurnaroundAnimLayer>(GetLinkedAnimLayerInstanceByGroup(TEXT("ItemAnimLayers")));
	AdvanceDirectionalStart(Character, DeltaSeconds, Layer);
	if (Layer && (Layer->FirstPlantWeight > 0.f || Layer->FirstRightPlantWeight > 0.f))
	{
		// Keep the same lifted anchor while an interrupted plant blends out.
		const FTransform Target = RestSupportFoot.GetRelativeTransform(GetSkelMeshComponent()->GetComponentTransform());
		Layer->FirstPlantLocation = Target.GetLocation() + FVector::UpVector * RunStartPlantLift;
		Layer->FirstPlantRotation = Target.Rotator();
	}
}

void UTPSCPPAnimInstance::AdvanceDirectionalStart(const ATPSCPPCharacter* Character, float DeltaSeconds, UTurnaroundAnimLayer* Layer)
{
	const UCharacterMovementComponent* Move = Character ? Character->GetCharacterMovement() : nullptr;
	const FAnimNode_StateMachine* Machine = GetStateMachineInstanceFromName(TEXT("LocomotionSM"));
	const bool bEligible = Layer && Move && Machine && Move->IsMovingOnGround() && Move->bOrientRotationToMovement
		&& !Character->bIsCrouched && !Character->HasEquippedWeapon();
	const FName State = Machine ? Machine->GetCurrentStateName() : NAME_None;
	const int32 Index = Machine ? Machine->GetStateIndex(TEXT("Start")) : INDEX_NONE;
	const bool bStartRelevant = Index != INDEX_NONE && FAnimWeight::IsRelevant(Machine->GetStateWeight(Index));
	const FVector Intent = Move ? Move->GetCurrentAcceleration().GetSafeNormal2D() : FVector::ZeroVector;
	const int32 IdleIndex = Machine ? Machine->GetStateIndex(TEXT("Idle")) : INDEX_NONE;
	const bool bIdleRelevant = IdleIndex != INDEX_NONE && FAnimWeight::IsRelevant(Machine->GetStateWeight(IdleIndex));
	if (Layer)
	{
		Layer->RearStartIdleYaw = bIdleRelevant ? FMath::FInterpTo(Layer->RearStartIdleYaw, 0.f, DeltaSeconds, 24.f) : 0.f;
		Layer->FirstPlantWeight = FMath::Max(0.f, Layer->FirstPlantWeight - DeltaSeconds / 0.10f);
		Layer->FirstRightPlantWeight = FMath::Max(0.f, Layer->FirstRightPlantWeight - DeltaSeconds / 0.10f);
	}
	const bool bHoldingStart = bEligible && FVector::DotProduct(Intent, RunStartDirection) > 0.5f;
	const bool bLeftStart = State != TEXT("Start") && State != TEXT("Idle") && !bStartRelevant;
	if (bDirectionalStartPlaying && (!bHoldingStart || !Layer->RunStartSequence || StalledStartTime > 0.15f || bLeftStart))
	{
		bDirectionalStartPlaying = false;
		bDirectionalStartReady = false;
		bRearStartReady = false;
		RunCycleElapsed = -1.f;
	}
	if (Layer && !bDirectionalStartPlaying && !bStartRelevant)
	{
		Layer->bUseDirectionalStart = false;
		bRearRunStart = false;
		bSprintRunStart = false;
	}
	if (!bEligible)
	{
		bHasRestPose = false;
		return;
	}

	const FVector Position = Character->GetActorLocation();
	const float MeshYaw = GetSkelMeshComponent()->GetComponentRotation().Yaw;
	if (State == TEXT("Idle") && Move->Velocity.SizeSquared2D() < 1.f && Intent.IsNearlyZero())
	{
		const float VisibleYaw = GetSkelMeshComponent()->GetSocketRotation(TEXT("root")).Yaw;
		RestActorYaw = Character->GetActorRotation().Yaw + FMath::FindDeltaAngleDegrees(MeshYaw, VisibleYaw);
		RestMeshYaw = VisibleYaw;
		RestPosition = Position;
		RestSupportFoot = GetSkelMeshComponent()->GetSocketTransform(TEXT("foot_l"));
		RestRightFoot = GetSkelMeshComponent()->GetSocketTransform(TEXT("foot_r"));
		bHasRestPose = true;
	}
	if (bHasRestPose && !Intent.IsNearlyZero())
	{
		bHasRestPose = false;
		const float Angle = FMath::FindDeltaAngleDegrees(RestActorYaw, Intent.Rotation().Yaw);
		const float AbsAngle = FMath::Abs(Angle);
		const float AngleFromRear = 180.f - AbsAngle;
		const bool bRear = AngleFromRear <= StartAngleTolerance;
		// A straight backward input has two equal arcs. Use one side inside the tie band.
		const bool bLeft = Angle < 0.f && (!bRear || AngleFromRear > RearStartTieAngle);
		const bool bSprint = Character->IsSprinting();
		const FDirectionalRunStart& Clip = Layer->GetDirectionalStart(bSprint, bRear, bLeft);
		if ((bRear || FMath::IsNearlyEqual(AbsAngle, 90.f, StartAngleTolerance)) && Clip.Sequence && (State == TEXT("Idle") || State == TEXT("Start")))
		{
			RunStartDirection = Intent;
			bPlantOnRight = Clip.bFirstPlantOnRight;
			if (bPlantOnRight)
			{
				RestSupportFoot = RestRightFoot;
			}
			Layer->FirstRightPlantWeight = 0.f;
			Layer->FirstPlantWeight = 0.f;
			RunStartPlantLift = 0.f;
			bRearRunStart = bRear;
			bSprintRunStart = bSprint;
			bRearStartReady = false;
			// Lyra retains the first capsule yaw delta in its root offset while Start is active.
			RearStartEntryYawBias = (bRear || bSprint) ? FMath::FindDeltaAngleDegrees(RestActorYaw, Character->GetActorRotation().Yaw) : 0.f;
			const float ClipTurn = bRear ? 180.f : (bLeft ? -90.f : 90.f);
			RunStartYawAdjustment = (bRear || bSprint) ? FMath::FindDeltaAngleDegrees(RestActorYaw + ClipTurn, Intent.Rotation().Yaw) : 0.f;
			RunStartExitTime = Clip.ExitTime;
			PlantReleaseStart = Clip.BeginPlantRelease;
			PlantReleaseEnd = Clip.EndPlantRelease;
			StalledStartTime = 0.f;
			LastStartPosition = RestPosition;
			RunCycleEntryTime = Clip.CycleEntryTime;
			RunCycleElapsed = -1.f;
			Layer->RunStartSequence = Clip.Sequence;
			Layer->RunStartTime = 0.f;
			Layer->bUseDirectionalStart = true;
			bDirectionalStartPlaying = true;
			bDirectionalStartReady = false;
		}
	}
	if (!bDirectionalStartPlaying)
	{
		return;
	}

	// Invert the clip's cumulative horizontal travel. The capsule owns all gameplay displacement.
	const float Distance = FMath::Max(0.f, FVector::DotProduct(Position - RestPosition, RunStartDirection));
	float Low = Layer->RunStartTime;
	float High = Layer->RunStartSequence->GetPlayLength();
	for (int32 Iteration = 0; Iteration < 13; ++Iteration)
	{
		const float Mid = (Low + High) * 0.5f;
		if (Layer->RunStartSequence->EvaluateCurveData(TEXT("StartTravel"), FAnimExtractContext(double(Mid), false)) < Distance)
		{
			Low = Mid;
		}
		else
		{
			High = Mid;
		}
	}
	StalledStartTime = FVector::DistSquared2D(Position, LastStartPosition) < FMath::Square(10.f * DeltaSeconds)
		? StalledStartTime + DeltaSeconds : 0.f;
	LastStartPosition = Position;
	if (PlantReleaseEnd > PlantReleaseStart && Low < PlantReleaseEnd)
	{
		float& PlantWeight = bPlantOnRight ? Layer->FirstRightPlantWeight : Layer->FirstPlantWeight;
		PlantWeight = 1.f - FMath::SmoothStep(PlantReleaseStart, PlantReleaseEnd, Low);
		if (bRearRunStart || bSprintRunStart)
		{
			// Lift the planted IK target with the authored swing before releasing its horizontal anchor.
			RunStartPlantLift = Layer->RunStartSequence->EvaluateCurveData(TEXT("FirstSupportLift"),
				FAnimExtractContext(double(Low), false));
		}
	}
	Layer->RunStartTime = Low;
	Layer->RunStartYaw = FMath::UnwindDegrees(FMath::FindDeltaAngleDegrees(MeshYaw, RestMeshYaw)
		+ RearStartEntryYawBias + RunStartYawAdjustment * FMath::SmoothStep(0.f, RunStartExitTime, Low));
	if ((bRearRunStart || bSprintRunStart) && bIdleRelevant)
	{
		// Keep the outgoing idle pose in the same world frame as the authored turn.
		Layer->RearStartIdleYaw = Layer->RunStartYaw;
	}
	if (bDirectionalStartReady || bRearStartReady)
	{
		RunCycleElapsed += DeltaSeconds;
	}
	else if (Low >= RunStartExitTime || Character->IsSprinting() != bSprintRunStart)
	{
		bDirectionalStartReady = !bRearRunStart;
		bRearStartReady = bRearRunStart;
		RunCycleElapsed = 0.f;
	}
}
