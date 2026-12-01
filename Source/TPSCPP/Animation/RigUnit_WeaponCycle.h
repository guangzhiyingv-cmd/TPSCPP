#pragma once

#include "Units/RigUnit.h"
#include "RigUnit_WeaponCycle.generated.h"

USTRUCT(meta = (DisplayName = "Cycle Weapon Hands", Category = "Character|Arms"))
struct TPSCPP_API FRigUnit_WeaponCycle : public FRigUnitMutable
{
    GENERATED_BODY()

    RIGVM_METHOD()
    virtual void Execute() override;
};
