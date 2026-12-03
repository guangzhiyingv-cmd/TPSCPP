#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerStart.h"
#include "Components/CapsuleComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Tests/AutomationEditorCommon.h"
#include "ImageUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Character/TPSCPPCharacter.h"
#include "HUD/PlayerHUD.h"
#include "PlayerController/TPSCPPPlayerController.h"
#include "PlayerState/TPSCPPPlayerState.h"
#include "Weapon/EffectThrowable.h"
#include "AbilitySystem/TPSCPPHealthSet.h"
#include "GameMode/TPSCPPGameMode.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
float Health(ATPSCPPCharacter *Pawn)
{
	return Pawn->GetAbilitySystemComponent()->GetNumericAttribute(UTPSCPPHealthSet::GetHealthAttribute());
}

// Find an unobstructed, level stretch next to an actual spawn on GameLevel.
bool FindThrowLane(UWorld *World, FVector &Floor, FVector &Forward)
{
	for (TActorIterator<APlayerStart> It(World); It; ++It)
	{
		const FVector Start = It->GetActorLocation();
		FHitResult Base;
		if (!World->LineTraceSingleByObjectType(Base, Start + FVector::UpVector * 80, Start - FVector::UpVector * 400,
		                                        ECC_WorldStatic))
			continue;
		for (int32 I = 0; I < 12; ++I)
		{
			const FVector Dir = FRotator(0, I * 30.f, 0).Vector();
			bool Clear = true;
			for (int32 Side : {-1, 0, 1})
			{
				const FVector A = Base.ImpactPoint + Dir.RotateAngleAxis(90, FVector::UpVector) * Side * 130;
				const FVector B = A + Dir * 950;
				FHitResult End;
				Clear &= !World->LineTraceTestByObjectType(A + FVector::UpVector * 90, B + FVector::UpVector * 90,
				                                           ECC_WorldStatic) &&
				         World->LineTraceSingleByObjectType(End, B + FVector::UpVector * 120,
				                                            B - FVector::UpVector * 75, ECC_WorldStatic) &&
				         FMath::Abs(End.ImpactPoint.Z - Base.ImpactPoint.Z) < 45;
			}
			if (Clear)
			{
				Floor = Base.ImpactPoint;
				Forward = Dir;
				return true;
			}
		}
	}
	return false;
}

AActor *TestObstacle(UWorld *World, FVector Center, FRotator Rotation, FVector Extent)
{
	auto *Actor = World->SpawnActor<AActor>();
	auto *Box = NewObject<UBoxComponent>(Actor);
	Actor->SetRootComponent(Box);
	Box->InitBoxExtent(Extent);
	Box->SetCollisionProfileName(TEXT("BlockAll"));
	Box->RegisterComponent();
	Actor->SetActorLocationAndRotation(Center, Rotation);
	return Actor;
}

AThrowableField *ProbeField(UWorld *World, EThrowableEffect Effect, FVector Point)
{
	const FTransform At(Point);
	auto *Field = World->SpawnActorDeferred<AThrowableField>(AThrowableField::StaticClass(), At);
	Field->InitializeField(Effect, nullptr, Point);
	Field->FinishSpawning(At);
	return Field;
}

class FExerciseThrowable : public IAutomationLatentCommand
{
  public:
	FExerciseThrowable(FAutomationTestBase &InTest, int32 Slot, FString Previous)
	    : Test(InTest), Item(Slot), PreviousURL(MoveTemp(Previous))
	{
		FParse::Value(FCommandLine::Get(), TEXT("ThrowableCaptureDir="), CaptureDir);
	}
	~FExerciseThrowable()
	{
		GEditor->InEditorGameURLOptions = PreviousURL;
	}

