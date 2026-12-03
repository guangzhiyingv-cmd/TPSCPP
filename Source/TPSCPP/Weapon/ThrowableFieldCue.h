#pragma once
#include "GameplayCueNotify_Static.h"
#include "ThrowableFieldCue.generated.h"

UCLASS()
class UThrowableFieldCue : public UGameplayCueNotify_Static
{
	GENERATED_BODY()
public:
	bool HandlesEvent(EGameplayCueEvent::Type Type) const override { return Type == EGameplayCueEvent::Executed; }
	void HandleGameplayCue(AActor* Target, EGameplayCueEvent::Type Type, const FGameplayCueParameters& Parameters) override;
};
