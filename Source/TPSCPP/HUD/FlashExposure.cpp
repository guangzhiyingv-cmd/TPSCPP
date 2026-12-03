#include "HUD/PlayerHUD.h"
#include "PlayerController/TPSCPPPlayerController.h"
#include "Engine/Canvas.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Components/SceneCaptureComponent2D.h"
#include "GameFramework/GameStateBase.h"
#include "Character/TPSCPPCharacter.h"
#include "Camera/PlayerCameraManager.h"

void ATPSCPPPlayerController::ClientFlashExposure_Implementation(double Start, float Strength, float Duration)
{
	if (auto *HUD = Cast<APlayerHUD>(GetHUD()))
		HUD->ReceiveFlash(Start, Strength, Duration);
}
float APlayerHUD::GetFlashIntensity() const
{
	const auto *Pawn = Cast<ATPSCPPCharacter>(GetOwningPawn());
	if (!Pawn || Pawn != ExposedPawn.Get() || Pawn->IsEliminated() || FlashDuration <= 0.f)
		return 0.f;
	const auto *GS = GetWorld()->GetGameState();
	const float T = FMath::Clamp(
	    float((GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds()) - FlashStart) / FlashDuration, 0.f,
	    1.f);
	return FlashStrength * (1.f - FMath::SmoothStep(.09f, 1.f, T));
}
void APlayerHUD::ReceiveFlash(double Start, float Strength, float Duration)
{
	auto *PC = GetOwningPlayerController();
	if (!PC || !PC->PlayerCameraManager || !GetOwningPawn() || Strength < GetFlashIntensity())
		return;
	FlashStart = Start;
	FlashStrength = Strength;
	FlashDuration = Duration * FMath::Lerp(.3f, 1.f, Strength);
	ExposedPawn = GetOwningPawn();
	if (!FApp::CanEverRender() || FParse::Param(FCommandLine::Get(), TEXT("nullrhi")))
		return;
	int32 W = 0, H = 0;
	PC->GetViewportSize(W, H);
	if (W <= 0 || H <= 0)
		return;
	const int32 TargetHeight = FMath::Clamp(FMath::RoundToInt(448.f * H / W), 128, 768);
	if (!RetinalImage || RetinalImage->SizeY != TargetHeight)
	{
		RetinalImage = NewObject<UTextureRenderTarget2D>(this);
		RetinalImage->RenderTargetFormat = RTF_RGBA8_SRGB;
		RetinalImage->InitAutoFormat(448, TargetHeight);
	}
	auto *Capture = NewObject<USceneCaptureComponent2D>(this);
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	Capture->TextureTarget = RetinalImage;
	Capture->SetCameraView(PC->PlayerCameraManager->GetCameraCacheView());
	Capture->RegisterComponent();
	Capture->CaptureScene();
	Capture->DestroyComponent();
}
void APlayerHUD::PostRender()
{
	Super::PostRender();
	const float Intensity = GetFlashIntensity();
	if (!Canvas || Intensity <= 0.f)
		return;
	float Phase = 1.f - Intensity / FMath::Max(.001f, FlashStrength);
	if (RetinalImage)
		DrawTexture(RetinalImage, 0, 0, Canvas->ClipX, Canvas->ClipY, 0, 0, 1, 1,
		            FLinearColor(.76f, .81f, .90f, Intensity * .82f));
	DrawRect(FLinearColor(1, .976f, .915f, Intensity * (1.f - FMath::SmoothStep(.04f, .83f, Phase))), 0, 0,
	         Canvas->ClipX, Canvas->ClipY);
}