	bool Update() override
	{
		if (FPlatformTime::Seconds() - Started > 160)
			return Fail(FString::Printf(TEXT("Slot %d thrower %d timed out at step %d"), Item, Turn, Step));
		ATPSCPPPlayerController *Local[2]{};
		for (const auto &Context : GEngine->GetWorldContexts())
		{
			UWorld *World = Context.World();
			if (!World || World->WorldType != EWorldType::PIE)
				continue;
			auto *PC = Cast<ATPSCPPPlayerController>(World->GetFirstPlayerController());
			if (World->GetNetMode() == NM_ListenServer)
				Local[0] = PC;
			if (World->GetNetMode() == NM_Client)
				Local[1] = PC;
		}
		if (!Local[0] || !Local[1] || !Local[0]->PlayerState || !Local[1]->PlayerState)
			return false;
		UWorld *World = Local[0]->GetWorld();
		const double Now = World->GetTimeSeconds();
		if (Step == 0)
		{
			FRoomLoadout Loadout;
			Loadout.Throwable = Item;
			for (auto *PC : Local)
				PC->SubmitRoomReady(true, Loadout);
			++Step;
			return false;
		}
		ATPSCPPCharacter *ServerPawns[2] = {Cast<ATPSCPPCharacter>(Local[0]->GetPawn()), nullptr};
		for (auto It = World->GetPlayerControllerIterator(); It; ++It)
			if (It->Get() != Local[0])
				ServerPawns[1] = Cast<ATPSCPPCharacter>(It->Get()->GetPawn());
		auto *Player = Cast<ATPSCPPCharacter>(Local[Turn]->GetPawn());
		if (!ServerPawns[0] || !ServerPawns[1] || !Player)
			return false;
		auto *State = Local[Turn]->GetPlayerState<ATPSCPPPlayerState>();
		auto *Gear = Player->GetCombat();
		auto Place = [&](int32 Who, FVector Ground) {
			auto *Pawn = ServerPawns[Who];
			Pawn->SetActorLocation(Ground + FVector::UpVector *
			                                    (Pawn->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2),
			                       false, nullptr, ETeleportType::TeleportPhysics);
			Pawn->ForceNetUpdate();
		};
		auto Look = [&](int32 Who, FRotator View) {
			Local[Who]->SetControlRotation(View);
			CastChecked<AController>(ServerPawns[Who]->GetController())->SetControlRotation(View);
		};
		const FVector Right = Forward.RotateAngleAxis(90, FVector::UpVector);
		auto *Held = Gear->GetHeldGrenade();
		const auto Kind = Item == 1   ? EThrowableEffect::Smoke
		                  : Item == 2 ? EThrowableEffect::Flash
		                              : EThrowableEffect::Fire;
		AThrowableField *Fields[2]{};
		for (int32 I = 0; I < 2; ++I)
			for (TActorIterator<AThrowableField> It(Local[I]->GetWorld()); It; ++It)
				if (It->GetState().Duration > 0 && It->GetState().Effect == Kind)
					Fields[I] = *It;

		switch (Step)
		{
		case 1:
			if (!State || !Gear->GetEquippedWeapon() || State->ThrowableRemaining != 1)
				return false;
			if (Turn == 0 && !FindThrowLane(World, Floor, Forward))
				return Fail(TEXT("No clear throw lane at a GameLevel spawn"));
			for (int32 I = 0; I < 2; ++I)
			{
				Place(I, Floor + Forward.RotateAngleAxis(90, FVector::UpVector) * (I == 0 ? -90 : 90));
				Look(I, FRotator(0, Forward.Rotation().Yaw, 0));
			}
			break;
		case 2:
			if (Now - Stamp < .8)
				return false;
			Gear->SelectThrowable();
			break;
		case 3:
			if (!Held)
				return false;
			if (Held->GetClass() != (Item == 1   ? ASmokeGrenade::StaticClass()
			                         : Item == 2 ? AFlashGrenade::StaticClass()
			                                     : AFireBottle::StaticClass()))
				return Fail(TEXT("Loadout issued wrong throwable class"));
			Look(Turn, FRotator(Item == 2 ? 0 : Item == 1 && Turn == 1 ? 88 : -24, Forward.Rotation().Yaw, 0));
			Player->DoFirePressed();
			break;
		case 4:
			if (!Held || !Held->IsArmed() || State->ThrowableRemaining != 0)
				return false;
			if (Held->HasFuse() != (Item == 2))
				return Fail(TEXT("Incorrect held fuse"));
			if (Now - Stamp < (Item == 2 ? 1.67 : 1.45))
				return false;
			Capture(Local[Turn], Turn, TEXT("held"));
			Player->DoFireReleased();
			break;
		case 5:
			if (!Fields[0] || !Fields[1])
				return false;
			if (Item == 1 && (!Fields[0]->GetAttachParentActor() || !Fields[1]->GetAttachParentActor()))
				return false;
			for (int32 I = 0; I < 2; ++I)
			{
				TInlineComponentArray<UStaticMeshComponent *> Meshes(Fields[I]);
				if (!Meshes.Num() || !Meshes[0]->GetMaterial(0))
					return Fail(TEXT("Missing local effect material or cue"));
				Test.TestTrue(TEXT("Volume has no query or physics collision"),
				              Meshes[0]->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
				if (Item == 2)
				{
					auto *HUD = Cast<APlayerHUD>(Local[I]->GetHUD());
					const float Intensity = HUD ? HUD->GetFlashIntensity() : 0.f;
					Test.AddInfo(
					    FString::Printf(TEXT("Flash thrower=%d viewer=%d peak sample=%.3f"), Turn, I, Intensity));
					Test.TestTrue(TEXT("Each exposed viewer receives a flash"), Intensity > .035f);
					Capture(Local[I], I, TEXT("flash"));
					Look(I, FRotator(0, Forward.Rotation().Yaw + 28, 0));
				}
				else
					Look(I, (Fields[I]->GetActorLocation() + FVector::UpVector * (Item == 1 ? 105 : 25) -
					         Local[I]->PlayerCameraManager->GetCameraLocation())
					            .Rotation());
			}
			Test.TestTrue(TEXT("Same field epoch on both peers"),
			              FMath::Abs(Fields[0]->GetState().Start - Fields[1]->GetState().Start) < .001);
			if (Item == 1)
			{
				for (auto *Field : Fields)
					Test.TestTrue(
					    TEXT("Cloud follows local canister"),
					    Field->GetActorLocation().Equals(Field->GetAttachParentActor()->GetActorLocation(), 2));
				EmissionHeight = Fields[0]->GetActorLocation().Z - Floor.Z;
				if (Turn == 1)
					Test.TestTrue(TEXT("High throw activates in the air"), EmissionHeight > 250);
			}
			else
				Test.TestTrue(TEXT("Same effect location"),
				              Fields[0]->GetActorLocation().Equals(Fields[1]->GetActorLocation(), 2));
			if (Item == 3)
			{
				if (Fields[0]->GetState().Ground.IsEmpty())
					return Fail(TEXT("Impact produced no reachable ground"));
				Ground = Fields[0]->GetState().Ground[0].Center;
				Before = Health(ServerPawns[1 - Turn]);
				Place(1 - Turn, Ground);
			}
			break;
		case 6:
			if (!Gear->GetEquippedWeapon() || Held || State->ThrowableRemaining != 0)
				return false;
			if (Item == 1 && Turn == 1 && Fields[0])
			{
				for (int32 I = 0; I < 2; ++I)
					Look(I, (Fields[0]->GetActorLocation() + FVector::UpVector * 105 -
					         Local[I]->PlayerCameraManager->GetCameraLocation())
					            .Rotation());
			}
			if (Now - Stamp < (Item == 1 ? (Turn == 1 ? 5. : 3.) : .85))
				return false;
			for (int32 I = 0; I < 2; ++I)
				Capture(Local[I], I, TEXT("active"));
			if (Item == 1)
			{
				if (!Fields[0])
					return Fail(TEXT("Smoke ended early"));
				if (Turn == 1)
				{
					const float SettledHeight = Fields[0]->GetActorLocation().Z - Floor.Z;
					Test.AddInfo(FString::Printf(TEXT("Airborne smoke source height %.0f -> %.0f cm"), EmissionHeight,
					                             SettledHeight));
					Test.TestTrue(TEXT("Airborne emitter comes down with canister"),
					              SettledHeight < EmissionHeight - 150);
				}
				Place(1 - Turn, Fields[0]->GetActorLocation());
			}
			if (Item == 3)
			{
				After = Health(ServerPawns[1 - Turn]);
				Test.AddInfo(FString::Printf(TEXT("Fire thrower=%d exposed health %.1f -> %.1f"), Turn, Before, After));
				Test.TestTrue(TEXT("Fire damages opponent in contact"), After < Before - 5);
				Test.TestFalse(TEXT("Floor below stays safe"), Fields[0]->CoversFeet(Ground - FVector::UpVector * 150));
				Place(1 - Turn, Floor - Forward * 70 + Right * (Turn == 0 ? 90 : -90));
				SelfBefore = Health(ServerPawns[Turn]);
				Place(Turn, Ground);
			}
			break;
		case 7:
			if (Now - Stamp < .55)
				return false;
			if (Item == 1)
			{
				Capture(Local[1 - Turn], 1 - Turn, TEXT("inside"));
				FVector Beyond = Fields[0]->GetActorLocation() + Forward * 240;
				Beyond.Z = Floor.Z;
				Place(1 - Turn, Beyond);
				Before = Health(ServerPawns[1 - Turn]);
			}
			if (Item == 3)
			{
				Test.TestTrue(TEXT("Leaving fire stops damage"),
				              FMath::IsNearlyEqual(Health(ServerPawns[1 - Turn]), After, .1f));
				Test.TestTrue(TEXT("Thrower can be burned by their own fire"),
				              Health(ServerPawns[Turn]) < SelfBefore - 4);
				Place(Turn, Floor - Forward * 60 + Right * (Turn == 0 ? -90 : 90));
			}
			break;
		case 8:
			if (Item == 1 && !bShot)
			{
				if (Now - Stamp < .4)
					return false;
				ServerPawns[Turn]->GetCombat()->GetEquippedWeapon()->Fire(true,
				                                                          ServerPawns[1 - Turn]->GetActorLocation());
				bShot = true;
				return false;
			}
			if (Item == 1 && Fields[0] && Now - Fields[0]->GetState().Start > 12 && !bCapturedFade)
			{
				Capture(Local[Turn], Turn, TEXT("fade"));
				bCapturedFade = true;
			}
			if (Fields[0] || Fields[1])
				return false;
			if (Item == 1)
			{
				Test.AddInfo(FString::Printf(TEXT("Rifle through smoke: thrower %d opponent %.1f -> %.1f"), Turn,
				                             Before, Health(ServerPawns[1 - Turn])));
				Test.TestTrue(TEXT("Rifle round hits opponent through smoke"), Health(ServerPawns[1 - Turn]) < Before);
			}
			for (auto *PC : Local)
			{
				auto *HUD = Cast<APlayerHUD>(PC->GetHUD());
				if (HUD && HUD->GetFlashIntensity() > 0)
					return false;
			}
			if (Turn == 1)
			{
				if (Item == 1)
					return true;
				for (int32 I = 0; I < 2; ++I)
				{
					Place(I, Floor + Right * (I == 0 ? -110 : 110));
					Look(I, FRotator(0, Forward.Rotation().Yaw + (I == 1 ? 180.f : 0.f), 0));
				}
				break;
			}
			bShot = false;
			bCapturedFade = false;
			++Turn;
			Step = 1;
			return false;
		case 9:
			if (Now - Stamp < .5)
				return false;
			if (Item == 2)
			{
				ProbeField(World, Kind, Floor + Forward * 420 + FVector::UpVector * 120);
			}
			else
			{
				const FVector Base = Floor + Forward * 400;
				TestObstacle(World, Base + Forward * 55 + FVector::UpVector * 90, Forward.Rotation(),
				             FVector(5, 240, 90));
				TestObstacle(World, Base - Right * 100 + FVector::UpVector * 14, Forward.Rotation(),
				             FVector(55, 45, 14));
				auto *Field = ProbeField(World, Kind, Base + FVector::UpVector * 4);
				Test.TestTrue(TEXT("Contact side burns"), Field->CoversFeet(Base));
				Test.TestFalse(TEXT("Opposite side of solid wall is safe"), Field->CoversFeet(Base + Forward * 74));
				Ground = Base - Right * 95 + FVector::UpVector * 28;
				Before = Health(ServerPawns[Turn]);
				Place(Turn, Ground);
			}
			break;
		case 10:
			if (Now - Stamp < (Item == 2 ? .15 : .85))
				return false;
			if (Item == 2)
			{
				const float Front = CastChecked<APlayerHUD>(Local[0]->GetHUD())->GetFlashIntensity();
				const float Back = CastChecked<APlayerHUD>(Local[1]->GetHUD())->GetFlashIntensity();
				Test.AddInfo(FString::Printf(TEXT("Equal-range flash front %.3f, back %.3f"), Front, Back));
				Test.TestTrue(TEXT("Facing away attenuates flash"), Front > .65f && Back > 0 && Back < Front * .35f);
				for (int32 I = 0; I < 2; ++I)
					Capture(Local[I], I, TEXT("facing"));
			}
			else
			{
				Test.TestTrue(TEXT("Fire reaches walkable step"), Fields[0] && Fields[0]->CoversFeet(Ground));
				Test.TestTrue(TEXT("Player standing on step takes fire damage"),
				              Health(ServerPawns[Turn]) < Before - 5);
				return true;
			}
			break;
		case 11:
			if (Now - Stamp < 3.3)
				return false;
			Look(1, Forward.Rotation());
			// Block the guest's ray only. The listener is the simultaneous positive control.
			TestObstacle(World, Floor + Forward * 140 + Right * 80 + FVector::UpVector * 115, Forward.Rotation(),
			             FVector(6, 49, 115));
			ProbeField(World, Kind, Floor + Forward * 420 + FVector::UpVector * 120);
			break;
		case 12:
			if (Now - Stamp < .18)
				return false;
			{
				const float Clear = CastChecked<APlayerHUD>(Local[0]->GetHUD())->GetFlashIntensity();
				const float Blocked = CastChecked<APlayerHUD>(Local[1]->GetHUD())->GetFlashIntensity();
				Test.AddInfo(FString::Printf(TEXT("Flash visibility clear %.3f, behind wall %.3f"), Clear, Blocked));
				Test.TestTrue(TEXT("Wall protects only the occluded viewer"), Clear > .6f && Blocked == 0.f);
			}
			return true;
		}
		Stamp = Now;
		++Step;
		return false;
	}

  private:
	void Capture(ATPSCPPPlayerController *PC, int32 Viewer, const TCHAR *Phase)
	{
		if (CaptureDir.IsEmpty())
			return;
		auto *Viewport = PC->GetLocalPlayer()->ViewportClient->Viewport;
		TArray<FColor> Pixels;
		if (!Viewport || !Viewport->ReadPixels(Pixels) || Pixels.IsEmpty())
		{
			Test.AddError(TEXT("Viewport capture failed"));
			return;
		}
		const FIntPoint Size = Viewport->GetSizeXY();
		for (auto &Pixel : Pixels)
			Pixel.A = 255;
		TArray64<uint8> Bytes;
		FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, Bytes);
		const FString Path =
		    CaptureDir / FString::Printf(TEXT("slot%d_toss%d_view%d_%s.png"), Item, Turn, Viewer, Phase);
		if (!FFileHelper::SaveArrayToFile(Bytes, *Path))
			Test.AddError(TEXT("Cannot save viewport capture"));
	}
	bool Fail(const FString &Why)
	{
		Test.AddError(Why);
		return true;
	}
	FAutomationTestBase &Test;
	int32 Item;
	FString PreviousURL, CaptureDir;
	int32 Step = 0, Turn = 0;
	double Started = FPlatformTime::Seconds(), Stamp = 0;
	FVector Floor = FVector::ZeroVector, Forward = FVector::ForwardVector, Ground = FVector::ZeroVector;
	float Before = 0, After = 0, SelfBefore = 0, EmissionHeight = 0;
	bool bCapturedFade = false;
	bool bShot = false;
};

