#include "Flow/RoomPortrait.h"
#include "Camera/CameraComponent.h"
#include "Character/TPSCPPCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/DataTable.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Animation/AnimSequence.h"

void ARoomPortrait::SetStage(bool Menu, const FRoomLoadout &Loadout)
{
	const auto *Rules = GetDefault<URoomRules>();
	if (!Rules->Accepts(Loadout))
		return;
	const FVector Origin = Menu ? FVector(0, 0, 120) : FVector(0, 0, 25000);
	if (!bBuilt)
	{
		bBuilt = true;
		const FVector Eye = Origin + FVector(525, Menu ? -145 : -25, 125);
		const FVector Focus = Origin + FVector(0, Menu ? 80 : 0, 91);
		SetActorLocationAndRotation(Eye, (Focus - Eye).Rotation());
		GetCameraComponent()->SetFieldOfView(42);
		auto *Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		auto *Material =
		    LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		auto Slab = [&](FVector Offset, FVector Size, FLinearColor Color) {
			auto *Part = NewObject<UStaticMeshComponent>(this);
			Part->SetStaticMesh(Cube);
			Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Part->RegisterComponent();
			AddInstanceComponent(Part);
			Part->SetWorldLocation(Origin + Offset);
			Part->SetWorldScale3D(Size / 100.);
			auto *Tint = UMaterialInstanceDynamic::Create(Material, Part);
			Tint->SetVectorParameterValue(TEXT("Color"), Color);
			Part->SetMaterial(0, Tint);
		};
		if (Menu)
		{
			Slab({0, 0, -12}, {1200, 1800, 24}, {.34f, .39f, .44f});
			for (int32 I = 0; I < 6; ++I)
				Slab({-380., -650. + I * 220, 105. + I * 12}, {130, 170, 210. + I * 24}, {.36f, .43f, .48f});
			Slab({-300, -180, 84}, {22, 500, 12}, {.04f, .29f, .33f});
		}
		else
		{
			Slab({0, 0, -10}, {1400, 2300, 20}, {.12f, .16f, .19f});
			Slab({-220, 0, 150}, {20, 1600, 300}, {.06f, .10f, .14f});
			for (int32 I = -4; I <= 4; ++I)
				Slab({-204., I * 110., 145}, {10, 4, 270}, {.28f, .46f, .50f});
			Slab({0, 0, -1}, {210, 230, 4}, {.22f, .26f, .28f});
		}
		for (int32 I = 0; I < 2; ++I)
		{
			auto *Lamp = NewObject<UPointLightComponent>(this);
			Lamp->RegisterComponent();
			AddInstanceComponent(Lamp);
			Lamp->SetWorldLocation(Origin + (I ? FVector(-50, 130, 195) : FVector(140, -80, 200)));
			Lamp->SetIntensity(I ? 5500 : 9000);
			Lamp->SetAttenuationRadius(850);
			Lamp->SetLightColor(I ? FLinearColor(.68f, .83f, 1.f) : FLinearColor(1.f, .92f, .83f));
		}
	}
	if (CharacterIndex != Loadout.Character)
	{
		if (Model)
			Model->Destroy();
		CharacterIndex = Loadout.Character;
		WeaponIndex = INDEX_NONE;
		auto *Class = Rules->Characters[CharacterIndex].Pawn.LoadSynchronous();
		const FTransform Transform(FRotator(0, Menu ? 2 : 8, 0), Origin + FVector(0, 0, 90));
		Model = GetWorld()->SpawnActorDeferred<ATPSCPPCharacter>(Class, Transform, this, nullptr,
		                                                         ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Model)
			return;
		Model->SetReplicates(false);
		Model->AutoPossessAI = EAutoPossessAI::Disabled;
		Model->SetActorEnableCollision(false);
		Model->FinishSpawning(Transform);
		Model->GetCharacterMovement()->DisableMovement();
		Model->SetActorTickEnabled(false);
		auto *Idle = LoadObject<UAnimSequence>(
		    nullptr, TEXT("/Game/Assets/Lyra_Anim/Locomotion/Rifle/MM_Rifle_Idle_Hipfire.MM_Rifle_Idle_Hipfire"));
		Model->GetMesh()->PlayAnimation(Idle, true);
		Model->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		DisplayGun = NewObject<USkeletalMeshComponent>(Model);
		DisplayGun->SetupAttachment(Model->GetCustomMesh(), Model->GetWeaponGripSocket());
		DisplayGun->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		DisplayGun->RegisterComponent();
	}
	if (DisplayGun && WeaponIndex != Loadout.Primary)
	{
		WeaponIndex = Loadout.Primary;
		auto *Table = LoadObject<UDataTable>(nullptr, TEXT("/Game/Data/DT_Weapons.DT_Weapons"));
		auto *Class = Rules->Primaries[WeaponIndex].Weapon.LoadSynchronous();
		if (!Table || !Class)
			return;
		FString Row = Class->GetName();
		Row.RemoveFromEnd(TEXT("_C"));
		if (const auto *Data = Table->FindRow<FWeaponData>(FName(*Row), TEXT("RoomPreview")))
		{
			DisplayGun->SetSkeletalMeshAsset(Data->WeaponMesh.LoadSynchronous());
			DisplayGun->SetRelativeRotation(Data->WorldGripRotation);
			DisplayGun->SetRelativeLocation(Data->WorldGripRotation.RotateVector(-Data->WorldFit.GripAdjustment));
		}
	}
}

void ARoomPortrait::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Model)
		Model->Destroy();
	Super::EndPlay(Reason);
}
