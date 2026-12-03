// Copyright Epic Games, Inc. All Rights Reserved.

#include "TPSCPPCharacter.h"
#include "Character/TPSCharacterMovementComponent.h"
#include "Camera/CameraComponent.h"
#include "Animation/FirstPersonSourceAnimInstance.h"
#include "Components/CapsuleComponent.h"
#include "Components/LedgePresentationComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/Controller.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputActionValue.h"
#include "TPSCPP.h"
#include "GameMode/TPSCPPGameMode.h"
#include "PlayerController/TPSCPPPlayerController.h"
#include "Net/UnrealNetwork.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "UObject/UnrealType.h"
#include "UObject/ConstructorHelpers.h"
#include "Damage/DamageZoneMultiplier.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Particles/ParticleSystem.h"
#include "Sound/SoundBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PlayerState/TPSCPPPlayerState.h"
#include "AbilitySystem/TPSCPPAbilitySystemComponent.h"
#include "AbilitySystem/TPSCPPHealthSet.h"
#include "AbilitySystem/TPSCPPGameplayTags.h"
#include "AbilitySystem/Abilities/GA_FireWeapon.h"
#include "GameplayCueManager.h"
#include "AbilitySystem/Abilities/GA_Reload.h"
#include "AbilitySystem/Abilities/GA_Sprint.h"
#include "Animation/TPSCPPAnimInstance.h"
#include "GameplayAbilitySpec.h"
#include "GameplayEffectTypes.h"

ATPSCPPCharacter::ATPSCPPCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UTPSCharacterMovementComponent>(CharacterMovementComponentName))
{
	// Set size for collision capsule
	GetCapsuleComponent()->InitCapsuleSize(42.f, 96.0f);
		
	// Don't rotate when the controller rotates. Let that just affect the camera.
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	// Configure character movement
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.0f, 500.0f, 0.0f);

	// Note: For faster iteration times these variables, and many more, can be tweaked in the Character Blueprint
	// instead of recompiling to adjust them
	GetCharacterMovement()->JumpZVelocity = 500.f;
	GetCharacterMovement()->AirControl = 0.35f;
	GetCharacterMovement()->GetNavAgentPropertiesRef().bCanCrouch = true;
	GetCharacterMovement()->SetCrouchedHalfHeight(65.f);
	GetCharacterMovement()->MaxWalkSpeedCrouched = 150.f;
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	GetCharacterMovement()->MinAnalogWalkSpeed = 20.f;
	GetCharacterMovement()->BrakingDecelerationWalking = 2000.f;
	GetCharacterMovement()->BrakingDecelerationFalling = 1500.0f;

	// Create a camera boom (pulls in towards the player if there is a collision)
	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->AddTickPrerequisiteActor(this);
	static ConstructorHelpers::FObjectFinder<UCurveFloat> LeanCurve(TEXT("/Game/Assets/Curves/Cu_LeanEaseOut.Cu_LeanEaseOut"));
	LeanBlendCurve = LeanCurve.Object;
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Tuck(TEXT("/Game/Characters/Mannequins/Anims/Weapon/MM_Weapon_WallTuck_Additive.MM_Weapon_WallTuck_Additive"));
	WallTuckSequence = Tuck.Object;
	CameraBoom->TargetArmLength = NormalArmLength;
	CameraBoom->SocketOffset = NormalSocketOffset;
	CameraBoom->bUsePawnControlRotation = true;
	CameraBoom->bDoCollisionTest = true;
	CreateDefaultSubobject<ULedgePresentationComponent>(TEXT("LedgePresentation"));

	// Create a follow camera
	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;
	FollowCamera->SetFieldOfView(NormalFOV);

	// Create a first-person camera used while aiming down sights
	FPS_Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("FPS_Camera"));
	FPS_Camera->SetupAttachment(RootComponent);
	FPS_Camera->bUsePawnControlRotation = true;
	FPS_Camera->SetRelativeLocation(FVector(0.f, 0.f, 160.f));
	FPS_Camera->SetFieldOfView(70.f);
	FPS_Camera->SetAutoActivate(false);

	CameraTimeline = CreateDefaultSubobject<UTimelineComponent>(TEXT("CameraTimeline"));

	ADSTimeline = CreateDefaultSubobject<UTimelineComponent>(TEXT("ADSTimeline"));
	// The wall check must see the same finished timeline sample on the owner and authority.
	ADSTimeline->AddTickPrerequisiteComponent(CameraTimeline);
	AddTickPrerequisiteComponent(ADSTimeline);

	ADSRecoilTimeline = CreateDefaultSubobject<UTimelineComponent>(TEXT("ADSRecoilTimeline"));

	FirstPersonLeanPivot = CreateDefaultSubobject<USceneComponent>(TEXT("FirstPersonLeanPivot"));
	FirstPersonLeanPivot->SetupAttachment(FPS_Camera);

	ViewModelWeapon = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("ViewModelWeapon"));
	ViewModelWeapon->SetupAttachment(FirstPersonLeanPivot);
	ViewModelWeapon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ViewModelWeapon->SetCastShadow(false);
	ViewModelWeapon->SetOnlyOwnerSee(true);
	ViewModelWeapon->SetVisibility(false);

	// The scope mask is only drawn to CustomDepth, where the scope post process reads it.
	ScopeMask = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("ScopeMask"));
	ScopeMask->SetupAttachment(ViewModelWeapon);
	ScopeMask->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ScopeMask->SetCastShadow(false);
	ScopeMask->SetRenderInMainPass(false);
	ScopeMask->SetRenderInDepthPass(false);
	ScopeMask->SetRenderCustomDepth(true);
	ScopeMask->SetCustomDepthStencilValue(1);
	ScopeMask->SetVisibility(false);

	// Ignore camera channel on all character collision components to prevent camera clipping
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	GetMesh()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	// Note: The skeletal mesh and anim blueprint references on the Mesh component (inherited from Character) 
	// are set in the derived blueprint asset named ThirdPersonCharacter (to avoid direct content references in C++)

	Combat = CreateDefaultSubobject<UCombatComponent>(TEXT("CombatComponent"));
	Combat->SetIsReplicated(true);

	DissolveTimeline = CreateDefaultSubobject<UTimelineComponent>(TEXT("DissolveTimelineComponent"));

	ReloadAbilityClass = UGA_Reload::StaticClass();
	FireAbilityClass = UGA_FireWeapon::StaticClass();
	SprintAbilityClass = UGA_Sprint::StaticClass();

}

void ATPSCPPCharacter::BeginPlay()
{
	Super::BeginPlay();

	GameModeRef = GetWorld()->GetAuthGameMode<ATPSCPPGameMode>();
	InitAbilitySystem();
	if (HasAuthority())
	{
		// Point damage is broadcast first and records the hit zone multiplier used below.
		OnTakePointDamage.AddDynamic(this, &ATPSCPPCharacter::CacheHitZoneDamageMultiplier);
		OnTakeAnyDamage.AddDynamic(this, &ATPSCPPCharacter::ReceiveDamage); 
	}

	LinkAnimLayer(DefaultAnimLayer);
}


void ATPSCPPCharacter::Restart()
{
	Super::Restart();
	UpdateHUDHealth();
}

UAbilitySystemComponent* ATPSCPPCharacter::GetAbilitySystemComponent() const
{
	const ATPSCPPPlayerState* PS = Cast<ATPSCPPPlayerState>(GetPlayerState());
	return PS ? PS->GetAbilitySystemComponent() : nullptr;
}

void ATPSCPPCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);

	// Rebind this pawn as the avatar of the PlayerState-owned ability system.
	InitAbilitySystem();
}