// Confirm that a death-screen selection replaces the spent ability on the next pawn.
class FCheckDeathReequip : public IAutomationLatentCommand
{
  public:
	FCheckDeathReequip(FAutomationTestBase &InTest, int32 Slot) : Test(InTest), NewSlot(Slot % 3 + 1)
	{
	}
	bool Update() override
	{
		if (!Started)
			Started = FPlatformTime::Seconds();
		if (FPlatformTime::Seconds() - Started > 18)
		{
			Test.AddError(FString::Printf(TEXT("Death loadout timeout at step %d"), Step));
			return true;
		}
		UWorld *Host = nullptr;
		ATPSCPPPlayerController *Guest = nullptr;
		for (const auto &Context : GEngine->GetWorldContexts())
		{
			auto *World = Context.World();
			if (!World || World->WorldType != EWorldType::PIE)
				continue;
			if (World->GetNetMode() == NM_ListenServer)
				Host = World;
			if (World->GetNetMode() == NM_Client)
				Guest = Cast<ATPSCPPPlayerController>(World->GetFirstPlayerController());
		}
		if (!Host || !Guest)
			return false;
		auto *State = Guest->GetPlayerState<ATPSCPPPlayerState>();
		auto *Pawn = Cast<ATPSCPPCharacter>(Guest->GetPawn());
		if (!State || !Pawn)
			return false;
		FRoomLoadout Loadout = State->Loadout;
		Loadout.Throwable = NewSlot;
		switch (Step)
		{
		case 0:
			for (auto It = Host->GetPlayerControllerIterator(); It; ++It)
				if (!It->Get()->IsLocalController() && It->Get()->GetPawn())
					UGameplayStatics::ApplyDamage(It->Get()->GetPawn(), 10000.f, Host->GetFirstPlayerController(),
					                              nullptr, nullptr);
			break;
		case 1:
			if (!Pawn->IsEliminated() || State->RespawnAt <= 0)
				return false;
			Guest->EditRoomLoadout(true, Loadout);
			break;
		case 2:
			if (!State->bEditingLoadout)
				return false;
			Guest->EditRoomLoadout(false, Loadout);
			break;
		case 3:
			if (Pawn->IsEliminated() || State->Loadout.Throwable != NewSlot || State->ThrowableRemaining != 1 ||
			    !Pawn->GetCombat()->GetEquippedWeapon())
				return false;
			Pawn->GetCombat()->SelectThrowable();
			break;
		case 4:
			if (const auto *Item = Pawn->GetCombat()->GetHeldGrenade())
			{
				auto *Expected = NewSlot == 1   ? ASmokeGrenade::StaticClass()
				                 : NewSlot == 2 ? AFlashGrenade::StaticClass()
				                                : AFireBottle::StaticClass();
				Test.TestTrue(TEXT("Respawn gives the new death-screen selection"), Item->GetClass() == Expected);
				return true;
			}
			return false;
		}
		++Step;
		return false;
	}

