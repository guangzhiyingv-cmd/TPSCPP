#include "Flow/RoomMenuMode.h"
ARoomMenuMode::ARoomMenuMode()
{
	PlayerControllerClass = ARoomMenuController::StaticClass();
	DefaultPawnClass = nullptr;
	HUDClass = nullptr;
}
