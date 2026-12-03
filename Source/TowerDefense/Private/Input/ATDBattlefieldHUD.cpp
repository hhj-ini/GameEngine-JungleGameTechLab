#include "TowerDefense/Input/ATDBattlefieldHUD.h"
#include "Core/Log/Log.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/UI/UButton.h"
#include "Engine/UI/UPanelWidget.h"
#include "Engine/UI/UUserWidget.h"
#include "Engine/UWorld.h"

namespace TowerDefense {

    DEFINE_LOG_CATEGORY_STATIC(LogBattlefieldHUD, Log, All);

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
