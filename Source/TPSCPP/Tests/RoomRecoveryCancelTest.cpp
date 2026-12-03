#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Flow/RoomDirectory.h"
#include "Flow/RoomMenuMode.h"
#include "Flow/RoomScreen.h"
#include "MultiplayerSessionsSubsystem.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemUtils.h"
#include "Types/SlateAttributeMetaData.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
TSharedPtr<SButton> FindMenuButton(const TSharedRef<SWidget>& Widget, const FString& Label, TSharedPtr<SButton> Button = nullptr)
{
	// Both clicks run in one game-thread turn, before the asynchronous OSS callback.
	FSlateAttributeMetaData::UpdateOnlyVisibilityAttributes(Widget.Get(),
		FSlateAttributeMetaData::EInvalidationPermission::AllowInvalidationIfConstructed);
	if (!Widget->GetVisibility().IsVisible()) return nullptr;
	if (Widget->GetType() == FName(TEXT("SButton"))) Button = StaticCastSharedRef<SButton>(Widget);
	if (Button && Widget->GetType() == FName(TEXT("STextBlock")) &&
		StaticCastSharedRef<STextBlock>(Widget)->GetText().ToString() == Label) return Button;
	auto* Children = Widget->GetChildren();
	for (int32 I = 0; I < Children->Num(); ++I)
		if (auto Found = FindMenuButton(Children->GetChildAt(I), Label, Button)) return Found;
	return nullptr;
}

class FCancelDuringRoomRecovery : public IAutomationLatentCommand
{
public:
	explicit FCancelDuringRoomRecovery(FAutomationTestBase& InTest) : Test(InTest) {}
	~FCancelDuringRoomRecovery()
	{
		if (!Service.IsValid()) return;
		Service->MultiplayerOnCreateSessionComplete.Remove(CreateHandle);
		Service->MultiplayerOnDestroySessionComplete.Remove(DestroyHandle);
		Service->MultiplayerOnFindSessionsComplete.Remove(FindHandle);
	}
	bool Update() override
	{
		if (FPlatformTime::Seconds() - Started > 65.) return Fail(TEXT("Steam recovery test timed out"));
		auto* World = GEngine->GetCurrentPlayWorld();
		auto* PC = World ? Cast<ARoomMenuController>(World->GetFirstPlayerController()) : nullptr;
		if (!PC || !PC->RoomScreen) return false;
		auto* Dir = World->GetGameInstance()->GetSubsystem<URoomDirectory>();
		auto Click = [&](const TCHAR* Caption) {
			auto Button = FindMenuButton(PC->RoomScreen->TakeWidget(), Caption);
			if (!Button) return false;
			Button->SimulateClick();
			return true;
		};
		switch (Step)
		{
		case 0:
		{
			auto* OSS = Online::GetSubsystem(World);
			if (!OSS || OSS->GetSubsystemName() != TEXT("STEAM")) return Fail(TEXT("Standalone Steam login required"));
			Service = World->GetGameInstance()->GetSubsystem<UMultiplayerSessionsSubsystem>();
			if (Service->HasRoomSession() || Dir->Busy()) return Fail(TEXT("Requires an idle main menu"));
			CreateHandle = Service->MultiplayerOnCreateSessionComplete.AddLambda([this](bool OK) { Created = OK; });
			DestroyHandle = Service->MultiplayerOnDestroySessionComplete.AddLambda([this](bool OK) { Destroyed = OK; });
			FindHandle = Service->MultiplayerOnFindSessionsComplete.AddLambda([this](bool, FMultiplayerSessionResults) { ++SearchResults; });
			Service->CreateSession(2, TEXT("FreeForAll"), true, LexToString((uint64(FGuid::NewGuid().A) << 32) | FGuid::NewGuid().B));
			break;
		}
		case 1:
			if (!Created.IsSet()) return false;
			if (!Created.GetValue()) return Fail(TEXT("Could not create a private Steam session"));
			Dir->OnRoomClosed(FText::FromString(TEXT("房主已关闭房间")));
			if (!Dir->Busy() || Destroyed.IsSet()) return Fail(TEXT("Expected outstanding Steam DestroySession"));
			if (!Click(TEXT("开始游戏"))) return Fail(TEXT("Start button unavailable during recovery"));
			if (!Click(TEXT("取消匹配"))) return Fail(TEXT("Cancel button unavailable after queuing start"));
			if (Destroyed.IsSet()) return Fail(TEXT("Both clicks must precede the destroy callback"));
			break;
		case 2:
			if (!Destroyed.IsSet()) return false;
			Dir->ResumeMenuAction();
			if (!Destroyed.GetValue() || Service->HasRoomSession() || Dir->Busy() || SearchResults)
			{
				Dir->Cancel();
				return Fail(TEXT("Cancelled request started after old session cleanup"));
			}
			IdleSince = FPlatformTime::Seconds();
			break;
		case 3:
			if (FPlatformTime::Seconds() - IdleSince < 10.5) return false;
			if (Dir->Busy() || SearchResults || Service->HasRoomSession())
				return Fail(TEXT("Cancellation must outlast the quick-match auto-create deadline"));
			if (!Click(TEXT("开始游戏")) || !Dir->Busy()) return Fail(TEXT("Manual retry did not start"));
			if (!Click(TEXT("取消匹配"))) return Fail(TEXT("Could not stop the retry search"));
			break;
		case 4:
			if (Dir->Busy() || SearchResults == 0) return false;
			Test.TestEqual(TEXT("Only the explicit retry issued an OSS search"), SearchResults, 1);
			Test.AddInfo(TEXT("MainMenu: both clicks before Steam destroy completed, zero searches or rooms for 10.5 s, one search on manual retry."));
			return true;
		}
		++Step;
		return false;
	}
private:
	bool Fail(const TCHAR* Why) { Test.AddError(Why); return true; }
	FAutomationTestBase& Test;
	TWeakObjectPtr<UMultiplayerSessionsSubsystem> Service;
	FDelegateHandle CreateHandle, DestroyHandle, FindHandle;
	TOptional<bool> Created, Destroyed;
	int32 Step = 0, SearchResults = 0;
	double Started = FPlatformTime::Seconds(), IdleSince = 0.;
};
}
IMPLEMENT_COMPLEX_AUTOMATION_TEST(TTPSCPPRecoveryCancelTest, "TPSCPP.Online.RecoveryCancel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
void TTPSCPPRecoveryCancelTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	if (FParse::Param(FCommandLine::Get(), TEXT("TestSteamRoom"))) { Names.Add(TEXT("Steam")); Commands.Add(TEXT("Steam")); }
}
bool TTPSCPPRecoveryCancelTest::RunTest(const FString&)
{
	ADD_LATENT_AUTOMATION_COMMAND(FCancelDuringRoomRecovery(*this));
	return true;
}
#endif
