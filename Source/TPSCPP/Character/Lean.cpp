#include "Character/TPSCPPCharacter.h"
#include "AbilitySystem/TPSCPPGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Weapon/Weapon.h"

bool ATPSCPPCharacter::CanLean() const
{
	return !bEliminated && HasEquippedWeapon() && !IsSprinting() && GetCharacterMovement()->IsMovingOnGround();
}

void ATPSCPPCharacter::HandleLeanKey(int32 Side, bool bPressed)
{
	if (bPressed && !CanLean()) return;
	bool& Held = Side < 0 ? bLeanLeftHeld : bLeanRightHeld;
	if (Held == bPressed) return;
	Held = bPressed;
	const int8 Next = bPressed ? Side : (bLeanLeftHeld ? -1 : bLeanRightHeld ? 1 : 0);
	if (Next == LeanDirection) return;
	SetLeanDirection(Next);
	if (!HasAuthority()) ServerSetLeanDirection(Next);
}

void ATPSCPPCharacter::ServerSetLeanDirection_Implementation(int8 Direction)
{
	SetLeanDirection(CanLean() ? FMath::Clamp<int8>(Direction, -1, 1) : 0);
}

void ATPSCPPCharacter::SetLeanDirection(int8 Direction)
{
	LeanDirection = Direction;
	SetStateTag(TPSCPPGameplayTags::State_LeanLeft, Direction < 0);
	SetStateTag(TPSCPPGameplayTags::State_LeanRight, Direction > 0);
}

float ATPSCPPCharacter::LimitLeanTravel(const FVector& Start, const FVector& Delta, float Radius) const
{
	if (Delta.IsNearlyZero()) return 1.f;
	FHitResult Hit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(LeanClearance), false, this);
	Query.AddIgnoredActor(Combat->GetEquippedWeapon());
	if (!GetWorld()->SweepSingleByChannel(Hit, Start, Start + Delta, FQuat::Identity,
		ECC_Camera, FCollisionShape::MakeSphere(Radius), Query)) return 1.f;
	return Hit.bStartPenetrating ? 0.f : Hit.Time;
}

FVector ATPSCPPCharacter::GetLeanEyeOffset(const FVector& NeutralEye) const
{
	const FVector Delta = GetActorRightVector() * (LeanAlpha * GetLeanReach());
	return Delta * LimitLeanTravel(NeutralEye, Delta, LeanProbeRadius);
}

FVector ATPSCPPCharacter::GetLeanShoulderOffset(const FVector& Base, float ArmLength, const FRotator& ViewRotation) const
{
	// Mirror the current third-person offset as the player crosses to the far shoulder.
	const float Opposite = Base.Y < 0.f ? FMath::Max(LeanAlpha, 0.f) : FMath::Max(-LeanAlpha, 0.f);
	const float Clearance = ArmLength * FMath::Tan(FMath::DegreesToRadians(LeftLeanClearanceAngle));
	const FVector Reach = GetActorRightVector() * (LeanAlpha * GetLeanReach());
	FVector Offset = ViewRotation.UnrotateVector(Reach);
	Offset.Y -= 2.f * Base.Y * Opposite + Clearance * FMath::Max(-LeanAlpha, 0.f);
	return Offset;
}

void ATPSCPPCharacter::ApplyLeanShoulderOffset()
{
	const FVector Base = CameraBoom->SocketOffset - LastLeanSocketOffset;
	LastLeanSocketOffset = GetLeanShoulderOffset(Base, CameraBoom->TargetArmLength, CameraBoom->GetTargetRotation());
	CameraBoom->SocketOffset = Base + LastLeanSocketOffset;
}

void ATPSCPPCharacter::UpdateLean(float DeltaSeconds)
{
	int8 Direction = LeanDirection;
	if (!IsLocallyControlled() && !HasAuthority())
	{
		const auto* ASC = GetAbilitySystemComponent();
		if (ASC && ASC->HasMatchingGameplayTag(TPSCPPGameplayTags::State_LeanLeft)) Direction = -1;
		else if (ASC && ASC->HasMatchingGameplayTag(TPSCPPGameplayTags::State_LeanRight)) Direction = 1;
	}
	else if (Direction && !CanLean())
	{
		bLeanLeftHeld = bLeanRightHeld = false;
		SetLeanDirection(0);
		if (!HasAuthority()) ServerSetLeanDirection(0);
		Direction = 0;
	}
	if (!Direction && LeanAlpha == 0.f && LeanBlendTarget == 0.f) return;
	if (!ensureMsgf(LeanBlendCurve, TEXT("Missing normalized lean curve on %s"), *GetName())) return;

	const FVector Right = GetActorRightVector();
	const FVector Head = GetActorLocation() + FVector::UpVector *
		(GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - LeanProbeRadius);
	const FVector FullReach = Right * GetLeanReach();
	const float Target = Direction * LimitLeanTravel(Head, FullReach * Direction, LeanProbeRadius);

	// If cover moves into the current pose, retract to the safe boundary immediately.
	float SafeStart = LeanAlpha;
	if (LeanAlpha * Direction > 0.f)
		SafeStart = FMath::Clamp(LeanAlpha, -FMath::Abs(Target), FMath::Abs(Target));
	else if (LeanAlpha != 0.f)
		SafeStart *= LimitLeanTravel(Head, FullReach * LeanAlpha, LeanProbeRadius);

	if (Target != LeanBlendTarget || SafeStart != LeanAlpha)
	{
		LeanBlendStart = SafeStart;
		LeanBlendTarget = Target;
		LeanBlendPhase = 0.f;
	}
	const float Duration = LeanBlendTime * FMath::Abs(LeanBlendTarget - LeanBlendStart);
	LeanBlendPhase = Duration > UE_SMALL_NUMBER ? FMath::Min(1.f, LeanBlendPhase + DeltaSeconds / Duration) : 1.f;
	LeanAlpha = LeanBlendTarget;
	if (LeanBlendPhase < 1.f)
	{
		const float Weight = FMath::Clamp(LeanBlendCurve->GetFloatValue(LeanBlendPhase), 0.f, 1.f);
		LeanAlpha = FMath::Lerp(LeanBlendStart, LeanBlendTarget, Weight);
	}
	if (IsLocallyControlled())
	{
		FirstPersonLeanPivot->SetRelativeRotation(FRotator(0.f, 0.f, GetLeanAngle()));
		ApplyLeanShoulderOffset();
	}
}
