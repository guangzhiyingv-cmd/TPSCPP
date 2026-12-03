#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Editor.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Tests/AutomationEditorCommon.h"
#include "Character/TPSCPPCharacter.h"
#include "HUD/PlayerHUD.h"
#include "PlayerController/TPSCPPPlayerController.h"
#include "Weapon/ThrowableField.h"

namespace
{
void SpawnFlashTestSolid(UWorld* World, const FVector& Center, const FVector& HalfSize)
{
	const FTransform Transform(FQuat::Identity, Center, HalfSize / 50.);
	auto* Solid = World->SpawnActorDeferred<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Transform);
	auto* Mesh = Solid->GetStaticMeshComponent();
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube")));
	Mesh->SetIsReplicated(true);
	Solid->SetReplicates(true);
	Solid->SetReplicateMovement(true);
	Solid->bAlwaysRelevant = true;
	Solid->FinishSpawning(Transform);
}

void TriggerTestFlash(UWorld* World, const FVector& Point)
{
	const FTransform Transform(Point);
	auto* Field = World->SpawnActorDeferred<AThrowableField>(AThrowableField::StaticClass(), Transform);
	Field->InitializeField(EThrowableEffect::Flash, nullptr, Point);
	Field->FinishSpawning(Transform);
}

class FCheckFlashWallView : public IAutomationLatentCommand
{
public:
	FCheckFlashWallView(FAutomationTestBase& InTest, FString InPreviousURL)
		: Test(InTest), PreviousURL(MoveTemp(InPreviousURL)) {}

	~FCheckFlashWallView()
	{
		GEditor->InEditorGameURLOptions = PreviousURL;
	}

