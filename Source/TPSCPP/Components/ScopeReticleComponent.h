#pragma once

#include "Components/WidgetComponent.h"
#include "ScopeReticleComponent.generated.h"

UCLASS()
class UScopeReticleComponent : public UWidgetComponent
{
    GENERATED_BODY()

public:
    UScopeReticleComponent();
    void SetAperturePlaneX(double InX) { AperturePlaneX = InX; }
    void AlignToViewCenter();

protected:
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

private:
    double AperturePlaneX = 0.0;
};