void ATPSCPPCharacter::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();

	// The PlayerState (and its ability system) has arrived on this machine.
	InitAbilitySystem();
}

void ATPSCPPCharacter::InitAbilitySystem()
{
	UAbilitySystemComponent* ASC = GetAbilitySystemComponent();
	if (!ASC)
	{
		return;
	}

	if (ATPSCPPPlayerState* PS = Cast<ATPSCPPPlayerState>(GetPlayerState()))
	{
		PS->InitAbilityActorInfoForPawn(this);
	}

	if (!bAbilitySystemInitialized)
	{
		ASC->GetGameplayAttributeValueChangeDelegate(UTPSCPPHealthSet::GetHealthAttribute())
			.AddUObject(this, &ATPSCPPCharacter::OnHealthAttributeChanged);

		// The replicated reload state replaces the local prediction as soon as it arrives.
		ASC->RegisterGameplayTagEvent(TPSCPPGameplayTags::State_Reloading, EGameplayTagEventType::NewOrRemoved)
			.AddUObject(this, &ATPSCPPCharacter::OnReloadTagChanged);

		bAbilitySystemInitialized = true;
	}

	// The server owns the initial values; clients receive them through attribute replication.
	if (HasAuthority() && ASC->GetSet<UTPSCPPHealthSet>())
	{
		ASC->SetNumericAttributeBase(UTPSCPPHealthSet::GetMaxHealthAttribute(), MaxHealth);
		ASC->SetNumericAttributeBase(UTPSCPPHealthSet::GetHealthAttribute(), MaxHealth);
	}

	// Grant the default abilities once on the server.
	if (HasAuthority() && !bAbilitiesGranted)
	{
		if (ReloadAbilityClass)
		{
			ASC->GiveAbility(FGameplayAbilitySpec(ReloadAbilityClass, 1, INDEX_NONE, this));
		}

		if (FireAbilityClass)
		{
			ASC->GiveAbility(FGameplayAbilitySpec(FireAbilityClass, 1, INDEX_NONE, this));
		}

		if (SprintAbilityClass)
		{
			ASC->GiveAbility(FGameplayAbilitySpec(SprintAbilityClass, 1, INDEX_NONE, this));
		}

		bAbilitiesGranted = true;
	}

	UpdateHUDHealth();
}

void ATPSCPPCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	PollInit();
	UpdateRecoilReturn(DeltaTime);
	UpdateCrouchPresentation(DeltaTime);
	UpdateLean(DeltaTime);
	UpdateWallTuck(DeltaTime);
	UpdateWeaponCyclePresentation();
	UpdateRifleAim(DeltaTime);
}

void ATPSCPPCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	if (Combat)
	{
		Combat->Character = this;
	}

	ResolveCustomMesh();

	if (CameraCurveFloat && CameraTimeline)
	{
		FOnTimelineFloat ProgressUpdate;
		ProgressUpdate.BindUFunction(this, FName("CameraTimelineUpdate"));
		CameraTimeline->AddInterpFloat(CameraCurveFloat, ProgressUpdate);
		CameraTimeline->SetLooping(false);
		CameraTimelineUpdate(CameraCurveFloat->GetFloatValue(0.f));

		FOnTimelineEvent Finished;
		Finished.BindUFunction(this, FName("CameraTimelineFinished"));
		CameraTimeline->SetTimelineFinishedFunc(Finished);
	}

	if (ADSWeaponCurveFloat && ADSTimeline)
	{
		FOnTimelineFloat ADSProgress;
		ADSProgress.BindUFunction(this, FName("ADSWeaponTimelineUpdate"));
		ADSTimeline->AddInterpFloat(ADSWeaponCurveFloat, ADSProgress);
		ADSTimeline->SetLooping(false);
	}

	if (ADSRecoilCurve && ADSRecoilTimeline)
	{
		FOnTimelineFloat ADSRecoilProgress;
		ADSRecoilProgress.BindUFunction(this, FName("ADSRecoilTimelineUpdate"));
		ADSRecoilTimeline->AddInterpFloat(ADSRecoilCurve, ADSRecoilProgress);
		ADSRecoilTimeline->SetLooping(false);
	}
}

void ATPSCPPCharacter::SetCustomMesh(USkeletalMeshComponent* InCustomMesh)
{
	CustomMesh = IsValid(InCustomMesh) ? InCustomMesh : nullptr;

	if (CustomMesh)
	{
		CustomMesh->SetCollisionObjectType(ECC_SkeletalMesh);
		CustomMesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	}
}

bool ATPSCPPCharacter::ResolveCustomMesh()
{
	if (CustomMeshComponentTag.IsNone())
	{
		SetCustomMesh(nullptr);
		UE_LOG(LogTPSCPP, Error, TEXT("'%s' CustomMeshComponentTag is not configured."), *GetNameSafe(this));
		return false;
	}

	USkeletalMeshComponent* FoundMesh = FindComponentByTag<USkeletalMeshComponent>(CustomMeshComponentTag);
	if (!FoundMesh || FoundMesh == GetMesh())
	{
		SetCustomMesh(nullptr);
		UE_LOG(
			LogTPSCPP,
			Error,
			TEXT("'%s' could not find a valid SkeletalMeshComponent tagged '%s'."),
			*GetNameSafe(this),
			*CustomMeshComponentTag.ToString());
		return false;
	}

	SetCustomMesh(FoundMesh);
	return true;
}

void ATPSCPPCharacter::LinkAnimLayer(TSubclassOf<UAnimInstance> AnimLayerClass)
{
	if (CurrentAnimLayer == AnimLayerClass)
	{
		return;
	}

	USkeletalMeshComponent* AnimMesh = GetMesh();
	UAnimInstance* AnimInstance = AnimMesh ? AnimMesh->GetAnimInstance() : nullptr;
	if (!AnimInstance)
	{
		return;
	}

	if (CurrentAnimLayer)
	{
		AnimInstance->UnlinkAnimClassLayers(CurrentAnimLayer);
	}

	CurrentAnimLayer = AnimLayerClass;

	if (CurrentAnimLayer)
	{
		AnimInstance->LinkAnimClassLayers(CurrentAnimLayer);
	}
}

void ATPSCPPCharacter::UnlinkAnimLayer()
{
	LinkAnimLayer(DefaultAnimLayer);
}

void ATPSCPPCharacter::NotifyWeaponFired()
{
	// The anim layer reacts to the firing tag. It is driven on the authority and on the owning client
	// (instant local reaction); other machines receive it through tag replication.
	if (!HasAuthority() && !IsLocallyControlled())
	{
		return;
	}

	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponent())
	{
		SetStateTag(TPSCPPGameplayTags::State_Firing, true);
	}

	GetWorldTimerManager().SetTimer(
		FiringStateTimer, this, &ATPSCPPCharacter::ClearFiringStateTag, FiringStateDuration, false);
}

bool ATPSCPPCharacter::IsFiring() const
{
	const UAbilitySystemComponent* ASC = GetAbilitySystemComponent();
	return ASC != nullptr && ASC->HasMatchingGameplayTag(TPSCPPGameplayTags::State_Firing);
}

void ATPSCPPCharacter::ClearFiringStateTag()
{
	SetStateTag(TPSCPPGameplayTags::State_Firing, false);
}

void ATPSCPPCharacter::SetStateTag(const FGameplayTag& Tag, bool bActive)
{
	UAbilitySystemComponent* ASC = GetAbilitySystemComponent();
	if (!ASC)
	{
		return;
	}

	// A loose tag using the default replication state (None) never leaves the machine that set it.
	// TagOnly publishes it to the other clients (not back to the owner, which keeps its own local
	// value), so the authority has to publish the state for everyone else to see it.
	const EGameplayTagReplicationState ReplicationState = HasAuthority()
		? EGameplayTagReplicationState::TagOnly
		: EGameplayTagReplicationState::None;

	ASC->SetLooseGameplayTagCount(Tag, bActive ? 1 : 0, ReplicationState);
}

void ATPSCPPCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	// Set up action bindings
	if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent)) {
		
		auto BindLean = [&](UInputAction* Action, int32 Side)
		{
			if (!ensure(Action)) return;
			EnhancedInputComponent->BindAction(Action, ETriggerEvent::Started, this, &ATPSCPPCharacter::HandleLeanKey, Side, true);
			EnhancedInputComponent->BindAction(Action, ETriggerEvent::Completed, this, &ATPSCPPCharacter::HandleLeanKey, Side, false);
			EnhancedInputComponent->BindAction(Action, ETriggerEvent::Canceled, this, &ATPSCPPCharacter::HandleLeanKey, Side, false);
		};
		BindLean(LeanLeftAction, -1);
		BindLean(LeanRightAction, 1);
		if (CrouchAction)
			EnhancedInputComponent->BindAction(CrouchAction, ETriggerEvent::Started, this, &ATPSCPPCharacter::ToggleGroundCrouch);

		// Jumping
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Started, this, &ACharacter::Jump);
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacter::StopJumping);

		// Moving
		EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ATPSCPPCharacter::Move);
		EnhancedInputComponent->BindAction(MouseLookAction, ETriggerEvent::Triggered, this, &ATPSCPPCharacter::Look);

		// Looking
		EnhancedInputComponent->BindAction(LookAction, ETriggerEvent::Triggered, this, &ATPSCPPCharacter::Look);

		// Equipping
		EnhancedInputComponent->BindAction(EquipAction, ETriggerEvent::Started, this, &ATPSCPPCharacter::DoEquip);

		// Sprinting
		EnhancedInputComponent->BindAction(SprintAction, ETriggerEvent::Started, this, &ATPSCPPCharacter::DoSprintStart);
		EnhancedInputComponent->BindAction(SprintAction, ETriggerEvent::Completed, this, &ATPSCPPCharacter::DoSprintEnd);

		// Tap commits ADS on release before a canceled Hold cleans up shoulder aim.
		EnhancedInputComponent->BindAction(ADSAction, ETriggerEvent::Triggered, this, &ATPSCPPCharacter::DoADSToggle);
		EnhancedInputComponent->BindAction(ShoulderAimAction, ETriggerEvent::Triggered, this, &ATPSCPPCharacter::HandleShoulderHold);
		EnhancedInputComponent->BindAction(ShoulderAimAction, ETriggerEvent::Completed, this, &ATPSCPPCharacter::EndShoulderHold);
		EnhancedInputComponent->BindAction(ShoulderAimAction, ETriggerEvent::Canceled, this, &ATPSCPPCharacter::EndShoulderHold);

		// Firing
		EnhancedInputComponent->BindAction(FireAction, ETriggerEvent::Started, this, &ATPSCPPCharacter::DoFirePressed);
		EnhancedInputComponent->BindAction(FireAction, ETriggerEvent::Completed, this, &ATPSCPPCharacter::DoFireReleased);

		// Enhanced Input runs Started bindings in reverse registration order. Aim precedes a same-frame shot.
		EnhancedInputComponent->BindAction(ShoulderAimAction, ETriggerEvent::Started, this, &ATPSCPPCharacter::DoShoulderAimStart);

		if (PrimarySlotAction) EnhancedInputComponent->BindAction(PrimarySlotAction, ETriggerEvent::Started, Combat, &UCombatComponent::SelectPrimary);
		if (SecondarySlotAction) EnhancedInputComponent->BindAction(SecondarySlotAction, ETriggerEvent::Started, Combat, &UCombatComponent::SelectSecondary);
		if (ThrowableSlotAction) EnhancedInputComponent->BindAction(ThrowableSlotAction, ETriggerEvent::Started, Combat, &UCombatComponent::SelectThrowable);
		if (CycleUpSlotAction) EnhancedInputComponent->BindAction(CycleUpSlotAction, ETriggerEvent::Started, Combat, &UCombatComponent::CycleGun);
		if (CycleDownSlotAction) EnhancedInputComponent->BindAction(CycleDownSlotAction, ETriggerEvent::Started, Combat, &UCombatComponent::CycleGun);

		// Reloading
		EnhancedInputComponent->BindAction(ReloadAction, ETriggerEvent::Started, this, &ATPSCPPCharacter::DoReload);

		// Character ability (optional: a subclass provides the input asset and the ability)
		if (AbilityAction)
		{
			EnhancedInputComponent->BindAction(AbilityAction, ETriggerEvent::Started, this, &ATPSCPPCharacter::DoAbility);
		}
	}
	else
	{
		UE_LOG(LogTPSCPP, Error, TEXT("'%s' Failed to find an Enhanced Input component! This template is built to use the Enhanced Input system. If you intend to use the legacy system, then you will need to update this C++ file."), *GetNameSafe(this));
	}
}

void ATPSCPPCharacter::Move(const FInputActionValue& Value)
{
	// input is a Vector2D
	FVector2D MovementVector = Value.Get<FVector2D>();

	// route the input
	DoMove(MovementVector.X, MovementVector.Y);
}

void ATPSCPPCharacter::Look(const FInputActionValue& Value)
{
	// input is a Vector2D
	FVector2D LookAxisVector = Value.Get<FVector2D>();

	// route the input
	DoLook(LookAxisVector.X, LookAxisVector.Y);
}

void ATPSCPPCharacter::DoMove(float Right, float Forward)
{
	if (GetController() != nullptr)
	{
		// find out which way is forward
		const FRotator Rotation = GetController()->GetControlRotation();
		const FRotator YawRotation(0, Rotation.Yaw, 0);

		// get forward vector
		const FVector ForwardDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);

		// get right vector 
		const FVector RightDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

		// add movement 
		AddMovementInput(ForwardDirection, Forward);
		AddMovementInput(RightDirection, Right);
	}
}

void ATPSCPPCharacter::DoLook(float Yaw, float Pitch)
{
	if (GetController() != nullptr)
	{
		float Sensitivity = 1.f;
		if (AimState == EAimState::Shoulder)
		{
			Sensitivity = ShoulderSensitivity;
		}
		else if (AimState == EAimState::ADS)
		{
			if (AWeapon* Weapon = Combat->GetEquippedWeapon())
			{
				Sensitivity = Weapon->ADSSensitivity;
			}
			else
			{
				Sensitivity = ADSSensitivity;
			}
		}

		const APlayerController* LocalPlayer = IsLocallyControlled() && FPS_Camera->IsActive()
			? Cast<APlayerController>(GetController()) : nullptr;
		const FRotator Before = LocalPlayer ? LocalPlayer->RotationInput : FRotator::ZeroRotator;
		AddControllerYawInput(Yaw * Sensitivity);
		AddControllerPitchInput(Pitch * Sensitivity);
		if (LocalPlayer)
		{
			const FRotator Added = LocalPlayer->RotationInput - Before;
			PendingADSLookInput += FVector2D(Added.Yaw, Added.Pitch);
		}
	}
}

void ATPSCPPCharacter::DoJumpStart()
{
	// signal the character to jump
	Jump();
}

void ATPSCPPCharacter::DoJumpEnd()
{
	// signal the character to stop jumping
	StopJumping();
}

void ATPSCPPCharacter::DoEquip()
{
	if (Combat)
	{
		if (HasAuthority())
		{
			if (!bEliminated) Combat->Interact();
		}
		else
		{
			Server_EquipWeapon();
		}
	}
}

