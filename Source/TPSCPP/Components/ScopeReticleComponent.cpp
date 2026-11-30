#include "Components/ScopeReticleComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "SceneView.h"

UScopeReticleComponent::UScopeReticleComponent()
{
    PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
    // A late weapon transform must not pull the already centered dot off the view ray.
    SetAbsolute(true, false, false);
}

void UScopeReticleComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    if (IsVisible()) AlignToViewCenter();
    Super::TickComponent(DeltaTime, TickType, TickFunction);
}

void UScopeReticleComponent::AlignToViewCenter()
{
    const APawn* Pawn = Cast<APawn>(GetOwner());
    const APlayerController* Player = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
    const ULocalPlayer* LocalPlayer = Player ? Player->GetLocalPlayer() : nullptr;
    if (!LocalPlayer || !LocalPlayer->ViewportClient || !GetAttachParent()) return;

    FSceneViewProjectionData Projection;
    if (!LocalPlayer->GetProjectionData(LocalPlayer->ViewportClient->Viewport, Projection)) return;
    // Unproject the exact clip-space center, including half-pixel centers on odd-sized viewports.
    const FMatrix Inverse = Projection.ComputeViewProjectionMatrix().InverseFast();
    const FVector4 Near = Inverse.TransformFVector4(FVector4(0, 0, 1, 1));
    const FVector4 Mid = Inverse.TransformFVector4(FVector4(0, 0, 0.5, 1));
    const FVector Origin = FVector(Near) / Near.W;
    const FVector Direction = FVector(Mid) / Mid.W - Origin;

    // Preserve the ocular plane's X coordinate while sliding the widget along its Y/Z axes.
    const FTransform& Plane = GetAttachParent()->GetComponentTransform();
    const FVector Eye = Plane.InverseTransformPosition(Origin);
    const FVector Ray = Plane.InverseTransformVector(Direction);
    if (Ray.X <= UE_SMALL_NUMBER) return;
    const double Distance = (ApertureCenter.X - Eye.X) / Ray.X;
    SetWorldLocation(Plane.TransformPosition(Eye + Distance * Ray));

    if (UMaterialInstanceDynamic* Material = GetMaterialInstance())
    {
        const FVector CenterInWidget = GetComponentTransform().InverseTransformPosition(Plane.TransformPosition(ApertureCenter));
        const FVector2D Size = GetDrawSize();
        // The widget quad maps UV to its local -Y and -Z axes.
        const FVector2D CenterUV = GetPivot() - FVector2D(CenterInWidget.Y, CenterInWidget.Z) / Size;
        const double RadiusUV = ApertureRadius / (GetRelativeScale3D().Y * Size.X);
        Material->SetVectorParameterValue(TEXT("ApertureClip"), FLinearColor(CenterUV.X, CenterUV.Y, RadiusUV, 0.f));
    }
}
