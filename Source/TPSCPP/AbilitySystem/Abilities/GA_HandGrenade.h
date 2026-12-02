#pragma once
#include "AbilitySystem/Abilities/TPSCPPGameplayAbility.h"
#include "GA_HandGrenade.generated.h"

class AHandGrenade;

UCLASS()
class TPSCPP_API UGA_HandGrenade : public UTPSCPPGameplayAbility
{
	GENERATED_BODY()
public:
	UGA_HandGrenade();
	UPROPERTY(EditDefaultsOnly, Category="Throwable")
	TSubclassOf<AHandGrenade> GrenadeClass;
protected:
	void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
};
