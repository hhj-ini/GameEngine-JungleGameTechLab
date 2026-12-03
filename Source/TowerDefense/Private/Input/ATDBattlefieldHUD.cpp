#include "TowerDefense/Input/ATDBattlefieldHUD.h"
#include "Core/Log/Log.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/UI/UButton.h"
#include "Engine/UI/UImage.h"
#include "Engine/UI/UTextBlock.h"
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

        bool FoundClearButton{};
        for (const auto& Child : Panel->GetChildren()) {
            const auto& Name{Child->GetName()};
            if (Name == "SelectionInfo") {
                mSelectionLabel = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UTextBlock>(Child.get()));
            } else if (Name == "SelectionPanel") {
                mSelectionPanel = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(Child.get()));
            } else if (Name == "SelectionIcon") {
                mSelectionIcon = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(Child.get()));
            }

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
            FoundClearButton = true;
        }

        if (!FoundClearButton) {
            MACAW_LOG(LogBattlefieldHUD, Warning, "BattlefieldHUD is missing ClearMarkerButton.");
        }
        SetSelectionInfo(mSelectionInfo);
    }

    bool ATDBattlefieldHUD::SetSelectionInfo(const Core::FString& Text) {
        mSelectionInfo = Text;
        using Engine::ESlateVisibility;
        const auto Visibility{Text.empty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible};
        if (auto* Label{mSelectionLabel.Get()}) {
            Label->SetText(Text);
            Label->SetVisibility(Visibility);
        }
        if (auto* Panel{mSelectionPanel.Get()}) {
            Panel->SetVisibility(Visibility);
        }
        if (auto* Icon{mSelectionIcon.Get()}) {
            Icon->SetVisibility(Icon->GetTexture() != nullptr ? Visibility : ESlateVisibility::Collapsed);
        }
        return true;
    }

    bool ATDBattlefieldHUD::IsOverSelectionPanel(const FVector2& Position, const FVector2& ViewportSize) const {
        const auto* Panel{mSelectionPanel.Get()};
        return IsHUDVisible() && Panel != nullptr && Panel->IsRendered()
            && Panel->ComputeRect({0, 0, ViewportSize.x, ViewportSize.y}).Contains(Position.x, Position.y);
    }

    bool ATDBattlefieldHUD::HandlePointerMove(const FVector2& Position, const FVector2& ViewportSize) {
        return Engine::AGameHUD::HandlePointerMove(Position, ViewportSize) || IsOverSelectionPanel(Position, ViewportSize);
    }

    bool ATDBattlefieldHUD::HandlePointerDown(const FVector2& Position, const FVector2& ViewportSize) {
        return Engine::AGameHUD::HandlePointerDown(Position, ViewportSize) || IsOverSelectionPanel(Position, ViewportSize);
    }

}
