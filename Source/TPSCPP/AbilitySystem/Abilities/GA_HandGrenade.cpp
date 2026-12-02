#include "AbilitySystem/Abilities/GA_HandGrenade.h"
#include "Components/CombatComponent.h"
#include "Weapon/HandGrenade.h"

UGA_HandGrenade::UGA_HandGrenade()
{
	GrenadeClass = AHandGrenade::StaticClass();
}

void UGA_HandGrenade::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	UCombatComponent* Combat = GetCombatComponent();
	const bool Armed = Combat && CommitAbility(Handle, ActorInfo, ActivationInfo) && Combat->ArmHeldGrenade();
	EndAbility(Handle, ActorInfo, ActivationInfo, true, !Armed);
}