void ATPSCPPCharacter::Server_EquipWeapon_Implementation()
{
	if (Combat)
	{
		if (!bEliminated) Combat->Interact();
	}
}

bool ATPSCPPCharacter::Server_EquipWeapon_Validate()
{
	return true;
}

bool ATPSCPPCharacter::HasEquippedWeapon() const
{
	return Combat && Combat->GetEquippedWeapon() != nullptr;
}

bool ATPSCPPCharacter::IsReloading() const
{
	if (bPredictedReloading)
	{
		return true;
	}

	const UAbilitySystemComponent* ASC = GetAbilitySystemComponent();
	return ASC != nullptr && ASC->HasMatchingGameplayTag(TPSCPPGameplayTags::State_Reloading);
}

bool ATPSCPPCharacter::IsAiming() const
{
	return AimState != EAimState::Hipfire;
}

void ATPSCPPCharacter::GetLeftHandSocketData(
	FTransform& OutRelativeTransform,
	FVector& OutXAxis,
	FVector& OutZAxis, bool bInAttachmentBoneSpace) const
{
	OutRelativeTransform = FTransform::Identity;
	OutXAxis = FVector::ZeroVector;
	OutZAxis = FVector::ZeroVector;

	USkeletalMeshComponent* CustomMeshComponent = GetCustomMesh();
	if (!Combat || !CustomMeshComponent)
	{
		return;
	}

	AWeapon* Weapon = Combat->GetEquippedWeapon();
	FTransform Grip;
	if (!Weapon || !Weapon->GetWorldSupportHandTransform(Grip))
	{
		return;
	}

	const USkeletalMeshComponent* WeaponMesh = Weapon->WeaponMesh;
	if (bInAttachmentBoneSpace)
	{
		// Compose the attachment chain without sampling the character's previously evaluated wrist.
		OutRelativeTransform = Grip
			* WeaponMesh->GetRelativeTransform()
			* CustomMeshComponent->GetSocketTransform(WeaponMesh->GetAttachSocketName(), RTS_ParentBoneSpace);
		OutXAxis = OutRelativeTransform.GetRotation().GetAxisX();
		OutZAxis = OutRelativeTransform.GetRotation().GetAxisZ();
	}
	else
	{
		const FTransform SocketWorld = Grip * WeaponMesh->GetComponentTransform();
		const FTransform MeshWorld = CustomMeshComponent->GetComponentTransform();
		OutRelativeTransform = SocketWorld.GetRelativeTransform(MeshWorld);
		OutXAxis = MeshWorld.InverseTransformVector(SocketWorld.GetRotation().GetAxisX()).GetSafeNormal();
		OutZAxis = MeshWorld.InverseTransformVector(SocketWorld.GetRotation().GetAxisZ()).GetSafeNormal();
	}
}

float ATPSCPPCharacter::GetAimPitch() const
{
	//if (!GetController()) return 0.f;
	return FRotator::NormalizeAxis(GetBaseAimRotation().Pitch - GetActorRotation().Pitch);
}

void ATPSCPPCharacter::DoSprintStart()
{
	if (bEliminated || IsReloading() || AimState != EAimState::Hipfire) return;
	if (bIsCrouched || GetCharacterMovement()->bWantsToCrouch)
	{
		bSprintAfterStanding = true;
		UnCrouch();
		return;
	}

	// The ability owns the replicated State.Sprint tag and the authoritative movement, and rejects
	// the request while aiming or reloading.
	if (!TrySprintAbility())
	{
		return;
	}

	// Cancel firing if the fire button is held while sprinting
	if (Combat && Combat->bFireButtonPressed)
	{
		Combat->FireButtonPressed(false);
	}

	bIsSprinting = true;
	SetStateTag(TPSCPPGameplayTags::State_Sprint, true);
	SetMovementFacing(true);
	GetCharacterMovement()->MaxWalkSpeed = SprintSpeed;
}

void ATPSCPPCharacter::DoSprintEnd()
{
	if (bSprintAfterStanding)
	{
		bSprintAfterStanding = false;
		if (bIsCrouched) GetCharacterMovement()->bWantsToCrouch = true;
		return;
	}
	if (AimState != EAimState::Hipfire) return;

	bIsSprinting = false;
	SetStateTag(TPSCPPGameplayTags::State_Sprint, false);
	StopSprintAbility();

	SetMovementFacing(!HasEquippedWeapon());

	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
}

bool ATPSCPPCharacter::TrySprintAbility()
{
	UAbilitySystemComponent* ASC = GetAbilitySystemComponent();
	return ASC && SprintAbilityClass ? ASC->TryActivateAbilityByClass(SprintAbilityClass) : false;
}

void ATPSCPPCharacter::StopSprintAbility()
{
	UAbilitySystemComponent* ASC = GetAbilitySystemComponent();
	if (!ASC)
	{
		return;
	}

	// CancelAbilities skips specs that are not active locally, and a server only ability is never
	// instanced on the owning client, so ask the server to cancel the ability it is running.
	if (!HasAuthority())
	{
		Server_StopSprint();
		return;
	}

	FGameplayTagContainer SprintTags;
	SprintTags.AddTag(TPSCPPGameplayTags::Ability_Sprint);
	ASC->CancelAbilities(&SprintTags);
}

void ATPSCPPCharacter::Server_StopSprint_Implementation()
{
	StopSprintAbility();
}

bool ATPSCPPCharacter::Server_StopSprint_Validate()
{
	return true;
}

void ATPSCPPCharacter::SetMovementFacing(bool bEnable)
{
	// Simulated proxies get the authoritative mode independently of equipment and tag notification order.
	if (GetLocalRole() != ROLE_SimulatedProxy)
	{
		bMovementFacing = bEnable;
		OnRep_MovementFacing();
	}
}

void ATPSCPPCharacter::OnRep_MovementFacing()
{
	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bUseControllerDesiredRotation = !bMovementFacing;
	GetCharacterMovement()->bOrientRotationToMovement = bMovementFacing;
}

bool ATPSCPPCharacter::IsSprinting() const
{
	if (bIsSprinting)
	{
		return true;
	}

	const UAbilitySystemComponent* ASC = GetAbilitySystemComponent();
	return ASC != nullptr && ASC->HasMatchingGameplayTag(TPSCPPGameplayTags::State_Sprint);
}

void ATPSCPPCharacter::SyncAimStateTags()
{
	// Mirrors the aim state into loose tags so abilities and other machines can see it.
	SetStateTag(TPSCPPGameplayTags::State_ADS, AimState == EAimState::ADS);
	SetStateTag(TPSCPPGameplayTags::State_ShoulderAim, AimState == EAimState::Shoulder);
}
 
	void ATPSCPPCharacter::DoShoulderAimStart()
{
	if (AimState != EAimState::Hipfire || !HasEquippedWeapon() || bEliminated)
	{
		return;
	}

	// Sprinting has the lower priority: cancel it before switching the aim state.
	DoSprintEnd();

	AimState = EAimState::Shoulder;
	Combat->AimSpreadReduction = Combat->GetEquippedWeapon()->ShoulderAimSpreadReduction;
	SyncAimStateTags();
	SetMovementFacing(false);
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed * 0.5f;
	CameraTimeline->SetPlayRate(1.f);
	CameraTimeline->Play();
	if (!HasAuthority())
	{
		Server_SetAimState(EAimState::Shoulder);
	}
}

void ATPSCPPCharacter::DoShoulderAimEnd()
{
	if (AimState != EAimState::Shoulder)
	{
		return;
	}

	AimState = EAimState::Hipfire;
	SyncAimStateTags();
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	CameraTimeline->SetPlayRate(1.f);
	CameraTimeline->Reverse();
	if (!HasEquippedWeapon()) SetMovementFacing(true);
	if (!HasAuthority()) Server_SetAimState(EAimState::Hipfire);
}

