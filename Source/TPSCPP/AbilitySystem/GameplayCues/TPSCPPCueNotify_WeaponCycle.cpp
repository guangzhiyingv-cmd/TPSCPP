#include "AbilitySystem/GameplayCues/TPSCPPCueNotify_WeaponCycle.h"

#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "TPSCPP.h"
#include "Weapon/Weapon.h"

bool UTPSCPPCueNotify_WeaponCycle::OnExecute_Implementation(AActor* MyTarget, const FGameplayCueParameters& Parameters) const
{
	const APawn* Shooter = Cast<APawn>(MyTarget);
	const AWeapon* Weapon = Cast<AWeapon>(Parameters.SourceObject.Get());
	USoundBase* Sound = Weapon ? Weapon->GetWeaponData().Cycle.Sound.Get() : nullptr;
	if (!Shooter || !Sound) return false;

	// Start at the elapsed animation time if the cycle was already underway when it arrived.
	const float StartTime = Parameters.RawMagnitude;
	if (Shooter->IsLocallyControlled())
	{
		UGameplayStatics::PlaySound2D(Shooter, Sound, 1.f, 1.f, StartTime, nullptr, Weapon, false);
	}
	else
	{
		UGameplayStatics::PlaySoundAtLocation(Shooter, Sound, Parameters.Location, FRotator::ZeroRotator,
			1.f, 1.f, StartTime, nullptr, nullptr, Weapon);
	}

	UE_LOG(LogTPSCPP, VeryVerbose, TEXT("Weapon cycle sound: %s %s %s at %.3f s"), *Shooter->GetPathName(),
		*Sound->GetName(), Shooter->IsLocallyControlled() ? TEXT("owner") : TEXT("observer"), StartTime);
	return true;
}
