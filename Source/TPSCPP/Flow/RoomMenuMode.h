#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "PlayerController/TPSCPPPlayerController.h"
#include "RoomMenuMode.generated.h"

UCLASS()
class ARoomMenuController : public ATPSCPPPlayerController
{
	GENERATED_BODY()
};

UCLASS()
class ARoomMenuMode : public AGameModeBase
{
	GENERATED_BODY()
  public:
	ARoomMenuMode();
};