void ATPSCPPCharacter::DoADSStart()
{
	if (AimState == EAimState::ADS || !HasEquippedWeapon() || IsReloading() || bEliminated)
	{
		return;
	}

	// Sprinting has the lower priority: cancel it before switching the aim state.
	DoSprintEnd();

	CameraTimeline->SetPlayRate(2.f);
	AimState = EAimState::ADS;
	SyncAimStateTags();
	bPendingADS = true;
	if (IsLocallyControlled()) PrepareFirstPersonWeapon(Combat->GetEquippedWeapon());
	SetMovementFacing(false);
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed * 0.5f;

	CameraTimeline->Play();

	if (!HasAuthority())
	{
		Server_SetAimState(EAimState::ADS);
	}
}

void ATPSCPPCharacter::DoADSToggle()
{
	if (AimState == EAimState::ADS)
	{
		DoADSEnd();
	}
	else
	{
		DoADSStart();
	}
}

void ATPSCPPCharacter::DoFirePressed()
{
	if (Combat && !bEliminated && Combat->RouteThrowableInput(true)) return;
	if (Combat && HasEquippedWeapon() && !bEliminated)
	{
		// Cancel sprinting before firing
		if (IsSprinting())
		{
			DoSprintEnd();
		}
		Combat->FireButtonPressed(true);
	}
}

void ATPSCPPCharacter::DoFireReleased()
{
	if (Combat && Combat->RouteThrowableInput(false)) return;
	if (Combat && HasEquippedWeapon())
	{
		Combat->FireButtonPressed(false);
	}
}

void ATPSCPPCharacter::DoReload()
{
	if (!bEliminated)
	{
		TryReload();
	}
}

void ATPSCPPCharacter::DoAbility_Implementation()
{
	// Intentionally empty: subclasses activate their own gameplay ability here.
}

void ATPSCPPCharacter::TryReload()
{
	AWeapon* Weapon = Combat ? Combat->GetEquippedWeapon() : nullptr;
	if (!Weapon || bEliminated) return;
	if (Weapon->IsCycling() || Combat->GetPredictedAmmo() >= Weapon->MagCapacity) return;
	if (!Weapon->bInfiniteAmmo && Combat->GetReserveAmmo(Weapon->GetWeaponData().AmmoType) <= 0) return;

	// Already reloading: either predicted locally or confirmed by the server's replicated state.
	// A second request must be ignored instead of replaying the montage.
	if (IsReloading())
	{
		return;
	}

	// Leaving ADS is a local camera action, so it must happen on the machine requesting the reload.
	if (AimState == EAimState::ADS)
	{
		DoADSEnd();
	}

	// Predict the reload so the owner sees it immediately. The server's replicated reload state (or
	// the refusal notification) ends the prediction.
	if (!HasAuthority())
	{
		bPredictedReloading = true;
		PlayReloadMontage(true, Weapon->ReloadTime);
	}

	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponent())
	{
		ASC->TryActivateAbilityByClass(ReloadAbilityClass);
	}
}

bool ATPSCPPCharacter::TryFireWeapon()
{
	UAbilitySystemComponent* ASC = GetAbilitySystemComponent();
	return ASC && FireAbilityClass ? ASC->TryActivateAbilityByClass(FireAbilityClass) : false;
}

void ATPSCPPCharacter::CancelReloadAbility()
{
	if (UAbilitySystemComponent* ASC = GetAbilitySystemComponent())
	{
		FGameplayTagContainer ReloadTags;
		ReloadTags.AddTag(TPSCPPGameplayTags::Ability_Weapon_Reload);
		ASC->CancelAbilities(&ReloadTags);
	}
}

UAnimMontage* ATPSCPPCharacter::GetReloadMontage() const
{
	if (const UCombatComponent* EquippedCombat = GetCombat())
	{
		if (const AWeapon* Weapon = EquippedCombat->GetEquippedWeapon())
		{
			// The weapon getter warns once when its data row has no reload montage.
			if (UAnimMontage* WeaponMontage = Weapon->GetReloadMontage())
			{
				return WeaponMontage;
			}
		}
	}

	// Fallback for weapons whose data row has no montage assigned yet.
	if (!ReloadMontage && !bWarnedNoReloadMontage)
	{
		bWarnedNoReloadMontage = true;
		UE_LOG(LogTemp, Warning,
			TEXT("'%s' has no reload montage: neither the equipped weapon's data nor the character fallback is set, so reloading plays no animation."),
			*GetNameSafe(this));
	}

	return ReloadMontage;
}

void ATPSCPPCharacter::Client_StopReloadPresentation_Implementation()
{
	bPredictedReloading = false;
	PlayReloadMontage(false, 0.f);
}

void ATPSCPPCharacter::OnReloadTagChanged(const FGameplayTag Tag, int32 NewCount)
{
	// The server's authoritative reload state (started, finished or cancelled) is mirrored here, so
	// the local prediction is no longer needed.
	bPredictedReloading = false;
}


void ATPSCPPCharacter::MulticastExecuteBloodCues_Implementation(const TArray<FTPSCPPCueImpact>& Impacts)
{
	// Executed locally on every machine using the replicated character as the cue target. The native
	// blood cue is static and does not need the character's ability system to be bound on this
	// machine; waiting for the ASC can silently drop remote hits. The multicast already reached every
	// machine, so this bypasses the unreliable and throttled ability-system cue multicast.
	for (const FTPSCPPCueImpact& Impact : Impacts)
	{
		FGameplayCueParameters Params;
		Params.Location = Impact.Location;
		Params.Normal = Impact.Rotation.Vector();

		UGameplayCueManager::ExecuteGameplayCue_NonReplicated(
			this,
			TPSCPPGameplayTags::Cue_Hit_Blood,
			Params);
	}
}

bool ATPSCPPCharacter::ShouldPlayHitSound()
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}

	const float CurrentTime = World->GetTimeSeconds();
	if (CurrentTime - LastHitSoundTime < HitSoundCooldown)
	{
		return false;
	}

	LastHitSoundTime = CurrentTime;
	return true;
}

void ATPSCPPCharacter::DoADSEnd()
{
	if (AimState != EAimState::ADS)
	{
		return;
	}

	AimState = EAimState::Hipfire;
	SyncAimStateTags();
	bPendingADS = false;
	if (HasAuthority() || IsLocallyControlled())
	{
		FinishADSView();
	}

	if (HasEquippedWeapon())
	{
		GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	}
	else
	{
		SetMovementFacing(true);
	}

	if (!HasAuthority())
	{
		Server_SetAimState(EAimState::Hipfire);
	}
}

void ATPSCPPCharacter::FinishADSView()
{
	bADSFirstPersonView = false;
	WallCameraBlendStartedAt = -1.;
	ADSTimeline->Stop();
	CameraTimeline->SetPlayRate(2.f);
	CameraTimeline->Reverse();
	if (!IsLocallyControlled())
	{
		ADSEyePlacement.Reset();
		return;
	}

	FPS_Camera->SetActive(false);
	PendingADSLookInput = ADSLookSway = ADSLookSwayVelocity = FVector2D::ZeroVector;
	if (ADSEyePlacement.IsSet())
	{
		FPS_Camera->SetRelativeLocation(ADSEyePlacement->RelativeLocation);
		ADSEyePlacement.Reset();
	}
	FollowCamera->SetActive(true);

	if (USkeletalMeshComponent* CustomMeshComponent = GetCustomMesh())
	{
		CustomMeshComponent->SetVisibility(true);
	}

	if (AWeapon* Weapon = Combat->GetEquippedWeapon())
	{
		Weapon->WeaponMesh->SetVisibility(true);

		// Leaving ADS resets aim driven visuals, for example the scope lens back to opaque.
		Weapon->SetAimBlend(0.f);
	}

	ReleaseFirstPersonWeapon();
	if (ViewModelWeapon)
	{
		ViewModelWeapon->SetVisibility(false);
	}

	if (ScopeMask)
	{
		ScopeMask->SetVisibility(false);
	}

	// Leaving ADS always hides the scope reticle.
	UpdateScopeReticleVisibility(false);
	LocalScopeWeapon = nullptr;

	if (ADSRecoilTimeline)
	{
		ADSRecoilTimeline->Stop();
	}
}

