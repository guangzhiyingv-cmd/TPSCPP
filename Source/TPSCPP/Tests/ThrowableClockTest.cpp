#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Editor.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "GameMode/TPSCPPGameMode.h"
#include "GameState/TPSCPPGameState.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PlayerController/TPSCPPPlayerController.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Tests/AutomationEditorCommon.h"
#include "Weapon/ThrowableField.h"

namespace
{
class FCheckLateThrowableClock : public IAutomationLatentCommand
{
public:
	FCheckLateThrowableClock(FAutomationTestBase& InTest, FString Previous)
		: Test(InTest), PreviousURL(MoveTemp(Previous)) {}

	~FCheckLateThrowableClock()
	{
		GEditor->InEditorGameURLOptions = PreviousURL;
		if (LateWorld.IsValid() && Clock.IsValid() && LateWorld->GetGameState() == nullptr)
			LateWorld->SetGameState(Clock.Get());
	}

	bool Update() override
	{
		if (FPlatformTime::Seconds() - Started > 45.)
		{
			Test.AddError(FString::Printf(TEXT("Late throwable clock test timed out at step %d"), Step));
			return true;
		}

		UWorld* Host = nullptr;
		for (const auto& Context : GEngine->GetWorldContexts())
		{
			auto* World = Context.World();
			if (!World || World->WorldType != EWorldType::PIE) continue;
			if (World->GetNetMode() == NM_ListenServer) Host = World;
			if (World->GetNetMode() == NM_Client)
			{
				if (!FirstClient.IsValid()) FirstClient = World;
				else if (FirstClient.Get() != World) LateWorld = World;
			}
		}

		if (!Host || !FirstClient.IsValid()) return false;
		const double Now = Host->GetTimeSeconds();
		auto* Mode = Host->GetAuthGameMode<ATPSCPPGameMode>();
		switch (Step)
		{
		case 0:
		{
			auto* HostPC = Cast<ATPSCPPPlayerController>(Host->GetFirstPlayerController());
			auto* GuestPC = Cast<ATPSCPPPlayerController>(FirstClient->GetFirstPlayerController());
			if (!HostPC || !GuestPC || !HostPC->PlayerState || !GuestPC->PlayerState) return false;
			HostPC->SubmitRoomReady(true, {});
			GuestPC->SubmitRoomReady(true, {});
			break;
		}
		case 1:
			if (!Mode->IsMatchInProgress()) return false;
			GEditor->RequestLateJoin();
			break;
		case 2:
		{
			if (!LateWorld.IsValid() || !LateWorld->GetFirstPlayerController()) return false;
			Clock = LateWorld->GetGameState<ATPSCPPGameState>();
			double Offset;
			if (!Clock.IsValid() || !Clock->TryGetServerClockOffset(Offset)) return false;
			// Hold the late client's GameState out of the world while actual field actors replicate.
			LateWorld->SetGameState(nullptr);
			SpawnField(Host, EThrowableEffect::Smoke, FVector(-310, 401, 10));
			SpawnField(Host, EThrowableEffect::Fire, FVector(-162, 401, 170));
			break;
		}
		case 3:
		{
			if (Now - Stamp < 1.2) return false;
			int32 Fields = 0;
			for (TActorIterator<AThrowableField> It(LateWorld.Get()); It; ++It)
			{
				++Fields;
				TInlineComponentArray<UStaticMeshComponent*> Components(*It);
				for (const auto* Component : Components)
				{
					auto* MID = Cast<UMaterialInstanceDynamic>(Component->GetMaterial(0));
					if (!MID) continue;
					Test.TestEqual(TEXT("Field stays hidden without a server clock"),
						MID->K2_GetScalarParameterValue(TEXT("Duration")), 0.f);
					Materials.Emplace(Component, MID);
				}
			}
			if (Fields != 2 || Materials.Num() < 3)
			{
				Test.AddError(TEXT("Both field actors and their material instances must exist before the clock"));
				return true;
			}
			Test.TestNull(TEXT("Clock still absent when fields are already present"), LateWorld->GetGameState());
			Test.AddInfo(FString::Printf(TEXT("Before clock: %d fields and %d inactive materials"), Fields, Materials.Num()));
			LateWorld->SetGameState(Clock.Get());
			break;
		}
		case 4:
		{
			if (Now - Stamp < .16) return false;
			double WorstError = 0.;
			for (const auto& Entry : Materials)
			{
				if (!Entry.Key.IsValid() || !Entry.Value.IsValid() || Entry.Key->GetMaterial(0) != Entry.Value.Get())
				{
					Test.AddError(TEXT("Clock recovery replaced an existing field or material"));
					return true;
				}
				const auto& State = CastChecked<AThrowableField>(Entry.Key->GetOwner())->GetState();
				const float Duration = Entry.Value->K2_GetScalarParameterValue(TEXT("Duration"));
				Test.TestTrue(TEXT("The existing material becomes active"), Duration > 0.f);
				const double Expected = Now - State.Start - (State.Duration - Duration);
				const double Actual = LateWorld->GetTimeSeconds() - Entry.Value->K2_GetScalarParameterValue(TEXT("Start"));
				WorstError = FMath::Max(WorstError, FMath::Abs(Actual - Expected));
			}
			Test.AddInfo(FString::Printf(TEXT("Sample %d after clock: maximum material age error %.3f s"), Samples + 1, WorstError));
			Test.TestTrue(TEXT("All retained materials follow the current server phase"), WorstError < .55);
			if (++Samples < 4)
			{
				Stamp = Now;
				return false;
			}
			Mode->EndMatch();
			break;
		}
		case 5:
			for (auto* World : {Host, FirstClient.Get(), LateWorld.Get()})
				if (TActorIterator<AThrowableField>(World)) return false;
			Test.AddInfo(TEXT("Round end removed the recovered smoke and fire from all three worlds"));
			return true;
		}
		Stamp = Now;
		++Step;
		return false;
	}

private:
	static void SpawnField(UWorld* World, EThrowableEffect Effect, FVector Point)
	{
		const FTransform At(Point);
		auto* Field = World->SpawnActorDeferred<AThrowableField>(AThrowableField::StaticClass(), At);
		Field->InitializeField(Effect, nullptr, Point);
		Field->FinishSpawning(At);
	}

