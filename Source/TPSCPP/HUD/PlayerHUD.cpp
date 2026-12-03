#include "HUD/PlayerHUD.h"
#include "Flow/RoomRules.h"
#include "Character/TPSCPPCharacter.h"
#include "Weapon/AmmoPickup.h"
#include "Weapon/HandGrenade.h"
#include "PlayerState/TPSCPPPlayerState.h"
#include "Engine/Texture2D.h"
#include "Engine/Canvas.h"
#include "HUD/CharacterOverlay.h"
#include "HUD/WarmupOverlay.h"
#include "HUD/PostMatchOverlay.h"

void APlayerHUD::DrawHUD()
{
	Super::DrawHUD();
	if (const auto* Pawn = Cast<ATPSCPPCharacter>(GetOwningPawn()))
	{
		const UCombatComponent* Combat = Pawn->GetCombat();
		if (Canvas && Combat && !Pawn->IsEliminated())
		{
			const auto* PS = Pawn->GetPlayerState<ATPSCPPPlayerState>();
			const auto* Grenade = Combat->GetHeldGrenade();
			const float X = Canvas->ClipX * .82f;
			const float Y = Canvas->ClipY * .82f;
			float SlotWidth, Line;
			GetTextSize(TEXT("手雷"), SlotWidth, Line);
			auto DrawLabel = [&](const FString& Text, FVector2D Position, FLinearColor Color) {
				FCanvasTextItem Item(Position, FText::FromString(Text), GEngine->GetMediumFont(), Color);
				Item.EnableShadow(FLinearColor::Black);
				Canvas->DrawItem(Item);
			};
			const auto DrawSlot = [&](int32 Index, const FString& Label, bool Active, bool Available) {
				const FLinearColor Color = Active ? FLinearColor::Yellow : Available ? FLinearColor::White : FLinearColor::Gray;
				DrawLabel(FString::Printf(TEXT("[%d] %s"), Index, *Label), FVector2D(X, Y + (Index - 1) * (Line + 2.f)), Color);
			};
			const AWeapon* Gun = Combat->GetEquippedWeapon();
			DrawSlot(1, TEXT("主武器"), Gun && Gun == Combat->GetPrimaryWeapon(), Combat->GetPrimaryWeapon() != nullptr);
			DrawSlot(2, TEXT("副武器"), Gun && Gun == Combat->GetSecondaryWeapon(), Combat->GetSecondaryWeapon() != nullptr);
			if (PS)
			{
				const auto& Items = GetDefault<URoomRules>()->Throwables;
				const FString Name = Items.IsValidIndex(PS->Loadout.Throwable) ? Items[PS->Loadout.Throwable].Label : TEXT("未装备");
				DrawSlot(3, FString::Printf(TEXT("%s ×%d"), *Name, PS->ThrowableRemaining), Grenade != nullptr, PS->ThrowableRemaining > 0);
			}
			if (Grenade)
			{
				const FString Hint = Grenade->HasFuse() ? FString::Printf(TEXT("%.1f s"), Grenade->RemainingSeconds()) : Grenade->IsArmed() ? TEXT("松开投出") : TEXT("按住左键，松开投出");
				float Width, Height;
				GetTextSize(Hint, Width, Height);
				DrawLabel(Hint, FVector2D((Canvas->ClipX - Width) * .5f, Canvas->ClipY * .54f), FLinearColor::White);
			}
		}
		if (Canvas && Combat && !Combat->GetOverlappingWeapon())
		{
			if (const AAmmoPickup* Box = Combat->FindAmmoPickup())
			{
				const FText Type = StaticEnum<EAmmoType>()->GetDisplayNameTextByValue(static_cast<int64>(Box->AmmoType));
				const FText Prompt = FText::Format(NSLOCTEXT("Ammo", "Pickup", "F - Pick up {0} ammo  x{1}"), Type, FText::AsNumber(Box->Quantity));
				const FString Label = Prompt.ToString();
				float Width, Height;
				GetTextSize(Label, Width, Height);
				DrawText(Label, FLinearColor::White, (Canvas->ClipX - Width) * .5f, Canvas->ClipY * .65f);
			}
		}
	}

	if (!bShowCrosshair || !Canvas)
	{
		return;
	}
	const FVector2D Center(Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f);

	if (const auto* Pawn = Cast<ATPSCPPCharacter>(GetOwningPawn()); Pawn && Pawn->IsWeaponObstructed())
	{
		const float Radius = FMath::Clamp(Canvas->ClipY * .016f, 7.f, 22.f);
		auto DrawMark = [&](FLinearColor Color, float Width)
		{
			constexpr int32 Segments = 32;
			FVector2D Previous = Center + FVector2D(Radius, 0.f);
			for (int32 Index = 1; Index <= Segments; ++Index)
			{
				const float Angle = 2.f * PI * Index / Segments;
				const FVector2D Next = Center + Radius * FVector2D(FMath::Cos(Angle), FMath::Sin(Angle));
				DrawLine(Previous.X, Previous.Y, Next.X, Next.Y, Color, Width);
				Previous = Next;
			}
			const float D = Radius * .42f;
			DrawLine(Center.X-D, Center.Y-D, Center.X+D, Center.Y+D, Color, Width);
			DrawLine(Center.X-D, Center.Y+D, Center.X+D, Center.Y-D, Color, Width);
		};
		const float Width = FMath::Max(1.5f, Radius * .15f);
		DrawMark(FLinearColor::Black, Width + 2.f);
		DrawMark(FLinearColor::White, Width);
		return;
	}

	DrawCrosshairTexture(HUDPackage.CrosshairCenter, Center, FVector2D::ZeroVector);
	DrawCrosshairTexture(HUDPackage.CrosshairLeft, Center, FVector2D(-HUDPackage.CrosshairSpread, 0.f));
	DrawCrosshairTexture(HUDPackage.CrosshairRight, Center, FVector2D(HUDPackage.CrosshairSpread, 0.f));
	DrawCrosshairTexture(HUDPackage.CrosshairTop, Center, FVector2D(0.f, -HUDPackage.CrosshairSpread));
	DrawCrosshairTexture(HUDPackage.CrosshairBottom, Center, FVector2D(0.f, HUDPackage.CrosshairSpread));
}