void ATPSCPPCharacter::CameraTimelineUpdate(float Value)
{
	CameraBoom->TargetArmLength = FMath::Lerp(NormalArmLength, AimingArmLength, Value);
	CameraBoom->SocketOffset = FMath::Lerp(NormalSocketOffset, AimingSocketOffset, Value);
	LastLeanSocketOffset = FVector::ZeroVector;
	ApplyLeanShoulderOffset();

	// The camera timeline only blends to the shoulder FOV; the ADS zoom is driven by ADSTimeline.
	FollowCamera->SetFieldOfView(FMath::Lerp(NormalFOV, AimingFOV, Value));
}

void ATPSCPPCharacter::CameraTimelineFinished()
{
	AWeapon* Equipped = Combat ? Combat->GetEquippedWeapon() : nullptr;
	if (AimState == EAimState::ADS && bPendingADS && Equipped &&
		(HasAuthority() || IsLocallyControlled()) && !IsWeaponObstructed())
	{
		bPendingADS = false;
		bADSFirstPersonView = true;
		WallCameraBlendStartedAt = -1.;
		if (!IsLocallyControlled())
		{
			SaveADSEyePlacement();
			ADSTimeline->SetPlayRate(Equipped->ADSTimelinePlayRate);
			ADSTimeline->PlayFromStart();
			return;
		}
		AlignAimAtADSCameraCut();
		FollowCamera->SetActive(false);
		FPS_Camera->SetActive(true);
		if (USkeletalMeshComponent* CustomMeshComponent = GetCustomMesh())
		{
			CustomMeshComponent->SetVisibility(false);
		}

		if (AWeapon* Weapon = Equipped)
		{
			Weapon->WeaponMesh->SetVisibility(false);

			if (ViewModelWeapon)
			{
				ViewModelWeapon->SetSkeletalMeshAsset(Weapon->WeaponMesh->GetSkeletalMeshAsset());

				// Share the weapon's material instances, so aim driven visuals such as the scope lens
				// dynamic instance drive the view model too.
				const int32 NumMaterials = ViewModelWeapon->GetNumMaterials();
				for (int32 MaterialIndex = 0; MaterialIndex < NumMaterials; ++MaterialIndex)
				{
					ViewModelWeapon->SetMaterial(MaterialIndex, Weapon->WeaponMesh->GetMaterial(MaterialIndex));
				}

				for (const auto& Override : Weapon->GetWeaponData().FirstPersonMaterialOverrides)
				{
					const int32 Slot = ViewModelWeapon->GetMaterialIndex(Override.Key);
					if (Slot != INDEX_NONE && Override.Value)
					{
						ViewModelWeapon->SetMaterial(Slot, Override.Value);
					}
				}

				if (FirstPersonWeapon == Weapon)
				{
					FirstPersonBody->SetVisibility(true);
				}
				else
				{
					ViewModelWeapon->SetRelativeLocation(FPSWeaponStartLocation);
					ViewModelWeapon->SetRelativeRotation(FPSWeaponRelativeRotation);
				}
				ViewModelWeapon->SetVisibility(true);
			}

			// The first-person camera takes over at the shoulder FOV; the ADS timeline then blends it
			// down to the weapon's ADS FOV so the zoom matches the view model raise.
			FPS_Camera->SetFieldOfView(AimingFOV);

			// Scope mask: drawn only to CustomDepth, so the post process knows where the scope is.
			if (ScopeMask)
			{
				USkeletalMesh* MaskMesh = Weapon->ScopeMaskMesh.LoadSynchronous();
				ScopeMask->SetSkeletalMeshAsset(MaskMesh);
				ScopeMask->SetCustomDepthStencilValue(Weapon->ScopeMaskStencilBit);
				ScopeMask->AttachToComponent(
					ViewModelWeapon,
					FAttachmentTransformRules::SnapToTargetNotIncludingScale,
					Weapon->ScopeMaskSocket);
				ScopeMask->SetRelativeTransform(Weapon->ScopeMaskRelativeTransform);

				// A mask on the same skeleton follows the view model pose, so it stays glued to the scope.
				const USkeletalMesh* ViewModelMeshAsset = ViewModelWeapon->GetSkeletalMeshAsset();
				ScopeMask->SetLeaderPoseComponent(
					(MaskMesh && ViewModelMeshAsset && MaskMesh->GetSkeleton() == ViewModelMeshAsset->GetSkeleton())
						? ViewModelWeapon
						: nullptr);

				ConfigureScopeShadow(*Weapon);
				ScopeMask->SetVisibility(MaskMesh != nullptr);
			}

			PrepareWorldScopeReticle(Weapon);
			ADSTimeline->SetPlayRate(Weapon->ADSTimelinePlayRate);
			ADSTimeline->PlayFromStart();
		}
	}
}

void ATPSCPPCharacter::ADSWeaponTimelineUpdate(float Value)
{
	if (!IsLocallyControlled() || !Combat) return;

	if (AWeapon* Weapon = Combat->GetEquippedWeapon())
	{
		if (FirstPersonWeapon == Weapon)
		{
			// The pose clips already contain their authored easing. Sample them on the timeline clock.
			float Start, End;
			ADSWeaponCurveFloat->FloatCurve.GetTimeRange(Start, End);
			const float Progress = FMath::GetRangePct(Start, End, ADSTimeline->GetPlaybackPosition());
			SetFirstPersonPose(Progress);
		}
		else if (ViewModelWeapon)
		{
			ViewModelWeapon->SetRelativeLocation(
				FMath::Lerp(FPSWeaponStartLocation, Weapon->FPSWeaponRelativeLocation, Value));
		}

		// The ADS zoom shares the timeline progress with the view model raise.
		FPS_Camera->SetFieldOfView(FMath::Lerp(AimingFOV, Weapon->ADSFOV, Value));

		// Weapons with aim driven visuals (for example a scope lens) share the same progress.
		Weapon->SetAimBlend(Value);

		// The scope reticle is a hard gate: it only appears once the player is fully aimed.
		UpdateScopeReticleVisibility(Value >= ScopeReticleShowBlend && !IsWeaponObstructed());
	}
}

