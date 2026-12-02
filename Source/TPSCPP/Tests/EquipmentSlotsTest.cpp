#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Editor.h"
#include "InputKeyEventArgs.h"
#include "EngineUtils.h"
#include "GameFramework/SpringArmComponent.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Tests/AutomationEditorCommon.h"
#include "Kismet/GameplayStatics.h"
#include "Character/TPSCPPCharacter.h"
#include "PlayerController/TPSCPPPlayerController.h"
#include "PlayerState/TPSCPPPlayerState.h"
#include "Weapon/HandGrenade.h"

namespace
{
class FCheckEquipment : public IAutomationLatentCommand
{
public:
	FCheckEquipment(FAutomationTestBase& InTest, FString InURL) : Test(InTest), PreviousURL(MoveTemp(InURL)) {}
	~FCheckEquipment() { GEditor->InEditorGameURLOptions = PreviousURL; }
	bool Update() override
	{
		if (FPlatformTime::Seconds() - Started > 85)
		{
			Test.AddError(FString::Printf(TEXT("Equipment timeout at step %d"), Step));
			return true;
		}
		ATPSCPPPlayerController* Server = nullptr;
		ATPSCPPPlayerController* Client = nullptr;
		for (const auto& Context : GEngine->GetWorldContexts())
		{
			auto* World = Context.World();
			if (!World || World->WorldType != EWorldType::PIE) continue;
			auto* PC = Cast<ATPSCPPPlayerController>(World->GetFirstPlayerController());
			if (World->GetNetMode() == NM_ListenServer) Server = PC;
			if (World->GetNetMode() == NM_Client) Client = PC;
		}
		if (!Server || !Client || !Server->PlayerState || !Client->PlayerState) return false;
		auto* World = Server->GetWorld();
		const double Now = World->GetTimeSeconds();
		if (Now - Stamp < .16) return false;
		auto* Host = Cast<ATPSCPPCharacter>(Server->GetPawn());
		auto* Guest = Cast<ATPSCPPCharacter>(Client->GetPawn());
		if (Step && (!Host || !Guest)) return false;
		auto* Gear = Guest ? Guest->GetCombat() : nullptr;
		auto* Gun = Gear ? Gear->GetEquippedWeapon() : nullptr;
		auto* PS = Client->GetPlayerState<ATPSCPPPlayerState>();
		auto* HPS = Server->GetPlayerState<ATPSCPPPlayerState>();
		if (Step && (!PS || !HPS)) return false;
		const auto* Rules = GetDefault<URoomRules>();
		auto Key = [&](FKey Which, EInputEvent Event = IE_Pressed) {
			Client->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0),
				Which, Event, Event == IE_Pressed ? 1.f : 0.f, false, FPlatformTime::Cycles64()));
		};
		switch (Step)
		{
		case 0:
			Server->SubmitRoomReady(true, {});
			Client->SubmitRoomReady(true, {});
			break;
		case 1:
			if (!Gun || !Host->GetCombat()->GetEquippedWeapon() || PS->ThrowableRemaining != 1) return false;
			// Isolate the listener from the client's first thrown grenade regardless of random spawn points.
			Host->GetCharacterMovement()->DisableMovement();
			Host->SetActorLocation(Guest->GetActorLocation() + FVector(0, 0, 1400));
			FirstGun = Gun;
			InitialAmmo = Gun->Ammo;
			Key(EKeys::Two);
			break;
		case 2:
			if (!Gun || Gun->GetWeaponData().AmmoType != EAmmoType::Pistol) return false;
			Key(EKeys::Two, IE_Released);
			Gear->SelectSecondary();
			Key(EKeys::MouseScrollUp);
			break;
		case 3:
			if (Gun != FirstGun.Get()) return false;
			Key(EKeys::MouseScrollUp, IE_Released);
			if (!ShoulderStarted)
			{
				int32 I = 0;
				for (auto* Pawn : {Guest, Host})
				{
					RestFOV[I] = Pawn->GetFollowCamera()->FieldOfView;
					RestArm[I] = Pawn->GetCameraBoom()->TargetArmLength;
					RestOffset[I] = Pawn->GetCameraBoom()->SocketOffset;
					RestSpeed[I++] = Pawn->GetCharacterMovement()->MaxWalkSpeed;
				}
				Key(EKeys::RightMouseButton);
				Host->DoShoulderAimStart();
				ShoulderStarted = true;
				Stamp = Now;
				return false;
			}
			if (Now - Stamp < .75) return false;
			if (Guest->GetAimState() != EAimState::Shoulder || Host->GetAimState() != EAimState::Shoulder ||
				FMath::IsNearlyEqual(Guest->GetCameraBoom()->TargetArmLength, RestArm[0]) ||
				FMath::IsNearlyEqual(Host->GetCameraBoom()->TargetArmLength, RestArm[1]))
				return Failed(TEXT("Both cameras must enter shoulder before selecting slot 3"));
			Key(EKeys::Three);
			Host->GetCombat()->SelectThrowable();
			break;
		case 4: {
			if (!Gear->GetHeldGrenade() || Gun) return false;
			if (Now - Stamp < 1.) return false;
			int32 CameraIndex = 0;
			for (auto* Pawn : {Guest, Host})
			{
				const int32 I = CameraIndex++;
				if (Pawn->GetAimState() != EAimState::Hipfire || !FMath::IsNearlyEqual(Pawn->GetCameraBoom()->TargetArmLength, RestArm[I], .1f) ||
					!Pawn->GetCameraBoom()->SocketOffset.Equals(RestOffset[I], .1f) ||
					!FMath::IsNearlyEqual(Pawn->GetFollowCamera()->FieldOfView, RestFOV[I], .1f) ||
					!FMath::IsNearlyEqual(Pawn->GetCharacterMovement()->MaxWalkSpeed, RestSpeed[I], .1f))
					return Failed(*FString::Printf(TEXT("%s after slot 3: aim %d, arm %.1f -> %.1f, offset %s -> %s, speed %.1f -> %.1f"),
						I == 0 ? TEXT("Guest") : TEXT("Host"), int32(Pawn->GetAimState()), RestArm[I], Pawn->GetCameraBoom()->TargetArmLength,
						*RestOffset[I].ToString(), *Pawn->GetCameraBoom()->SocketOffset.ToString(), RestSpeed[I], Pawn->GetCharacterMovement()->MaxWalkSpeed));
			}
			Key(EKeys::RightMouseButton, IE_Released);
			Host->GetCombat()->SelectPrimary();
			Test.TestEqual(TEXT("Selection alone preserves quantity"), PS->ThrowableRemaining, 1);
			Key(EKeys::Three, IE_Released);
			Key(EKeys::MouseScrollDown);
			break;
		}
		case 5:
			if (Gear->GetHeldGrenade() || Gun != FirstGun.Get()) return false;
			Key(EKeys::MouseScrollDown, IE_Released);
			Key(EKeys::Three);
			Key(EKeys::LeftMouseButton);
			break;
		case 6:
			if (!Gear->GetHeldGrenade() || !Gear->GetHeldGrenade()->IsArmed() || PS->ThrowableRemaining != 0) return false;
			for (TActorIterator<AHandGrenade> It(World); It; ++It)
				if (It->IsArmed()) Live = *It;
			if (!Live.IsValid()) return false;
			Deadline = Now + Live->RemainingSeconds();
			Gear->SelectSecondary();
			break;
		case 7:
			if (Now - Stamp < 1.) return false;
			Test.TestTrue(TEXT("Switch while cooking keeps grenade"), Gear->GetHeldGrenade() && !Gun);
			Key(EKeys::Three, IE_Released);
			Key(EKeys::LeftMouseButton, IE_Released);
			break;
		case 8:
			if (!Live.IsValid() || Live->GetAttachParentActor() || Gun != FirstGun.Get()) return false;
			Test.TestTrue(TEXT("Release preserves original fuse"), FMath::Abs(Now + Live->RemainingSeconds() - Deadline) < .08);
			Test.TestEqual(TEXT("Drawing grenade and firing the same frame did not shoot the rifle"), Gun->Ammo, InitialAmmo);
			ReleasePosition = Live->GetActorLocation();
			break;
		case 9:
			if (!Live.IsValid()) return Failed(TEXT("Thrown grenade disappeared early"));
			Test.TestTrue(TEXT("Projectile travels after release"), FVector::Dist(ReleasePosition, Live->GetActorLocation()) > 2.f);
			Gear->SelectThrowable();
			break;
		case 10:
			if (Live.IsValid()) return false;
			Test.TestTrue(TEXT("Explosion uses original deadline"), FMath::Abs(Now - Deadline) < .35);
			Test.TestNull(TEXT("Empty grenade slot"), Gear->GetHeldGrenade());
			ScoreBeforeCook = HPS->GetScore();
			Host->GetCombat()->SelectThrowable();
			Host->DoFirePressed();
			if (!Host->GetCombat()->GetHeldGrenade() || !Host->GetCombat()->GetHeldGrenade()->IsArmed())
				return Failed(TEXT("Live listener could not arm its own grenade after client throw"));
			break;
		case 11:
			if (!Host->GetCombat()->GetHeldGrenade() || HPS->ThrowableRemaining != 0) return false;
			HoldDeadline = Now + Host->GetCombat()->GetHeldGrenade()->RemainingSeconds();
			break;
		case 12:
			if (!Host->IsEliminated()) return false;
			Test.TestTrue(TEXT("In-hand explosion follows fuse"), FMath::Abs(Now - HoldDeadline) < .35);
			Test.TestTrue(TEXT("Self elimination does not award a kill"), HPS->GetScore() == ScoreBeforeCook);
			break;
		case 13:
			if (Host->IsEliminated() || !Host->GetCombat()->GetEquippedWeapon() || HPS->ThrowableRemaining != 1) return false;
			Host->GetCombat()->SelectSecondary();
			{
				auto* Pistol = Host->GetCombat()->GetEquippedWeapon();
				Test.TestTrue(TEXT("Host selected pistol"), Pistol && Pistol->GetWeaponData().AmmoType == EAmmoType::Pistol);
				auto* Replacement = World->SpawnActor<AWeapon>(Rules->Primaries[2].Weapon.LoadSynchronous(), Host->GetActorLocation(), FRotator::ZeroRotator);
				if (!Replacement) return Failed(TEXT("No replacement shotgun"));
				Host->GetCombat()->SetOverlappingWeapon(Replacement);
				Host->DoEquip();
				Test.TestTrue(TEXT("Pickup preserves held pistol"), Pistol == Host->GetCombat()->GetEquippedWeapon());
				Host->GetCombat()->SelectPrimary();
				Test.TestTrue(TEXT("Pickup replaced primary slot"), Replacement == Host->GetCombat()->GetEquippedWeapon());
				Host->GetCombat()->SelectThrowable();
				Host->DoFirePressed();
				Live = Host->GetCombat()->GetHeldGrenade();
				if (!Live.IsValid()) return Failed(TEXT("Respawn grenade unavailable"));
				UGameplayStatics::ApplyDamage(Host, 10000.f, Server, Host, nullptr);
				Test.TestNull(TEXT("Elimination drops live grenade"), Live->GetAttachParentActor());
			}
			break;
		case 14:
			if (Live.IsValid() || Host->IsEliminated() || HPS->ThrowableRemaining != 1) return false;
			Host->GetCombat()->SelectThrowable();
			Host->DoFirePressed();
			Live = Host->GetCombat()->GetHeldGrenade();
			Host->DoFireReleased();
			if (!Live.IsValid()) return Failed(TEXT("Quick tap did not arm grenade"));
			Test.TestTrue(TEXT("Quick tap throws with almost the entire fuse"), !Live->GetAttachParentActor() && Live->RemainingSeconds() > 3.9f);
			Test.AddInfo(TEXT("Equipment: direct slots, wheel return, pickup, cook/release, in-hand death, live drop and respawn verified."));
			return true;
		}
		Stamp = Now;
		++Step;
		return false;
	}
private:
	bool Failed(const TCHAR* Why) { Test.AddError(Why); return true; }
	FAutomationTestBase& Test;
	FString PreviousURL;
	int32 Step = 0, InitialAmmo = 0;
	double Stamp = 0, Deadline = 0, HoldDeadline = 0, Started = FPlatformTime::Seconds();
	FVector ReleasePosition;
	bool ShoulderStarted = false;
	float RestArm[2]{}, RestSpeed[2]{}, RestFOV[2]{};
	FVector RestOffset[2]{};
	float ScoreBeforeCook = 0;
	TWeakObjectPtr<AWeapon> FirstGun;
	TWeakObjectPtr<AHandGrenade> Live;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(TEquipmentSlotsTest, "TPSCPP.PIE.EquipmentSlots",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool TEquipmentSlotsTest::RunTest(const FString& Parameters)
{
	auto* Settings = DuplicateObject<ULevelEditorPlaySettings>(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage());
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
	ADD_LATENT_AUTOMATION_COMMAND(FCheckEquipment(*this, Previous));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
#endif
