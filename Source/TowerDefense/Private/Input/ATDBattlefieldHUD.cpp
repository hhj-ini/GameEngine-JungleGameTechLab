#include "TowerDefense/Input/ATDBattlefieldHUD.h"
#include "Core/Log/Log.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/UI/UButton.h"
#include "Engine/UI/FWidgetDrawList.h"
#include "Engine/UI/UPanelWidget.h"
#include "Engine/UI/UUserWidget.h"
#include "Engine/UWorld.h"

#include <algorithm>

namespace TowerDefense {

    DEFINE_LOG_CATEGORY_STATIC(LogBattlefieldHUD, Log, All);

    void ATDBattlefieldHUD::CollectHUDDrawCommands(Engine::FWidgetDrawList& OutDrawList, const FVector2& ViewportSize) const {
        Engine::AGameHUD::CollectHUDDrawCommands(OutDrawList, ViewportSize);

        const float X{mSelectionRect.x}, Y{mSelectionRect.y};
        const float Width{mSelectionRect.z}, Height{mSelectionRect.w};
        if (!IsHUDVisible() || Width <= 0.0f || Height <= 0.0f) {
            return;
        }

        constexpr float Thickness{2.0f};
        const FVector4 Edge{0.475f, 0.784f, 0.439f, 1.0f};
        const float Horizontal{std::min(Thickness, Height)}, Vertical{std::min(Thickness, Width)};
        OutDrawList.AddSolidRect({X, Y, Width, Horizontal}, Edge, -1);
        OutDrawList.AddSolidRect({X, Y + Height - Horizontal, Width, Horizontal}, Edge, -1);
        OutDrawList.AddSolidRect({X, Y, Vertical, Height}, Edge, -1);
        OutDrawList.AddSolidRect({X + Width - Vertical, Y, Vertical, Height}, Edge, -1);
    }

    void ATDBattlefieldHUD::BeginPlay() {
        Engine::AGameHUD::BeginPlay();

        Engine::UUserWidget* Widget{AddWidgetFromAsset("UI/BattlefieldHUD.masset")};
        auto* Panel{Widget != nullptr ? CoreUObject::Cast<Engine::UPanelWidget>(Widget->GetRootWidget()) : nullptr};

        if (Panel == nullptr) {
            MACAW_LOG(LogBattlefieldHUD, Warning, "Cannot load the UI/BattlefieldHUD.masset widget tree.");
            return;
        }

        for (const auto& Child : Panel->GetChildren()) {
            auto* Button{CoreUObject::Cast<Engine::UButton>(Child.get())};

            if (Button == nullptr || Button->GetName() != "ClearMarkerButton") {
                continue;
            }

            const auto Marker{CoreUObject::MakeObjectRef(GetWorld()->FindActor("Move Marker"))};
            Button->GetOnClicked().Add([Marker]() {
                if (Engine::AActor* Actor{Marker.Get()}) {
                    Actor->SetVisible(false);
                    MACAW_LOG(LogBattlefieldHUD, Log, "Move marker cleared");
                }
            });
            return;
        }

        MACAW_LOG(LogBattlefieldHUD, Warning, "BattlefieldHUD is missing ClearMarkerButton.");
    }

}