void ATPSCPPCharacter::ApplyWeaponRecoil(bool bUseContinuousRecoil, float ContinuousFireTime)
{
	if (!IsLocallyControlled() || !Combat) return;

	AWeapon* Weapon = Combat->GetEquippedWeapon();
	if (!Weapon) return;

	float HorizontalMagnitude = Weapon->SingleShotHorizontalRecoil;
	float VerticalMagnitude = Weapon->SingleShotVerticalRecoil;

	if (bUseContinuousRecoil)
	{
		if (Weapon->AutoRecoilHorizontalCurve)
		{
			HorizontalMagnitude += Weapon->AutoRecoilHorizontalCurve->GetFloatValue(ContinuousFireTime);
		}

		if (Weapon->AutoRecoilVerticalCurve)
		{
			VerticalMagnitude += Weapon->AutoRecoilVerticalCurve->GetFloatValue(ContinuousFireTime);
		}
	}

	HorizontalMagnitude += FMath::RandRange(
		-Weapon->HorizontalRecoilPerturbation,
		Weapon->HorizontalRecoilPerturbation);
	HorizontalMagnitude = FMath::Max(0.f, HorizontalMagnitude);

	const float HorizontalDirection = FMath::RandBool() ? 1.f : -1.f;
	const float HorizontalRecoil = HorizontalMagnitude * HorizontalDirection;

	VerticalMagnitude += FMath::RandRange(
		-Weapon->VerticalRecoilPerturbation,
		Weapon->VerticalRecoilPerturbation);

	const float AppliedPitch = -VerticalMagnitude;

	AddControllerYawInput(HorizontalRecoil);
	AddControllerPitchInput(AppliedPitch);

	LastShotAppliedPitch = AppliedPitch;
	TimeSinceFireEnded = 0.f;
}

void ATPSCPPCharacter::StartWeaponRecoilBurst()
{
	LastShotAppliedPitch = 0.f;
	RecoilReturnProgress = 0.f;
	AppliedRecoilReturn = 0.f;
	TimeSinceFireEnded = 0.f;
}

void ATPSCPPCharacter::UpdateRecoilReturn(float DeltaTime)
{
	if (!IsLocallyControlled() || !Combat) return;

	AWeapon* Weapon = Combat->GetEquippedWeapon();
	if (!Weapon) return;

	if (Combat->bFireButtonPressed)
	{
		TimeSinceFireEnded = 0.f;
		RecoilReturnProgress = 0.f;
		AppliedRecoilReturn = 0.f;
		return;
	}

	TimeSinceFireEnded += DeltaTime;
	if (TimeSinceFireEnded < Weapon->RecoilRecoveryDelay) return;
	if (Weapon->RecoilRecoverySpeed <= 0.f) return;
	if (FMath::IsNearlyZero(LastShotAppliedPitch)) return;
	if (Weapon->VerticalRecoilRecoveryMultiplier <= 0.f) return;

	const float TotalVerticalReturn = -LastShotAppliedPitch * Weapon->VerticalRecoilRecoveryMultiplier;
	RecoilReturnProgress = FMath::FInterpTo(
		RecoilReturnProgress,
		1.f,
		DeltaTime,
		Weapon->RecoilRecoverySpeed);

	const float NewAppliedReturn = TotalVerticalReturn * RecoilReturnProgress;
	const float AppliedReturn = NewAppliedReturn - AppliedRecoilReturn;
	AppliedRecoilReturn = NewAppliedReturn;

	AddControllerPitchInput(AppliedReturn);
}

void ATPSCPPCharacter::PlayADSRecoil(float PlayRate)
{
	if (!IsLocallyControlled() || AimState != EAimState::ADS) return;

	if (FirstPersonWeapon)
	{
		if (auto* SourceAnim = Cast<UFirstPersonSourceAnimInstance>(FirstPersonSource->GetAnimInstance()))
		{
			SourceAnim->TriggerFire();
		}
		return;
	}
	if (!ADSRecoilTimeline) return;
	ADSRecoilTimeline->SetPlayRate(PlayRate);
	ADSRecoilTimeline->PlayFromStart();
}

void ATPSCPPCharacter::ADSRecoilTimelineUpdate(float Value)
{
	if (!Combat || !ViewModelWeapon) return;

	if (AWeapon* Weapon = Combat->GetEquippedWeapon())
	{
		FVector StartLocation = Weapon->FPSWeaponRelativeLocation;
		FVector EndLocation = StartLocation + FVector(-3.0f, 0.0f, 0.0f);
		FVector TargetLocation =  FMath::Lerp(StartLocation, EndLocation, Value);
		ViewModelWeapon->SetRelativeLocation(TargetLocation);
	}
}

void ATPSCPPCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	// The owner drives its aim transition locally. An older shoulder update must not rewind a tap into ADS.
	DOREPLIFETIME_CONDITION(ATPSCPPCharacter, AimState, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(ATPSCPPCharacter, RifleVisualTarget, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(ATPSCPPCharacter, ReplicatedWallTuck, COND_SimulatedOnly);
	DOREPLIFETIME_CONDITION(ATPSCPPCharacter, bMovementFacing, COND_SimulatedOnly);
	DOREPLIFETIME_CONDITION(ATPSCPPCharacter, bIsEquipped, COND_None);
}

void ATPSCPPCharacter::Server_SetAimState_Implementation(EAimState NewState)
{
	if (NewState != EAimState::Hipfire && !HasEquippedWeapon()) return;
	if (NewState == EAimState::Shoulder || NewState == EAimState::ADS)
	{
		if (AimState != EAimState::Hipfire && !(AimState == EAimState::Shoulder && NewState == EAimState::ADS))
		{
			return;
		}
	}

	const EAimState PreviousState = AimState;
	AimState = NewState;
	SyncAimStateTags();

	if (!IsLocallyControlled())
	{
		bPendingADS = NewState == EAimState::ADS;
		if (PreviousState == EAimState::ADS && NewState == EAimState::Hipfire)
		{
			FinishADSView();
		}
		else
		{
			CameraTimeline->SetPlayRate(bPendingADS ? 2.f : 1.f);
			if (NewState == EAimState::Hipfire) CameraTimeline->Reverse();
			else CameraTimeline->Play();
		}
	}

	if (NewState == EAimState::Shoulder || NewState == EAimState::ADS)
	{
		GetCharacterMovement()->MaxWalkSpeed = WalkSpeed * 0.5f;
		SetMovementFacing(false);
	}
	else
	{
		GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	}
}

bool ATPSCPPCharacter::Server_SetAimState_Validate(EAimState NewState)
{
	return true;
}





//*****Health*****//





float ATPSCPPCharacter::ResolveZoneDamageMultiplier(FName BoneName) const
{
	// Fall back to the default multiplier whenever the table or the bone lookup is unavailable.
	if (!DamageZoneTable || BoneName.IsNone())
	{
		return FMath::Max(DefaultDamageMultiplier, 0.f);
	}

	static const FString ContextString(TEXT("ATPSCPPCharacter::ResolveZoneDamageMultiplier"));
	const FDamageZoneMultiplier* Row = DamageZoneTable->FindRow<FDamageZoneMultiplier>(BoneName, ContextString, /*bWarnIfRowMissing=*/false);
	if (!Row)
	{
		return FMath::Max(DefaultDamageMultiplier, 0.f);
	}

	return FMath::Max(Row->DamageMultiplier, 0.f);
}

void ATPSCPPCharacter::CacheHitZoneDamageMultiplier(AActor* DamagedActor, float Damage, AController* InstigatedBy, FVector HitLocation,
	UPrimitiveComponent* FHitComponent, FName BoneName, FVector ShotFromDirection,
	const UDamageType* DamageType, AActor* DamageCauser)
{
	PendingZoneDamageMultiplier = ResolveZoneDamageMultiplier(BoneName);
	bHasPendingZoneDamageMultiplier = true;
}

void ATPSCPPCharacter::ReceiveDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatorController, AActor* DamageCauser)
{
	// Point damage is broadcast before generic damage, so the hit zone multiplier is already resolved.
	const float ZoneMultiplier = bHasPendingZoneDamageMultiplier ? PendingZoneDamageMultiplier : 1.f;
	bHasPendingZoneDamageMultiplier = false;
	PendingZoneDamageMultiplier = 1.f;

	UTPSCPPAbilitySystemComponent* ASC = Cast<UTPSCPPAbilitySystemComponent>(GetAbilitySystemComponent());
	if (!ASC)
	{
		return;
	}

	ASC->ApplyDamage(Damage * ZoneMultiplier, DamageCauser, InstigatorController);

	// Instant effects resolve synchronously, so the health attribute already reflects the hit.
	const UTPSCPPHealthSet* HealthSet = ASC->GetSet<UTPSCPPHealthSet>();
	if (!bEliminated && HealthSet && HealthSet->GetHealth() <= 0.f && GameModeRef)
	{
		PlayerController = PlayerController == nullptr ? Cast<ATPSCPPPlayerController>(GetController()) : PlayerController;
		GameModeRef->PlayerEliminated(this, PlayerController, Cast<ATPSCPPPlayerController>(InstigatorController));
	}
}

