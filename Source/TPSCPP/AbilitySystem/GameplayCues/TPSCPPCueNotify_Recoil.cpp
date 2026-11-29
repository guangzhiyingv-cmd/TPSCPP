#include "AbilitySystem/GameplayCues/TPSCPPCueNotify_Recoil.h"
#include "AbilitySystem/TPSCPPGameplayTags.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Camera/CameraShakeBase.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Weapon/Weapon.h"

void UTPSCPPCueNotify_Recoil::PostInitProperties()
{
	Super::PostInitProperties();
	GameplayCueTag = TPSCPPGameplayTags::Cue_Weapon_Recoil;
	GameplayCueName = GameplayCueTag.GetTagName();
}

bool UTPSCPPCueNotify_Recoil::OnExecute_Implementation(AActor* Target, const FGameplayCueParameters& Parameters) const
{
	const ACharacter* Character = Cast<ACharacter>(Target);
	const AWeapon* Weapon = Cast<AWeapon>(Parameters.SourceObject.Get());
	if (!Character || !Weapon || Character->GetNetMode() == NM_DedicatedServer) return false;

	const FWeaponData& Data = Weapon->GetWeaponData();
	UAnimInstance* Anim = Character->GetMesh()->GetAnimInstance();
	bool bPlayed = false;
	if (Anim && Data.CharacterFireMontage)
	{
		bPlayed = Anim->Montage_Play(Data.CharacterFireMontage, 1.f, EMontagePlayReturnType::MontageLength, 0.f, false) > 0.f;
	}

	APlayerController* PC = Cast<APlayerController>(Character->GetController());
	if (Data.FireCameraShake && PC && PC->IsLocalPlayerController() && PC->GetViewTarget() == Character && PC->PlayerCameraManager)
	{
		bPlayed |= PC->PlayerCameraManager->StartCameraShake(Data.FireCameraShake) != nullptr;
	}
	return bPlayed;
}
