#pragma once

#include "GameplayCueNotify_Static.h"
#include "TPSCPPCueNotify_WeaponCycle.generated.h"

UCLASS()
class TPSCPP_API UTPSCPPCueNotify_WeaponCycle : public UGameplayCueNotify_Static
{
	GENERATED_BODY()

public:
	virtual bool OnExecute_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const override;
};