  private:
	FAutomationTestBase &Test;
	int32 Step = 0, NewSlot;
	double Started = 0.;
};

class FCheckLateArrival : public IAutomationLatentCommand
{
  public:
	explicit FCheckLateArrival(FAutomationTestBase &InTest) : Test(InTest)
	{
	}
	bool Update() override
	{
		if (Started == 0.)
			Started = FPlatformTime::Seconds();
		if (FPlatformTime::Seconds() - Started > 40)
		{
			Test.AddError(TEXT("Late join or round cleanup timed out"));
			return true;
		}
		UWorld *Host = nullptr;
		UWorld *NewClient = nullptr;
		for (const auto &Context : GEngine->GetWorldContexts())
		{
			auto *World = Context.World();
			if (!World || World->WorldType != EWorldType::PIE)
				continue;
			if (World->GetNetMode() == NM_ListenServer)
				Host = World;
			if (World->GetNetMode() == NM_Client)
			{
				if (!FirstClient.IsValid())
					FirstClient = World;
				else if (FirstClient.Get() != World)
					NewClient = World;
			}
		}
		if (!Host || !FirstClient.IsValid())
			return false;
		const double Now = Host->GetTimeSeconds();
		if (Step == 0)
		{
			FVector Floor, Dir;
			if (!FindThrowLane(Host, Floor, Dir))
			{
				Test.AddError(TEXT("Missing ground for late arrival"));
				return true;
			}
			Epoch = Now;
			ProbeField(Host, EThrowableEffect::Smoke, Floor + Dir * 250 + FVector::UpVector * 5);
			ProbeField(Host, EThrowableEffect::Fire, Floor + Dir * 450 + FVector::UpVector * 5);
			++Step;
		}
		else if (Step == 1 && Now - Epoch >= 1.1)
		{
			GEditor->RequestLateJoin();
			++Step;
		}
		else if (Step == 2 && NewClient)
		{
			int32 Count = 0;
			for (TActorIterator<AThrowableField> It(NewClient); It; ++It)
			{
				TInlineComponentArray<UStaticMeshComponent *> Meshes(*It);
				if (Meshes.IsEmpty())
					continue;
				auto *MID = Cast<UMaterialInstanceDynamic>(Meshes[0]->GetMaterial(0));
				if (!MID)
					continue;
				const double VisualAge = NewClient->GetTimeSeconds() - MID->K2_GetScalarParameterValue(TEXT("Start"));
				const double Age = Now - It->GetState().Start;
				Test.AddInfo(FString::Printf(TEXT("Late join field %d server age %.2f, material age %.2f"),
				                             int32(It->GetState().Effect), Age, VisualAge));
				Test.TestTrue(TEXT("Late viewer sees current field phase"), FMath::Abs(VisualAge - Age) < .55);
				++Count;
			}
			if (Count == 2)
			{
				auto *PC = Cast<ATPSCPPPlayerController>(NewClient->GetFirstPlayerController());
				if (!PC || !PC->PlayerState)
					return false;
				PC->SubmitRoomReady(true, {});
				++Step;
			}
		}
		else if (Step == 3 && NewClient)
		{
			const auto *PC = NewClient->GetFirstPlayerController();
			const auto *Pawn = PC ? Cast<ATPSCPPCharacter>(PC->GetPawn()) : nullptr;
			if (!Pawn || !Pawn->GetCombat()->GetEquippedWeapon())
				return false;
			Host->GetAuthGameMode<ATPSCPPGameMode>()->EndMatch();
			++Step;
		}
		else if (Step == 4 && NewClient)
		{
			for (auto *World : {Host, FirstClient.Get(), NewClient})
				if (TActorIterator<AThrowableField>(World))
					return false;
			Test.AddInfo(TEXT("EndMatch removed both active fields on listener and both guests"));
			return true;
		}
		return false;
	}

