#pragma once

#include "Animation/AnimInstance.h"
#include "TurnaroundAnimation.h"
#include "TurnaroundAnimLayer.generated.h"

USTRUCT(BlueprintType)
struct FTurnaroundPose
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Transient)
	TObjectPtr<UAnimSequence> Sequence;

	UPROPERTY(BlueprintReadOnly, Transient)
	float Time = 0.f;

	UPROPERTY(BlueprintReadOnly, Transient)
	float RootYaw = 0.f;

	UPROPERTY(BlueprintReadOnly, Transient)
	float OrientationAngle = 0.f;

	UPROPERTY(BlueprintReadOnly, Transient)
	float StrideScale = 1.f;

	UPROPERTY(BlueprintReadOnly, Transient)
	FVector StrideDirection = FVector::ForwardVector;

	UPROPERTY(BlueprintReadOnly, Transient)
	float WarpAlpha = 0.f;

	double Elapsed = 0.0;
	float EntryYaw = 0.f;
	float ApproachYaw = 0.f;
	float NominalTime = 0.f;
	float EntryOffset = 0.f;
	float BrakeInterval = 0.f;
	float ExitTime = 0.f;
	float CycleEntry = 0.f;
	float MaxRunOutRateAdjustment = 0.f;
	float ExtraRunOutStrideAdjustment = 0.f;
	float ExitStrideScale = 1.f;
	float ExitStrideLeadTime = 0.f;
};

USTRUCT(BlueprintType)
struct FDirectionalRunStart
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly)
	TObjectPtr<UAnimSequence> Sequence;

	UPROPERTY(EditDefaultsOnly, meta=(Units="s", ClampMin="0"))
	float ExitTime = 0.f;

	UPROPERTY(EditDefaultsOnly, meta=(Units="s", ClampMin="0"))
	float CycleEntryTime = 0.f;

	UPROPERTY(EditDefaultsOnly)
	bool bFirstPlantOnRight = false;

	/** First support interval in authored sequence time. */
	UPROPERTY(EditDefaultsOnly, meta=(Units="s", ClampMin="0"))
	float BeginPlantRelease = 0.f;

	UPROPERTY(EditDefaultsOnly, meta=(Units="s", ClampMin="0"))
	float EndPlantRelease = 0.f;
};

USTRUCT(BlueprintType)
struct FDirectionalStartPair
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly)
	FDirectionalRunStart Left;

	UPROPERTY(EditDefaultsOnly)
	FDirectionalRunStart Right;
};

UCLASS()
class TPSCPP_API UTurnaroundAnimLayer : public UAnimInstance
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, Category="Anim Set|Directional Start")
	FDirectionalRunStart LeftRunStart;

	UPROPERTY(EditDefaultsOnly, Category="Anim Set|Directional Start")
	FDirectionalRunStart RightRunStart;

	UPROPERTY(EditDefaultsOnly, Category="Anim Set|Directional Start")
	FDirectionalRunStart LeftRearRunStart;

	UPROPERTY(EditDefaultsOnly, Category="Anim Set|Directional Start")
	FDirectionalRunStart RightRearRunStart;

	UPROPERTY(EditDefaultsOnly, Category="Anim Set|Directional Start|Sprint")
	FDirectionalStartPair SprintSideStarts;

	UPROPERTY(EditDefaultsOnly, Category="Anim Set|Directional Start|Sprint")
	FDirectionalStartPair SprintRearStarts;

	const FDirectionalRunStart& GetDirectionalStart(bool bSprint, bool bRear, bool bLeft) const
	{
		if (bSprint)
		{
			const FDirectionalStartPair& Pair = bRear ? SprintRearStarts : SprintSideStarts;
			return bLeft ? Pair.Left : Pair.Right;
		}
		if (bRear)
		{
			return bLeft ? LeftRearRunStart : RightRearRunStart;
		}
		return bLeft ? LeftRunStart : RightRunStart;
	}

	UPROPERTY(BlueprintReadOnly, Transient, Category="Directional Start")
	TObjectPtr<UAnimSequence> RunStartSequence;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Directional Start")
	float RunStartTime = 0.f;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Directional Start")
	float RunStartYaw = 0.f;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Directional Start")
	float RearStartIdleYaw = 0.f;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Directional Start")
	bool bUseDirectionalStart = false;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Directional Start")
	FVector FirstPlantLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Directional Start")
	FRotator FirstPlantRotation = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Directional Start")
	float FirstPlantWeight = 0.f;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Directional Start")
	float FirstRightPlantWeight = 0.f;

	bool StartTurn(bool bSprint, bool bLeft, bool bLeftFootLow, bool bRestart, double Elapsed, float MeshYaw, float ApproachYaw,
		const FMarkerSyncAnimPosition& Phase, const FTurnaroundFootSample& Foot, const FVector& ContactVelocity,
		float ToeWeight, float PhaseTolerance, float VelocityWeightSeconds);
	bool CanReuseOtherPose() const;
	void CaptureRelinkPose();
	void Advance(float DeltaSeconds, const FTransform& MeshTransform, const FVector& WorldVelocity);
	const FTurnaroundPose& CurrentPose() const { return bUseTurnB ? TurnB : TurnA; }

protected:
	UPROPERTY(EditDefaultsOnly, Category="Anim Set|Turnaround")
	FTurnaroundSide LeftTurn;

	UPROPERTY(EditDefaultsOnly, Category="Anim Set|Turnaround")
	FTurnaroundSide RightTurn;

	UPROPERTY(EditDefaultsOnly, Category="Anim Set|Turnaround|Sprint")
	FTurnaroundSide SprintLeftTurn;

	UPROPERTY(EditDefaultsOnly, Category="Anim Set|Turnaround|Sprint")
	FTurnaroundSide SprintRightTurn;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Anim Set|Turnaround|Sprint")
	TObjectPtr<UAnimSequence> SprintCarryPose;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Anim Set|Turnaround|Sprint", meta=(Units="s", ClampMin="0"))
	float SprintCarryTime = 0.f;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Turnaround")
	float SprintCarryWeight = 0.f;

	UPROPERTY(EditDefaultsOnly, Category="Anim Set|Turnaround|Warping", meta=(ClampMin="0", ClampMax="90", Units="deg"))
	float MaxOrientationAngle = 20.f;

	UPROPERTY(EditDefaultsOnly, Category="Anim Set|Turnaround|Warping", meta=(ClampMin="0", ClampMax="0.9"))
	float MaxStrideAdjustment = 0.15f;

	UPROPERTY(EditDefaultsOnly, Category="Anim Set|Turnaround|Warping", meta=(ClampMin="1", Units="cm/s"))
	float WarpSpeedThreshold = 80.f;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Turnaround")
	FTurnaroundPose TurnA;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Turnaround")
	FTurnaroundPose TurnB;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Turnaround")
	bool bUseTurnB = false;

	UPROPERTY(BlueprintReadOnly, Transient, Category="Turnaround")
	bool bUseRelinkPose = false;
};