	bool Update() override
	{
		if (FPlatformTime::Seconds() - Started > 100.)
			return Fail(FString::Printf(TEXT("Flash wall view timed out at step %d, viewer %d"), Step, Viewer));

		ATPSCPPPlayerController* Players[2]{};
		for (const auto& Context : GEngine->GetWorldContexts())
		{
			UWorld* World = Context.World();
			if (!World || World->WorldType != EWorldType::PIE) continue;
			auto* PC = Cast<ATPSCPPPlayerController>(World->GetFirstPlayerController());
			if (World->GetNetMode() == NM_ListenServer) Players[0] = PC;
			if (World->GetNetMode() == NM_Client) Players[1] = PC;
		}
		if (!Players[0] || !Players[1] || !Players[0]->PlayerState || !Players[1]->PlayerState) return false;

		UWorld* Host = Players[0]->GetWorld();
		const double Now = Host->GetTimeSeconds();
		if (Step == 0)
		{
			for (auto* PC : Players) PC->SubmitRoomReady(true, {});
			++Step;
			return false;
		}

		ATPSCPPCharacter* ServerPawns[2]{Cast<ATPSCPPCharacter>(Players[0]->GetPawn()), nullptr};
		for (auto It = Host->GetPlayerControllerIterator(); It; ++It)
			if (It->Get() != Players[0]) ServerPawns[1] = Cast<ATPSCPPCharacter>(It->Get()->GetPawn());
		auto* Owner = Cast<ATPSCPPCharacter>(Players[Viewer]->GetPawn());
		auto* Authority = ServerPawns[Viewer];
		if (!Owner || !Authority || !ServerPawns[1 - Viewer] ||
			!Owner->GetCombat()->GetEquippedWeapon() || !Authority->GetCombat()->GetEquippedWeapon())
			return false;

		const FVector Floor(0, Viewer * 2500, 12000);
		const FVector Approach(180, 0, 0);
		auto Place = [](ATPSCPPCharacter* Pawn, const FVector& Feet) {
			Pawn->GetCharacterMovement()->StopMovementImmediately();
			Pawn->SetActorLocationAndRotation(Feet + FVector::UpVector *
				(Pawn->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2), FRotator::ZeroRotator,
				false, nullptr, ETeleportType::TeleportPhysics);
			Pawn->ForceNetUpdate();
		};

		switch (Step)
		{
		case 1:
			SpawnFlashTestSolid(Host, Floor - FVector(0, 0, 15), FVector(900, 1000, 15));
			SpawnFlashTestSolid(Host, Floor + FVector(65, 0, 125), FVector(4, 45, 115));
			Place(Authority, Floor - Approach);
			if (Authority != Owner) Place(Owner, Floor - Approach);
			Players[Viewer]->SetControlRotation(FRotator::ZeroRotator);
			Authority->GetController()->SetControlRotation(FRotator::ZeroRotator);
			break;
		case 2:
			if (Now - Stamp < .65) return false;
			Owner->DoADSStart();
			break;
		case 3:
		{
			if (Now - Stamp < 2.2 || Owner->GetFollowCamera()->IsActive()) return false;
			FVector Eye;
			FRotator View;
			Players[Viewer]->GetPlayerViewPoint(Eye, View);
			const FVector NearADSEye = Eye + Approach;
			// This small occluder crosses the ADS ray off to the side of the muzzle probe.
			Blast = NearADSEye + FVector(165, 280, 0);
			SpawnFlashTestSolid(Host, NearADSEye + (Blast - NearADSEye) * .32, FVector(4, 14, 75));
			break;
		}
		case 4:
			if (Now - Stamp < .65) return false;
			Place(Authority, Floor);
			if (Authority != Owner) Place(Owner, Floor);
			break;
		case 5:
		{
			FVector ActualEye, ServerEye;
			FRotator ActualView, ServerView;
			Players[Viewer]->GetPlayerViewPoint(ActualEye, ActualView);
			Authority->GetFlashExposureView(ServerEye, ServerView);
			const FVector ShoulderEye = Owner->GetFollowCamera()->GetComponentLocation();
			UWorld* OwnerWorld = Owner->GetWorld();
			const FCollisionQueryParams LocalTrace(SCENE_QUERY_STAT(WallFlashOwner), false, Owner);
			const FCollisionQueryParams ServerTrace(SCENE_QUERY_STAT(WallFlashServer), false, Authority);
			const bool ActualBlocked = OwnerWorld->LineTraceTestByChannel(ActualEye, Blast, ECC_Visibility, LocalTrace);
			const bool ServerBlocked = Host->LineTraceTestByChannel(ServerEye, Blast, ECC_Visibility, ServerTrace);
			const bool ShoulderBlocked = OwnerWorld->LineTraceTestByChannel(ShoulderEye, Blast, ECC_Visibility, LocalTrace);
			const double Error = FVector::Dist(ActualEye, ServerEye);
			auto* HUD = CastChecked<APlayerHUD>(Players[Viewer]->GetHUD());
			const float Exposure = HUD->GetFlashIntensity();
			if (Owner->IsWeaponObstructed() || Authority->IsWeaponObstructed())
			{
				const bool bFirstPerson = !Owner->GetFollowCamera()->IsActive();
				const double ToShoulder = FVector::Dist(ActualEye, ShoulderEye);
				const bool bMixing = !bFirstPerson && ToShoulder > 3.;
				if (bFirstPerson) ++ReverseSamples;
				if (bMixing) ++BlendSamples;
				if (bFirstPerson || bMixing)
				{
					MaxError = FMath::Max(MaxError, Error);
					UE_LOG(LogTemp, Log, TEXT("WallFlash peer=%d frame=%llu fps=%d mix=%d localBlocked=%d serverBlocked=%d error=%.2f shoulderDist=%.1f"),
						Viewer, GFrameCounter, bFirstPerson, bMixing, ActualBlocked, ServerBlocked, Error, ToShoulder);
					if (ActualBlocked != ServerBlocked) ++DifferentRays;
				}
				if (!bReverseFlashed && bFirstPerson && ActualBlocked && !ShoulderBlocked &&
					Owner->IsWeaponObstructed() && Authority->IsWeaponObstructed())
				{
					bReverseFlashed = true;
					TriggerTestFlash(Host, Blast);
				}
				if (bReverseFlashed && !bBlendFlashed)
				{
					ReverseExposure = FMath::Max(ReverseExposure, Exposure);
					if (bMixing && !ActualBlocked && ToShoulder > 12.)
					{
						bBlendFlashed = true;
						TriggerTestFlash(Host, Blast);
					}
				}
			}
			if (bBlendFlashed) BlendExposure = FMath::Max(BlendExposure, Exposure);
			if (Now - Stamp < 2.2) return false;
			Test.AddInfo(FString::Printf(TEXT("Wall flash peer=%d reverse frames=%d blend frames=%d mismatched rays=%d max origin error=%.2f cm HUD %.3f -> %.3f"),
				Viewer, ReverseSamples, BlendSamples, DifferentRays, MaxError, ReverseExposure, BlendExposure));
			Test.TestTrue(TEXT("Flash detonated behind cover during reverse"), bReverseFlashed);
			Test.TestTrue(TEXT("Flash detonated in mixed view after clearing the corner"), bBlendFlashed);
			Test.TestTrue(TEXT("Blocked reverse flash gives no exposure"), ReverseExposure < .02f);
			Test.TestTrue(TEXT("Visible mixed-view flash gives exposure"), BlendExposure > .15f);
			Test.TestTrue(TEXT("Both stages recorded at gameplay frame rate"), ReverseSamples > 4 && BlendSamples > 3);
			Test.TestEqual(TEXT("Camera and authoritative rays agree on every sampled frame"), DifferentRays, 0);
			Test.TestTrue(TEXT("Camera and authority use the same blend progression"), MaxError < 2.);
			Owner->DoADSEnd();
			Test.TestTrue(TEXT("Manual ADS exit leaves the shoulder camera active"), Owner->GetFollowCamera()->IsActive());
			if (Viewer == 1) return true;
			++Viewer;
			ReverseSamples = BlendSamples = DifferentRays = 0;
			ReverseExposure = BlendExposure = 0.f;
			MaxError = 0.;
			bReverseFlashed = bBlendFlashed = false;
			Step = 1;
			return false;
		}
		}
		Stamp = Now;
		++Step;
		return false;
	}

private:
	bool Fail(const FString& Reason) { Test.AddError(Reason); return true; }
	FAutomationTestBase& Test;
	FString PreviousURL;
	FVector Blast = FVector::ZeroVector;
	double Started = FPlatformTime::Seconds(), Stamp = 0., MaxError = 0.;
	int32 Step = 0, Viewer = 0, ReverseSamples = 0, BlendSamples = 0, DifferentRays = 0;
	float ReverseExposure = 0.f, BlendExposure = 0.f;
	bool bReverseFlashed = false, bBlendFlashed = false;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(TTPSCPPFlashWallViewTest, "TPSCPP.PIE.FlashWallView",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool TTPSCPPFlashWallViewTest::RunTest(const FString&)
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
	ADD_LATENT_AUTOMATION_COMMAND(FCheckFlashWallView(*this, PreviousURL));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
#endif