void APlayerHUD::BeginPlay()
{
	Super::BeginPlay();

	PlayerController = GetOwningPlayerController();
	AddCharacterOverlay();
	AddWarmupOverlay();
	AddPostMatchOverlay();
}

void APlayerHUD::AddCharacterOverlay()
{
	if (PlayerController && CharacterOverlayClass)
	{
		CharacterOverlay = CreateWidget<UCharacterOverlay>(PlayerController, CharacterOverlayClass);
		CharacterOverlay->AddToViewport();
		CharacterOverlay->SetVisibility(ESlateVisibility::Hidden);
	}
}

void APlayerHUD::AddWarmupOverlay()
{
	if (PlayerController && WarmupOverlayClass)
	{
		WarmupOverlay = CreateWidget<UWarmupOverlay>(PlayerController, WarmupOverlayClass);
		WarmupOverlay->AddToViewport();
		WarmupOverlay->SetVisibility(ESlateVisibility::Hidden);
	}
}

void APlayerHUD::AddPostMatchOverlay()
{
	if (PlayerController && PostMatchOverlayClass)
	{
		PostMatchOverlay = CreateWidget<UPostMatchOverlay>(PlayerController, PostMatchOverlayClass);
		PostMatchOverlay->AddToViewport();
		PostMatchOverlay->SetVisibility(ESlateVisibility::Hidden);
	}
}

void APlayerHUD::ShowWarmupOverlay(bool bShow)
{
	if (WarmupOverlay)
	{
		WarmupOverlay->SetVisibility(bShow ? ESlateVisibility::Visible : ESlateVisibility::Hidden);
	}
}

void APlayerHUD::ShowCharacterOverlay(bool bShow)
{
	if (CharacterOverlay)
	{
		CharacterOverlay->SetVisibility(bShow ? ESlateVisibility::Visible : ESlateVisibility::Hidden);
	}
}

void APlayerHUD::SetWarmupCountdownText(float Seconds)
{
	if (WarmupOverlay)
	{
		WarmupOverlay->SetCountdownText(Seconds);
	}
}

void APlayerHUD::ShowPostMatchOverlay(bool bShow)
{
	if (PostMatchOverlay)
	{
		PostMatchOverlay->SetVisibility(bShow ? ESlateVisibility::Visible : ESlateVisibility::Hidden);
	}
}

void APlayerHUD::SetPostMatchCountdownText(float Seconds)
{
	if (PostMatchOverlay)
	{
		PostMatchOverlay->SetCountdownText(Seconds);
	}
}

void APlayerHUD::SetPostMatchTopPlayerText(const FString& PlayerName, int32 Kills)
{
	if (PostMatchOverlay)
	{
		PostMatchOverlay->SetTopPlayerInfo(PlayerName, Kills);
	}
}

void APlayerHUD::SetShowCrosshair(bool bShow)
{
	bShowCrosshair = bShow;
}

void APlayerHUD::DrawCrosshairTexture(UTexture2D* Texture, const FVector2D& Center, const FVector2D& Offset)
{
	if (!Texture) return;

	const FVector2D TextureSize(Texture->GetSizeX(), Texture->GetSizeY());
	const FVector2D DrawPosition = Center + Offset - TextureSize * 0.5f;

	DrawTexture(
		Texture,
		DrawPosition.X,
		DrawPosition.Y,
		TextureSize.X,
		TextureSize.Y,
		0.f,
		0.f,
		1.f,
		1.f);
}
