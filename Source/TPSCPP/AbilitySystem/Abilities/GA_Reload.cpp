// Fill out your copyright notice in the Description page of Project Settings.

#include "AbilitySystem/Abilities/GA_Reload.h"
#include "AbilitySystem/TPSCPPGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Engine/World.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "Character/TPSCPPCharacter.h"
#include "Components/CombatComponent.h"
#include "Weapon/Weapon.h"

UGA_Reload::UGA_Reload()
{
	FGameplayTagContainer ReloadTags;
	ReloadTags.AddTag(TPSCPPGameplayTags::Ability_Weapon_Reload);
	SetAssetTags(ReloadTags);

	// Owned while the ability runs, so every machine sees the reload state (replicated to all).
	ActivationOwnedTags.AddTag(TPSCPPGameplayTags::State_Reloading);

	// Reloading is exclusive with itself: a second request while one is running is refused.
	ActivationBlockedTags.AddTag(TPSCPPGameplayTags::State_Reloading);
}

void UGA_Reload::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	ATPSCPPCharacter* Character = GetTPSCPPCharacter();
	AWeapon* Weapon = GetEquippedWeapon();

	// The magazine checks live here rather than in CanActivateAbility so that a refusal always runs
	// this code path and can tell the owning client to drop its predicted reload.
	const bool bCanReload = Character && Weapon && !Weapon->IsCycling()
		&& Weapon->Ammo < Weapon->MagCapacity
		&& (Weapon->bInfiniteAmmo || GetCombatComponent()->GetReserveAmmo(Weapon->GetWeaponData().AmmoType) > 0);

	float FirstDelay = Weapon ? Weapon->ReloadTime : 0.f;
	RepeatDelay = ExitDelay = 0.f;
	const bool bValidTiming = bCanReload && (!Weapon->GetWeaponData().bReloadOneAtATime ||
		Weapon->GetShellReloadTiming(FirstDelay, RepeatDelay, ExitDelay));
	if (!bValidTiming || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		if (Character && ActorInfo && ActorInfo->IsNetAuthority())
		{
			Character->Client_StopReloadPresentation();
		}

		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// Cosmetic montage on all machines; PlayRate keeps it in sync with ReloadTime. The owning client
	// plays its own predicted start, which is why the multicast skips it.
	ReloadWeapon = Weapon;
	Character->MulticastPlayReloadMontage(true, Weapon->ReloadTime);

	NextStepTime = GetWorld()->GetTimeSeconds();
	WaitForStep(FirstDelay);
}

void UGA_Reload::WaitForStep(float Duration, bool bExit)
{
	// Anchor every seat to montage start so frame rounding never accumulates over a tube.
	NextStepTime += Duration;
	const float Remaining = static_cast<float>(NextStepTime - GetWorld()->GetTimeSeconds());
	UAbilityTask_WaitDelay* Task = UAbilityTask_WaitDelay::WaitDelay(this, FMath::Max(Remaining, .001f));
	if (Task)
	{
		if (bExit) Task->OnFinish.AddDynamic(this, &UGA_Reload::OnExitFinished);
		else Task->OnFinish.AddDynamic(this, &UGA_Reload::OnReloadDelayFinished);
		Task->ReadyForActivation();
	}
	else
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
	}
}

void UGA_Reload::OnReloadDelayFinished()
{
	AWeapon* Weapon = ReloadWeapon.Get();
	UCombatComponent* Combat = GetCombatComponent();
	if (!Weapon || !Combat || Weapon != Combat->GetEquippedWeapon() || Weapon->GetOwner() != GetTPSCPPCharacter())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
		return;
	}
	const bool bMoreAmmo = Combat->TransferReloadAmmo(*Weapon);
	if (!Weapon->GetWeaponData().bReloadOneAtATime)
	{
		OnExitFinished();
		return;
	}
	if (bMoreAmmo)
	{
		WaitForStep(RepeatDelay);
		return;
	}
	GetTPSCPPCharacter()->MulticastFinishShellReload(Weapon);
	WaitForStep(ExitDelay, true);
}

void UGA_Reload::OnExitFinished()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UGA_Reload::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (ATPSCPPCharacter* Character = GetTPSCPPCharacter())
	{
		Character->MulticastPlayReloadMontage(false, 0.f);
	}

	ReloadWeapon.Reset();
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
