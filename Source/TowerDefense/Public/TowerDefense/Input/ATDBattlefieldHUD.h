#pragma once

#include "Engine/AGameHUD.h"
#include "ATDBattlefieldHUD.generated.h"

namespace Engine {
    class UImage;
    class UTextBlock;
}

namespace TowerDefense {

    UCLASS()
    class ATDBattlefieldHUD final : public Engine::AGameHUD {
        GENERATED_BODY()

    public:
        void BeginPlay() override;
        void CollectHUDDrawCommands(Engine::FWidgetDrawList& OutDrawList, const FVector2& ViewportSize) const override;
        bool HandlePointerMove(const FVector2& Position, const FVector2& ViewportSize) override;
        bool HandlePointerDown(const FVector2& Position, const FVector2& ViewportSize) override;

    private:
        /** @brief Lua가 지정한 드래그 박스의 좌상단 픽셀 좌표와 폭·높이입니다. */
        UPROPERTY(Transient, Meta = (LuaWritable = "true"))
        FVector4 mSelectionRect{};

        /** @brief Lua에서 만든 선택 요약을 하단 위젯에 표시합니다. */
        bool SetSelectionInfo(const Core::FString& Text);
        bool IsOverSelectionPanel(const FVector2& Position, const FVector2& ViewportSize) const;

        UPROPERTY(Transient, Setter = SetSelectionInfo, Meta = (LuaWritable = "true"))
        Core::FString mSelectionInfo{};
        CoreUObject::TObjectRef<Engine::UTextBlock> mSelectionLabel{};
        CoreUObject::TObjectRef<Engine::UImage> mSelectionPanel{};
        CoreUObject::TObjectRef<Engine::UImage> mSelectionIcon{};
    };

}
