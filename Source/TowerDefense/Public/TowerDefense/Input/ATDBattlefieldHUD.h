#pragma once

#include "Engine/AGameHUD.h"
#include "ATDBattlefieldHUD.generated.h"

namespace TowerDefense {

    UCLASS()
    class ATDBattlefieldHUD final : public Engine::AGameHUD {
        GENERATED_BODY()

    public:
        void BeginPlay() override;
        void CollectHUDDrawCommands(Engine::FWidgetDrawList& OutDrawList, const FVector2& ViewportSize) const override;

    private:
        /** @brief Lua가 지정한 드래그 박스의 좌상단 픽셀 좌표와 폭·높이입니다. */
        UPROPERTY(Transient, Meta = (LuaWritable = "true"))
        FVector4 mSelectionRect{};
    };

}