void ATPSCPPCharacter::OnHealthAttributeChanged(const FOnAttributeChangeData& Data)
{
	PlayerController = PlayerController == nullptr ? Cast<ATPSCPPPlayerController>(GetController()) : PlayerController;
	if (!PlayerController)
	{
		return;
	}

	float CurrentMaxHealth = MaxHealth;
	if (const UAbilitySystemComponent* ASC = GetAbilitySystemComponent())
	{
		if (const UTPSCPPHealthSet* HealthSet = ASC->GetSet<UTPSCPPHealthSet>())
		{
			CurrentMaxHealth = HealthSet->GetMaxHealth();
		}
	}

	PlayerController->SetHealthHUD(Data.NewValue, CurrentMaxHealth);
}

void ATPSCPPCharacter::UpdateHUDHealth()
{
	PlayerController = PlayerController == nullptr ? Cast<ATPSCPPPlayerController>(GetController()) : PlayerController;
	if (!PlayerController)
	{
		return;
	}

	float CurrentHealth = 0.f;
	float CurrentMaxHealth = MaxHealth;
	if (const UAbilitySystemComponent* ASC = GetAbilitySystemComponent())
	{
		if (const UTPSCPPHealthSet* HealthSet = ASC->GetSet<UTPSCPPHealthSet>())
		{
			CurrentHealth = HealthSet->GetHealth();
			CurrentMaxHealth = HealthSet->GetMaxHealth();
		}
	}

	PlayerController->SetHealthHUD(CurrentHealth, CurrentMaxHealth);
}


void ATPSCPPCharacter::Elim()
{
	if (bEliminated) return;
	MulticastElim();

	const float Delay = GameModeRef && GameModeRef->IsRoom() ? GetDefault<URoomRules>()->RespawnSeconds : 5.f;
 GetWorldTimerManager().SetTimer(ElimTimer, this, &ATPSCPPCharacter::ElimTimerFinished, Delay);
}



void ATPSCPPCharacter::MulticastElim_Implementation()
{
	if (bEliminated) return;
	bEliminated = true;
	if (HasAuthority() || IsLocallyControlled()) SetLeanDirection(0);
	bSprintAfterStanding = false;
	SetStateTag(TPSCPPGameplayTags::State_Crouching, false);
	if (HasAuthority() && Combat)
	{
		Combat->ReleaseHeldGrenade(true, FVector::ZeroVector);
		Combat->ClearReserves();
	}

	// Stop movement and input so the eliminated character cannot keep acting
	GetCharacterMovement()->DisableMovement();
	GetCharacterMovement()->StopMovementImmediately();
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		//PC->SetIgnoreMoveInput(true);
		//PC->SetIgnoreLookInput(true);
		DisableInput(PC);
	}

	// Stop firing if the fire button was held
	if (Combat)
	{
		if (Combat->bFireButtonPressed)
		{
			Combat->FireButtonPressed(false);
		}
	}

	// Stop sprinting so the corpse does not keep the replicated sprint state.
	bIsSprinting = false;
	if (HasAuthority()) StopSprintAbility();

	// Disable capsule and child mesh collision queries so the corpse cannot block or be picked up
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (USkeletalMeshComponent* CustomMeshComponent = GetCustomMesh())
	{
		CustomMeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	if ((HasAuthority() || IsLocallyControlled()) && (FirstPersonWeapon || bPendingADS || bADSFirstPersonView))
	{
		bPendingADS = false;
		FinishADSView();
	}

	// Drop the equipped weapon so it falls as a physical pickup instead of floating on the ragdoll
	if (Combat)
	{
		Combat->DropEquippedWeapon();
		Combat->bCanFire = false;
	}

	// Turn the mesh into a ragdoll
	GetMesh()->SetCollisionProfileName(TEXT("Ragdoll"));
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	GetMesh()->SetSimulatePhysics(true);

	// Attach the camera boom to the mesh so the camera follows the ragdoll corpse
	CameraBoom->AttachToComponent(GetMesh(), FAttachmentTransformRules::KeepWorldTransform);

	StartDissolve();
}

void ATPSCPPCharacter::ElimTimerFinished()
{
	if (GameModeRef)
	{
		GameModeRef->RequestRespawn(this, PlayerController);
	}
}

void ATPSCPPCharacter::UpdateDissolveMaterial(float DissolveValue)
{
	for (UMaterialInstanceDynamic* MI : DissolveMIs)
	{
		if (MI)
		{
			MI->SetScalarParameterValue(DissolveParameterName, DissolveValue);
		}
	}
}

void ATPSCPPCharacter::StartDissolve()
{
	if (!DissolveCurve || !DissolveTimeline) return;

	DissolveMIs.Empty();
	for (USkeletalMeshComponent* MeshComponent : {GetMesh(), GetCustomMesh()})
	{
		if (!MeshComponent) continue;
		for (int32 Index = 0; Index < MeshComponent->GetNumMaterials(); ++Index)
		{
			DissolveMIs.Add(MeshComponent->CreateAndSetMaterialInstanceDynamic(Index));
		}

		// The component overlay is a separate draw and has no ordinary material slot.
		UMaterialInterface* Overlay = MeshComponent->GetOverlayMaterial();
		float DefaultValue;
		if (Overlay && Overlay->GetScalarParameterValue(DissolveParameterName, DefaultValue))
		{
			UMaterialInstanceDynamic* Instance = UMaterialInstanceDynamic::Create(Overlay, MeshComponent);
			MeshComponent->SetOverlayMaterial(Instance);
			DissolveMIs.Add(Instance);
		}
	}

	DissolveTrack.BindDynamic(this, &ATPSCPPCharacter::UpdateDissolveMaterial);
	DissolveTimeline->AddInterpFloat(DissolveCurve, DissolveTrack);
	DissolveTimeline->Play();
}

void ATPSCPPCharacter::PollInit()
{
	if (PlayerStateRef == nullptr)
	{
		PlayerStateRef = GetPlayerState<ATPSCPPPlayerState>();
		if (PlayerStateRef)
		{
			if (ATPSCPPPlayerController* LocalPC = Cast<ATPSCPPPlayerController>(GetController()); LocalPC && LocalPC->IsLocalController())
			{
				LocalPC->SetScoreHUD(PlayerStateRef->GetScore());
				LocalPC->SetDefeatsHUD(PlayerStateRef->Defeats);
			}
		}
	}

	// Bind the tag driven animation state once the anim instance exists (it can be recreated).
	if (USkeletalMeshComponent* MeshComponent = GetMesh())
	{
		UAnimInstance* AnimInstance = MeshComponent->GetAnimInstance();
		if (AnimInstance && AnimInstance != TagDrivenAnimInstance.Get())
		{
			TagDrivenAnimInstance = AnimInstance;

			if (UTPSCPPAnimInstance* TagDrivenAnim = Cast<UTPSCPPAnimInstance>(AnimInstance))
			{
				TagDrivenAnim->InitializeWithAbilitySystem(GetAbilitySystemComponent());
			}
		}
	}
}
