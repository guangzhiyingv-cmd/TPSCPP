#include "Weapon/AmmoPickup.h"
#include "GameMode/TPSCPPGameMode.h"
#include "Components/CombatComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Weapon/AmmoPickupArt.h"
#include "TPSCPP.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

AAmmoPickup::AAmmoPickup()
{
	bReplicates = true;
	PickupArea = CreateDefaultSubobject<USphereComponent>(TEXT("PickupArea"));
	SetRootComponent(PickupArea);
	PickupArea->InitSphereRadius(120.f);
	PickupArea->SetCollisionObjectType(ECC_WorldDynamic);
	PickupArea->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	PickupArea->SetCollisionResponseToAllChannels(ECR_Ignore);
	PickupArea->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Box = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Box"));
	Box->SetupAttachment(PickupArea);
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// Existing placements use the center of the original 13 cm high box as their origin.
	Box->SetRelativeLocation(FVector(0.f, 0.f, -6.5f));
	static ConstructorHelpers::FObjectFinder<UAmmoPickupArt> Art(TEXT("/Game/Assets/AmmoPickups/DA_AmmoPickupArt.DA_AmmoPickupArt"));
	PickupArt = Art.Object;
}

void AAmmoPickup::BeginPlay()
{
	Super::BeginPlay();
	const auto* Mode = GetWorld()->GetAuthGameMode<ATPSCPPGameMode>();
	if (Mode && Mode->IsRoom() && AmmoType == EAmmoType::Rocket) Destroy();
}

void AAmmoPickup::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyAppearance();
}

void AAmmoPickup::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	ApplyAppearance();
}

void AAmmoPickup::ApplyAppearance()
{
	const FAmmoPickupAppearance* Art = PickupArt ? PickupArt->Appearances.Find(AmmoType) : nullptr;
	Box->SetStaticMesh(Art ? Art->Mesh.Get() : nullptr);
	if (!Art || !Art->Mesh)
	{
		UE_LOG(LogTPSCPP, Warning, TEXT("Incomplete pickup art for %s (%s) in %s"),
			*GetNameSafe(this), *UEnum::GetValueAsString(AmmoType), *GetNameSafe(PickupArt));
	}
}

void AAmmoPickup::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AAmmoPickup, AmmoType);
	DOREPLIFETIME(AAmmoPickup, Quantity);
}

void AAmmoPickup::SetMapQuantity(int32 Amount)
{
	if (Amount == 0 && Quantity > 0)
	{
		bPlacementWasAlwaysRelevant = bAlwaysRelevant;
		bAlwaysRelevant = true;
	}
	else if (Amount > 0 && Quantity == 0) bAlwaysRelevant = bPlacementWasAlwaysRelevant;
	Quantity = Amount;
	SetActorHiddenInGame(Amount == 0);
	PickupArea->SetCollisionEnabled(Amount > 0 ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
	ForceNetUpdate();
}

void AAmmoPickup::Collect(UCombatComponent& Combat)
{
	if (!HasAuthority() || IsActorBeingDestroyed() || !PickupArea->IsOverlappingActor(Combat.GetOwner())) return;
	const int32 Added = Combat.AddReserveAmmo(AmmoType, Quantity);
	if (Added <= 0) return;
	if (auto* Mode = GetWorld()->GetAuthGameMode<ATPSCPPGameMode>(); Mode && Mode->IsRoom() && IsNetStartupActor())
	{
		Mode->RememberAmmoBox(*this);
		SetMapQuantity(Quantity - Added);
		return;
	}
	Quantity -= Added;
	if (Quantity == 0) Destroy();
	else ForceNetUpdate();
}
