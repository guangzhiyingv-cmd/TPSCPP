#include "Weapon/Weapon.h"
#include "Animation/AnimMontage.h"
#include "TPSCPP.h"

float AWeapon::GetReloadPlayRate(const UAnimMontage& Montage, float Duration) const
{
	if (!WeaponData.bReloadOneAtATime)
	{
		return Montage.GetSectionLength(0) / FMath::Max(Duration, .01f);
	}
	return Montage.GetPlayLength() / FMath::Max(Duration, .01f) / FMath::Max(Montage.RateScale, UE_SMALL_NUMBER);
}

bool AWeapon::GetShellReloadTiming(float& FirstSeat, float& Repeat, float& Exit) const
{
	const UAnimMontage* Montage = GetReloadMontage();
	if (!Montage || Montage->GetNumSections() != 4 || Montage->GetSectionIndex(TEXT("Insert")) != 1 ||
		Montage->GetSectionIndex(TEXT("Seat")) != 2 || Montage->GetSectionIndex(TEXT("Finish")) != 3 ||
		Montage->RateScale <= 0.f || Montage->GetPlayLength() <= 0.f)
	{
		UE_LOG(LogTPSCPP, Error, TEXT("%s needs a forward reload montage with opening, Insert, Seat and Finish sections: %s"),
			*GetName(), *GetNameSafe(Montage));
		return false;
	}
	const float SecondsPerAnimSecond = ReloadTime / Montage->GetPlayLength();
	const float InsertLength = Montage->GetSectionLength(1);
	const float SeatLength = Montage->GetSectionLength(2);
	FirstSeat = (Montage->GetSectionLength(0) + InsertLength) * SecondsPerAnimSecond;
	Repeat = (InsertLength + SeatLength) * SecondsPerAnimSecond;
	Exit = (SeatLength + Montage->GetSectionLength(3)) * SecondsPerAnimSecond;
	return true;
}
