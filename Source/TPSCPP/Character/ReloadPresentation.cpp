#include "Character/TPSCPPCharacter.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Weapon/Weapon.h"

float ATPSCPPCharacter::GetActiveReloadPosition() const
{
	const UAnimInstance* Anim = GetMesh()->GetAnimInstance();
	const UAnimMontage* Montage = ActiveReloadMontage.Get();
	return Anim && Montage && Anim->Montage_IsPlaying(Montage) ? Anim->Montage_GetPosition(Montage) : -1.f;
}

void ATPSCPPCharacter::PlayReloadMontage(bool bPlay, float ReloadTime, float StartPosition)
{
	USkeletalMeshComponent* MeshComponent = GetMesh();
	UAnimInstance* MeshAnimInstance = MeshComponent ? MeshComponent->GetAnimInstance() : nullptr;
	UAnimMontage* MontageToPlay = bPlay ? GetReloadMontage() : nullptr;
	if (!MeshAnimInstance || (bPlay && !MontageToPlay))
	{
		return;
	}

	if (bPlay)
	{
		const AWeapon* Weapon = Combat ? Combat->GetEquippedWeapon() : nullptr;
		const float PlayRate = Weapon ? Weapon->GetReloadPlayRate(*MontageToPlay, ReloadTime) :
			MontageToPlay->GetSectionLength(0) / FMath::Max(ReloadTime, .01f);
		MeshAnimInstance->Montage_Play(MontageToPlay, PlayRate, EMontagePlayReturnType::MontageLength, StartPosition);
		ActiveReloadMontage = MontageToPlay;
	}
	else
	{
		// Switching weapons cancels the reload, so the equipped weapon (and therefore the resolved
		// montage) may already have changed: stop the montage this character actually started instead
		// of every montage on the mesh.
		if (UAnimMontage* StartedMontage = ActiveReloadMontage.Get())
		{
			MeshAnimInstance->Montage_Stop(0.1f, StartedMontage);
		}
		ActiveReloadMontage = nullptr;
	}
}

void ATPSCPPCharacter::MulticastPlayReloadMontage_Implementation(bool bPlay, float ReloadTime)
{
	// The owning client plays its predicted start itself, but every machine (including it) has to
	// receive the stop so a reload cancelled by the server ends everywhere at the same time.
	if (bPlay && !HasAuthority() && IsLocallyControlled())
	{
		return;
	}

	if (!bPlay) bPredictedReloading = false;
	PlayReloadMontage(bPlay, ReloadTime);
}

void ATPSCPPCharacter::MulticastFinishShellReload_Implementation(AWeapon* Weapon)
{
	if (!Weapon || !Combat || Combat->GetEquippedWeapon() != Weapon) return;
	UAnimMontage* Montage = ActiveReloadMontage.Get();
	UAnimInstance* Anim = GetMesh()->GetAnimInstance();
	if (!Anim || !Montage || !Anim->Montage_IsPlaying(Montage)) return;
	const FName Seat(TEXT("Seat"));
	Anim->Montage_SetNextSection(Seat, TEXT("Finish"), Montage);
	// A predicted owner can already be on the next loop when the final seat arrives.
	if (Anim->Montage_GetCurrentSection(Montage) != Seat)
	{
		Anim->Montage_JumpToSection(Seat, Montage);
	}
}
