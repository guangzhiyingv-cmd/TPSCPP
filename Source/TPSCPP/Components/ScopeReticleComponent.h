#pragma once

#include "Components/WidgetComponent.h"
#include "ScopeReticleComponent.generated.h"

UCLASS()
class UScopeReticleComponent : public UWidgetComponent
{
    GENERATED_BODY()

public:
    UScopeReticleComponent();
    void SetAperture(const FVector& Center, double Radius)
    {
        ApertureCenter = Center;
        ApertureRadius = Radius;
    }
    void AlignToViewCenter();

protected:
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

private:
    FVector ApertureCenter = FVector::ZeroVector;
    double ApertureRadius = 0.0;
};
