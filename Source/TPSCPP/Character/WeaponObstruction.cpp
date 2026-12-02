#include "Character/TPSCPPCharacter.h"
#include "AbilitySystem/TPSCPPGameplayTags.h"
#include "Animation/AnimSequence.h"
#include "Camera/CameraComponent.h"
#include "Components/TimelineComponent.h"
#include "Weapon/Weapon.h"
#include "TPSCPP.h"

namespace
{
FCollisionResponseParams WallResponses()
{
	FCollisionResponseContainer Responses(ECR_Ignore);
	Responses.SetResponse(ECC_WorldStatic, ECR_Block);
	Responses.SetResponse(ECC_WorldDynamic, ECR_Block);
	Responses.SetResponse(ECC_PhysicsBody, ECR_Block);
	return FCollisionResponseParams(Responses);
}
}

float ATPSCPPCharacter::ProbeWallTuck(const AWeapon& Gun) const
{
	FTransform Muzzle;
	if (!Gun.GetMuzzleTransform(Gun.GetWeaponMesh(), RTS_Component, Muzzle)) return 0.f;
	const float Clearance = FMath::Max(1.f, WallTuckClearance);
	const float Length = WallTuckArmReach + (Muzzle.GetLocation() * Gun.GetWeaponMesh()->GetComponentScale()).Size() + Clearance;
	const FVector Start = GetMesh()->GetSocketLocation(TEXT("upperarm_r"));
	const FVector End = Start + GetBaseAimRotation().Vector() * Length;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(WallTuck), false, this);
	Query.AddIgnoredActor(&Gun);
	FHitResult Hit;
	if (!GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_Camera,
		FCollisionShape::MakeSphere(WallTuckProbeRadius), Query, WallResponses())) return 0.f;
	return FMath::Clamp((Length - Hit.Distance) / Clearance, 0.f, 1.f);
}

void ATPSCPPCharacter::UpdateWallTuck(float DeltaSeconds)
{
	const AWeapon* Gun = Combat ? Combat->GetEquippedWeapon() : nullptr;
	const bool bWasObstructed = IsWeaponObstructed();
	float Target = ReplicatedWallTuck / 255.f;
	if (!Gun || bEliminated)
	{
		Target = WallTuckAlpha = 0.f;
	}
	else if (HasAuthority() || IsLocallyControlled())
	{
		Target = ProbeWallTuck(*Gun);
	}
	if (HasAuthority()) ReplicatedWallTuck = FMath::RoundToInt(Target * 255.f);
	const float Duration = WallTuckSequence ? WallTuckSequence->GetPlayLength() : 0.f;
	WallTuckAlpha = Duration > 0.f ? FMath::FInterpConstantTo(WallTuckAlpha, Target, DeltaSeconds, 1.f / Duration) : Target;
	if (bWasObstructed != IsWeaponObstructed() && (HasAuthority() || IsLocallyControlled()))
	{
		SetStateTag(TPSCPPGameplayTags::State_WeaponObstructed, IsWeaponObstructed());
		if (IsLocallyControlled() && IsWeaponObstructed()) UpdateScopeReticleVisibility(false);
	}
	if (IsLocallyControlled() && Gun && AimState == EAimState::ADS && !bEliminated) UpdateWallADSView();
}

void ATPSCPPCharacter::UpdateWallADSView()
{
	if (IsWeaponObstructed())
	{
		if (!FPS_Camera->IsActive()) return;
		if (ADSTimeline->GetPlaybackPosition() > KINDA_SMALL_NUMBER)
		{
			if (!ADSTimeline->IsReversing()) ADSTimeline->Reverse();
			return;
		}
		WallCameraStart = FRotator(0., GetViewRotation().Yaw, 0.).UnrotateVector(
			FPS_Camera->GetComponentLocation() - GetActorLocation());
		WallCameraRemaining = WallCameraBlendTime;
		FinishLocalADSView();
		CameraTimeline->Stop();
		CameraTimeline->SetPlaybackPosition(CameraTimeline->GetTimelineLength(), false, true);
		bPendingADS = true;
	}
	else if (FPS_Camera->IsActive() && ADSTimeline->IsReversing())
	{
		ADSTimeline->Play();
	}
	else if (bPendingADS && !CameraTimeline->IsPlaying() && !FPS_Camera->IsActive())
	{
		WallCameraRemaining = 0.f;
		PrepareFirstPersonWeapon(Combat->GetEquippedWeapon());
		CameraTimelineFinished();
	}
}

bool ATPSCPPCharacter::ResolveWallShot(const AWeapon& Gun, FTransform& Muzzle) const
{
	if ((!IsWeaponObstructed() && ProbeWallTuck(Gun) == 0.f) ||
		!Gun.GetMuzzleTransform(Gun.GetWeaponMesh(), RTS_World, Muzzle)) return false;
	const FVector Start = GetMesh()->GetSocketLocation(TEXT("upperarm_r"));
	FCollisionQueryParams Query(SCENE_QUERY_STAT(WallShot), false, this);
	Query.AddIgnoredActor(&Gun);
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Start, Muzzle.GetLocation(), ECC_Camera, Query, WallResponses()))
	{
		Muzzle.SetLocation(Hit.ImpactPoint + Hit.ImpactNormal * 2.f);
	}
	UE_LOG(LogTPSCPP, VeryVerbose, TEXT("Wall shot %s origin=%s forward=%s"), *Gun.GetName(),
		*Muzzle.GetLocation().ToCompactString(), *Muzzle.GetRotation().GetAxisX().ToCompactString());
	return true;
}
