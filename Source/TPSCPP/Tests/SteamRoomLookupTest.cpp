#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "MultiplayerSessionsSubsystem.h"
#include "OnlineSubsystemUtils.h"
#include "OnlineSubsystem.h"
#include "OnlineSessionSettings.h"

namespace
{
// Runs in a standalone game with Steam signed in. Never touches an existing game session.
class FFindOwnSteamRoom : public IAutomationLatentCommand
{
public:
	explicit FFindOwnSteamRoom(FAutomationTestBase& InTest) : Test(InTest) {}
	~FFindOwnSteamRoom()
	{
		if (Service.IsValid()) Service->MultiplayerOnCreateSessionComplete.Remove(CreateHandle);
	}
	bool Update() override
	{
		if (Step == EStep::Start)
		{
			UWorld* World = GEngine->GetCurrentPlayWorld();
			auto* OSS = World ? Online::GetSubsystem(World) : nullptr;
			if (!OSS || OSS->GetSubsystemName() != TEXT("STEAM")) return Fail(TEXT("Requires a standalone Steam game"));
			Service = World->GetGameInstance()->GetSubsystem<UMultiplayerSessionsSubsystem>();
			if (Service->HasRoomSession()) return Fail(TEXT("Start the test from the main menu with no active session"));
			Code = LexToString((uint64(FGuid::NewGuid().A) << 32) | FGuid::NewGuid().B);
			Step = EStep::Creating;
			CreateHandle = Service->MultiplayerOnCreateSessionComplete.AddLambda([this](bool OK) {
				Step = OK ? EStep::Search : EStep::Failed;
			});
			Service->CreateSession(2, TEXT("FreeForAll"), true, Code);
		}
		if (Step == EStep::Search && FPlatformTime::Seconds() >= RetryAt)
		{
			Step = EStep::Searching;
			const auto* Session = Service->GetSessionInterface()->GetNamedSession(NAME_GameSession);
			const FString Expected = Session && Session->SessionInfo ? Session->SessionInfo->GetSessionId().ToString() : FString();
			auto State = Result;
			if (!Service->FindSteamRoomByCode(Code, [State, Expected](bool OK, uint64 Id) {
				*State = !OK ? EResult::Failed : !Id ? EResult::Missing :
					(LexToString(Id) == Expected ? EResult::Matched : EResult::Failed);
			})) Step = EStep::Failed;
		}
		if (*Result == EResult::Missing)
		{
			*Result = EResult::Pending;
			RetryAt = FPlatformTime::Seconds() + 1.;
			Step = EStep::Search;
		}
		if (Step != EStep::Cleaning && (Step == EStep::Failed || *Result == EResult::Failed ||
			*Result == EResult::Matched || FPlatformTime::Seconds() - Started > 40.))
		{
			Test.TestTrue(TEXT("Worldwide exact lookup returned the hosted private lobby ID"), *Result == EResult::Matched);
			Step = EStep::Cleaning;
			if (Service->HasRoomSession()) Service->DestroySession();
		}
		if (Step == EStep::Cleaning && !Service->HasRoomSession()) return true;
		if (FPlatformTime::Seconds() - Started > 55.) return Fail(TEXT("Steam room cleanup timed out"));
		return false;
	}
private:
	enum class EStep { Start, Creating, Search, Searching, Failed, Cleaning };
	enum class EResult { Pending, Matched, Missing, Failed };
	bool Fail(const TCHAR* Reason) { Test.AddError(Reason); return true; }
	FAutomationTestBase& Test;
	TWeakObjectPtr<UMultiplayerSessionsSubsystem> Service;
	EStep Step = EStep::Start;
	TSharedRef<EResult> Result = MakeShared<EResult>(EResult::Pending);
	FDelegateHandle CreateHandle;
	FString Code;
	double Started = FPlatformTime::Seconds(), RetryAt = 0.;
};
}
IMPLEMENT_COMPLEX_AUTOMATION_TEST(TSteamExactRoomTest, "TPSCPP.Online.SteamExactRoom",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
void TSteamExactRoomTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	if (FParse::Param(FCommandLine::Get(), TEXT("TestSteamRoom")))
	{
		Names.Add(TEXT("Private"));
		Commands.Add(TEXT("Private"));
	}
}
bool TSteamExactRoomTest::RunTest(const FString&)
{
	ADD_LATENT_AUTOMATION_COMMAND(FFindOwnSteamRoom(*this));
	return true;
}
#endif