	FAutomationTestBase& Test;
	FString PreviousURL;
	TWeakObjectPtr<UWorld> FirstClient, LateWorld;
	TWeakObjectPtr<ATPSCPPGameState> Clock;
	TArray<TPair<TWeakObjectPtr<const UStaticMeshComponent>, TWeakObjectPtr<UMaterialInstanceDynamic>>> Materials;
	double Started = FPlatformTime::Seconds(), Stamp = 0.;
	int32 Step = 0, Samples = 0;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(TTPSCPPThrowableClockTest, "TPSCPP.PIE.Throwables.LateClock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool TTPSCPPThrowableClockTest::RunTest(const FString&)
{
	auto* Settings = DuplicateObject<ULevelEditorPlaySettings>(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage());
	Settings->SetPlayNetMode(PIE_ListenServer);
	Settings->SetPlayNumberOfClients(2);
	Settings->SetRunUnderOneProcess(true);
	FRequestPlaySessionParams Params;
	Params.EditorPlaySettings = Settings;
	if (!GEditor->GetEditorWorldContext().World()->GetMapName().Contains(TEXT("GameLevel")))
		FAutomationEditorCommonUtils::LoadMap(TEXT("/Game/Maps/GameLevel"));
	const FString PreviousURL = GEditor->InEditorGameURLOptions;
	GEditor->InEditorGameURLOptions = TEXT("?Room=Private");
	GEditor->RequestPlaySession(Params);
	ADD_LATENT_AUTOMATION_COMMAND(FCheckLateThrowableClock(*this, PreviousURL));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
#endif
