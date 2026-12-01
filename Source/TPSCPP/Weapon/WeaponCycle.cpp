#include "Weapon/Weapon.h"
#include "AbilitySystem/TPSCPPGameplayTags.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "GameFramework/GameStateBase.h"
#include "GameplayCueManager.h"
#include "Sound/SoundBase.h"
#include "TPSCPP.h"
#include "Weapon/Casing.h"

bool AWeapon::UsesWeaponCycle() const
{
    return WeaponData.Cycle.Duration > 0.f;
}

double AWeapon::GetCycleClock() const
{
    const UWorld* World = GetWorld();
    if (const AGameStateBase* State = World->GetGameState())
    {
        return State->GetServerWorldTimeSeconds();
    }
    return World->GetTimeSeconds();
}

double AWeapon::GetCycleElapsed() const
{
    return CyclePresentationShotTime < 0. ? -1. : FMath::Max(0., GetCycleClock() - CyclePresentationShotTime);
}

bool AWeapon::IsCycling() const
{
    return GetCycleTimeRemaining() > 0.f;
}

float AWeapon::GetCycleTimeRemaining() const
{
    if (!UsesWeaponCycle()) return 0.f;
    const double Start = FMath::Max(PredictedCycleShotTime, CycleShotTime);
    return Start < 0. ? 0.f : FMath::Max(0., Start + WeaponData.Cycle.Delay + WeaponData.Cycle.Duration - GetCycleClock());
}

float AWeapon::GetShotInterval() const
{
    return UsesWeaponCycle() ? FMath::Max(FireDelay, WeaponData.Cycle.Delay + WeaponData.Cycle.Duration) : FireDelay;
}

void AWeapon::BeginWeaponCycle()
{
    if (!UsesWeaponCycle()) return;
    CyclePresentationShotTime = GetCycleClock();
    if (HasAuthority())
    {
        CycleShotTime = CyclePresentationShotTime;
        ForceNetUpdate();
    }
    else
    {
        PredictedCycleShotTime = CyclePresentationShotTime;
    }
    bCycleCasingEjected = false;
    bCycleSoundPlayed = false;
}

void AWeapon::OnRep_CycleShotTime()
{
    if (PredictedCycleShotTime < 0.)
    {
        CyclePresentationShotTime = CycleShotTime;
        bCycleCasingEjected = false;
        bCycleSoundPlayed = false;
    }
    PredictedCycleShotTime = -1.;
}

void AWeapon::RejectPredictedCycle()
{
    if (PredictedCycleShotTime < 0.) return;
    PredictedCycleShotTime = -1.;
    CyclePresentationShotTime = CycleShotTime;
    bCycleCasingEjected = true;
    bCycleSoundPlayed = true;
}

void AWeapon::SampleCycleMesh(USkeletalMeshComponent& Mesh, double Elapsed) const
{
    UAnimSequenceBase* Clip = Cast<UAnimSequenceBase>(FireAnim);
    if (!Clip) return;
    UAnimSingleNodeInstance* Anim = Mesh.GetSingleNodeInstance();
    if (!Anim || Anim->GetCurrentAsset() != Clip)
    {
        Mesh.PlayAnimation(Clip, false);
        Anim = Mesh.GetSingleNodeInstance();
    }
    if (!Anim) return;

    const FWeaponCycleSettings& Cycle = WeaponData.Cycle;
    const double Phase = FMath::Clamp((Elapsed - Cycle.Delay) / Cycle.Duration, 0., 1.);
    // A bolt-cycle needs time to reach the handle and return to the grip.
    const double Movement = Cycle.RightHandBone.IsNone() ? Phase : FMath::GetMappedRangeValueClamped(
        FVector2D(0.16, 0.84), FVector2D(0.0, 1.0), Phase);
    Anim->SetPlaying(false);
    Anim->SetPosition(FMath::Lerp(double(Cycle.ClipStartFraction), 1., Movement) * Clip->GetPlayLength(), false);
    Mesh.TickAnimation(0.f, false);
    Mesh.RefreshBoneTransforms();
}

void AWeapon::UpdateCycleEffects(const USkeletalMeshComponent& Mesh, double Elapsed)
{
    const FWeaponCycleSettings& Cycle = WeaponData.Cycle;
    const double CycleTime = Elapsed - Cycle.Delay;
    if (CycleTime < 0. || CycleTime >= Cycle.Duration) return;

    if (!bCycleSoundPlayed)
    {
        bCycleSoundPlayed = true;
        if (Cycle.Sound && CycleTime < Cycle.Sound->GetDuration() && GetNetMode() != NM_DedicatedServer)
        {
            FGameplayCueParameters Parameters;
            Parameters.SourceObject = this;
            Parameters.Location = Mesh.GetSocketLocation(TEXT("AmmoEject"));
            Parameters.RawMagnitude = CycleTime;
            UGameplayCueManager::ExecuteGameplayCue_NonReplicated(GetOwner(), TPSCPPGameplayTags::Cue_Weapon_Cycle, Parameters);
        }
    }

    if (!bCycleCasingEjected && CycleTime >= Cycle.Duration * Cycle.EjectFraction)
    {
        bCycleCasingEjected = true;
        EjectCasing(Mesh);
    }
}

void AWeapon::EjectCasing(const USkeletalMeshComponent& Mesh) const
{
    static const FName EjectSocket(TEXT("AmmoEject"));
    if (!CasingClass || !Mesh.DoesSocketExist(EjectSocket)) return;
    const FTransform Socket = Mesh.GetSocketTransform(EjectSocket);
    FActorSpawnParameters SpawnParameters;
    SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    if (ACasing* Casing = GetWorld()->SpawnActor<ACasing>(CasingClass, Socket.GetLocation(), Socket.Rotator(), SpawnParameters))
    {
        Casing->GetCasingMesh()->AddImpulse(Socket.GetRotation().GetAxisX() * EjectImpulseStrength);
        UE_LOG(LogTPSCPP, VeryVerbose, TEXT("%s ejected %s"), *GetName(), *Casing->GetName());
    }
}
