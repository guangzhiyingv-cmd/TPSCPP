#pragma once
#include "Camera/CameraActor.h"
#include "Flow/RoomRules.h"
#include "RoomPortrait.generated.h"
class ATPSCPPCharacter;
UCLASS()
class ARoomPortrait : public ACameraActor
{
	GENERATED_BODY()
  public:
	void SetStage(bool bMenu, const FRoomLoadout &Loadout);
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

  private:
	UPROPERTY()
	TObjectPtr<ATPSCPPCharacter> Model;
	UPROPERTY()
	TObjectPtr<USkeletalMeshComponent> DisplayGun;
	int32 CharacterIndex = INDEX_NONE;
	int32 WeaponIndex = INDEX_NONE;
	bool bBuilt = false;
};
