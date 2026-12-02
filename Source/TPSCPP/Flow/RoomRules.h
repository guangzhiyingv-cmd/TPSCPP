#pragma once
#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "RoomRules.generated.h"

class AWeapon;
class ATPSCPPCharacter;
class UGameplayAbility;

UENUM()
enum class ERoomKind : uint8
{
	None,
	Public,
	Private
};

USTRUCT()
struct FRoomSkill
{
	GENERATED_BODY()
	UPROPERTY()
	FString Label;
	UPROPERTY()
	TSoftClassPtr<UGameplayAbility> Ability;
};

USTRUCT()
struct FRoomCharacter
{
	GENERATED_BODY()
	UPROPERTY()
	FString Label;
	UPROPERTY()
	TSoftClassPtr<ATPSCPPCharacter> Pawn;
	UPROPERTY()
	FRoomSkill SkillOne;
	UPROPERTY()
	FRoomSkill SkillTwo;
};

USTRUCT()
struct FRoomWeapon
{
	GENERATED_BODY()
	UPROPERTY()
	FString Label;
	UPROPERTY()
	TSoftClassPtr<AWeapon> Weapon;
};

USTRUCT()
struct FRoomThrowable
{
	GENERATED_BODY()
	UPROPERTY()
	FString Label;
	UPROPERTY()
	TSoftClassPtr<UGameplayAbility> Ability;
	UPROPERTY()
	int32 Quantity = 1;
};

USTRUCT(BlueprintType)
struct FRoomLoadout
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly)
	int32 Character = 0;
	UPROPERTY(BlueprintReadOnly)
	int32 Primary = 0;
	UPROPERTY(BlueprintReadOnly)
	int32 Secondary = 0;
	UPROPERTY(BlueprintReadOnly)
	int32 Throwable = 0;
};

UCLASS(Config = Game, DefaultConfig)
class URoomRules : public UObject
{
	GENERATED_BODY()
  public:
	UPROPERTY(Config)
	TArray<FRoomCharacter> Characters;
	UPROPERTY(Config)
	TArray<FRoomWeapon> Primaries;
	UPROPERTY(Config)
	TArray<FRoomWeapon> Secondaries;
	UPROPERTY(Config)
	TArray<FRoomThrowable> Throwables;
	UPROPERTY(Config)
	int32 Capacity = 6;
	UPROPERTY(Config)
	int32 MinimumReady = 2;
	UPROPERTY(Config)
	float PublicCountdown = 10;
	UPROPERTY(Config)
	float PrivateCountdown = 3;
	UPROPERTY(Config)
	float RespawnSeconds = 3;
	UPROPERTY(Config)
	int32 KillLimit = 30;
	UPROPERTY(Config)
	float RoundSeconds = 600;
	UPROPERTY(Config)
	float ResultsSeconds = 10;
	bool AllowsGun(const AWeapon& Gun) const;
	bool IsSidearm(const AWeapon& Gun) const;
	bool Accepts(const FRoomLoadout &Loadout) const;
};