  private:
	FAutomationTestBase &Test;
	TWeakObjectPtr<UWorld> FirstClient;
	int32 Step = 0;
	double Epoch = 0, Started = 0;
};
} // namespace

IMPLEMENT_COMPLEX_AUTOMATION_TEST(TThrowableEffectsTest, "TPSCPP.PIE.Throwables",
                                  EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
void TThrowableEffectsTest::GetTests(TArray<FString> &Names, TArray<FString> &Commands) const
{
	Names.Append({TEXT("Smoke"), TEXT("Flash"), TEXT("Fire")});
	Commands.Append({TEXT("1"), TEXT("2"), TEXT("3")});
}
bool TThrowableEffectsTest::RunTest(const FString &Parameters)
{
	auto *Settings =
	    DuplicateObject<ULevelEditorPlaySettings>(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage());
	Settings->SetPlayNetMode(PIE_ListenServer);
	Settings->SetPlayNumberOfClients(2);
	Settings->SetRunUnderOneProcess(true);
	FRequestPlaySessionParams Params;
	Params.EditorPlaySettings = Settings;
	if (!GEditor->GetEditorWorldContext().World()->GetMapName().Contains(TEXT("GameLevel")))
		FAutomationEditorCommonUtils::LoadMap(TEXT("/Game/Maps/GameLevel"));
	const FString Previous = GEditor->InEditorGameURLOptions;
	GEditor->InEditorGameURLOptions = TEXT("?Room=Private");
	GEditor->RequestPlaySession(Params);
	ADD_LATENT_AUTOMATION_COMMAND(FExerciseThrowable(*this, FCString::Atoi(*Parameters), Previous));
	ADD_LATENT_AUTOMATION_COMMAND(FCheckDeathReequip(*this, FCString::Atoi(*Parameters)));
	if (Parameters == TEXT("1"))
	{
		ADD_LATENT_AUTOMATION_COMMAND(FCheckLateArrival(*this));
	}
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
#endif
