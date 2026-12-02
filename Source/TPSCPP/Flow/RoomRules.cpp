#include "Flow/RoomRules.h"
#include "Weapon/Weapon.h"

namespace
{
	bool ContainsGun(const TArray<FRoomWeapon>& Pool, const AWeapon& Gun)
	{
		const FSoftObjectPath Class(Gun.GetClass());
		return Pool.ContainsByPredicate([&](const FRoomWeapon& Entry) { return Entry.Weapon.ToSoftObjectPath() == Class; });
	}
}

bool URoomRules::IsSidearm(const AWeapon& Gun) const
{
	return ContainsGun(Secondaries, Gun);
}

bool URoomRules::AllowsGun(const AWeapon& Gun) const
{
	return IsSidearm(Gun) || ContainsGun(Primaries, Gun);
}

bool URoomRules::Accepts(const FRoomLoadout &Loadout) const
{
	return Characters.IsValidIndex(Loadout.Character) && Primaries.IsValidIndex(Loadout.Primary) &&
	       Secondaries.IsValidIndex(Loadout.Secondary) &&
	       (Loadout.Throwable == INDEX_NONE || Throwables.IsValidIndex(Loadout.Throwable));
}
