#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Flow/RoomRules.h"
#include "RoomScreen.generated.h"

class ATPSCPPPlayerController;
class URoomDirectory;
class SVerticalBox;
class SBox;
class SEditableTextBox;
class ARoomPortrait;
enum class ERoomPage : uint8
{
	Hidden,
	Home,
	Search,
	Prepare,
	Death,
	Results,
	Leave
};

UCLASS()
class URoomScreen : public UUserWidget
{
	GENERATED_BODY()
  public:
	bool Update();
	void ToggleLeave();
	virtual void NativeDestruct() override;

  protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

  private:
	ERoomPage Page = ERoomPage::Hidden;
	bool bSearchPage = false;
	bool bConfirmLeave = false;
	bool bReturned = false;
	bool bShowMembers = false;
	uint32 DrawnRevision = 0;
	uint32 ResultsRevision = 0;
	FRoomLoadout Draft;
	UPROPERTY()
	TObjectPtr<ARoomPortrait> Portrait;
	TSharedPtr<SBox> Body;
	TSharedPtr<SEditableTextBox> Code;
	TSharedRef<SWidget> Build();
	TSharedRef<SWidget> Preparation();
	TSharedRef<SWidget> RoomList();
	TSharedRef<SWidget> Scoreboard();
	FString MatchInfo() const;
	ATPSCPPPlayerController *Controller() const;
	URoomDirectory *Directory() const;
	void Refresh();
	void NotifyLeave();
};
