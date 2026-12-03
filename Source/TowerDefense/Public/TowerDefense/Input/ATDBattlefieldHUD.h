#pragma once

#include "Engine/AGameHUD.h"
#include "ATDBattlefieldHUD.generated.h"

namespace Engine {
    class UImage;
    class UTextBlock;
    class UWidget;
    class UPanelWidget;
}

namespace TowerDefense {

    UCLASS()
    class ATDBattlefieldHUD final : public Engine::AGameHUD {
        GENERATED_BODY()

    public:
        bool InitializeDefaultComponents() override;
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
        void RefreshSelection();
        bool SetBuildingInfo(const Core::FString& Text);
        bool SetStatusInfo(const Core::FString& Text);
        bool SetNotice(const Core::FString& Text);
        bool SetBuildInfo(const Core::FString& Text);
        bool SetActionInfo(const Core::FString& Text);
        bool SetBuildEnabled(bool Enabled);
        bool SetActionEnabled(bool Enabled);
        bool SetUnitActionsVisible(bool Visible);
        Engine::UWidget* FindWidget(const Core::FString& Name) const;
        void SetWidgetText(const Core::FString& Name, const Core::FString& Text);
        bool IsOverInfoPanel(const FVector2& Position, const FVector2& ViewportSize) const;

        UPROPERTY(Transient, Setter = SetSelectionInfo, Meta = (LuaWritable = "true"))
        Core::FString mSelectionInfo{};
        UPROPERTY(Transient, Setter = SetBuildingInfo, Meta = (LuaWritable = "true"))
        Core::FString mBuildingInfo{};

        UPROPERTY(Transient, Setter = SetStatusInfo, Meta = (LuaWritable = "true"))
        Core::FString mStatusInfo{};

        UPROPERTY(Transient, Setter = SetNotice, Meta = (LuaWritable = "true"))
        Core::FString mNotice{};

        UPROPERTY(Transient, Setter = SetBuildInfo, Meta = (LuaWritable = "true"))
        Core::FString mBuildInfo{};

        UPROPERTY(Transient, Setter = SetActionInfo, Meta = (LuaWritable = "true"))
        Core::FString mActionInfo{};

        UPROPERTY(Transient, Setter = SetBuildEnabled, Meta = (LuaWritable = "true"))
        bool mBuildEnabled{true};

        UPROPERTY(Transient, Setter = SetActionEnabled, Meta = (LuaWritable = "true"))
        bool mActionEnabled{true};

        UPROPERTY(Transient, Setter = SetUnitActionsVisible, Meta = (LuaWritable = "true"))
        bool mUnitActionsVisible{};

        /** @brief 버튼에서 완성된 클릭 한 건을 Lua 입력 단계로 넘깁니다. */
        UPROPERTY(Transient, Meta = (LuaReadable = "true", LuaWritable = "true"))
        Core::FString mPendingAction{};

        CoreUObject::TObjectRef<Engine::UPanelWidget> mRootPanel{};
        CoreUObject::TObjectRef<Engine::UTextBlock> mSelectionLabel{};
        CoreUObject::TObjectRef<Engine::UImage> mSelectionPanel{};
        CoreUObject::TObjectRef<Engine::UImage> mSelectionIcon{};
        CoreUObject::TObjectRef<Engine::UImage> mStatusPanel{};
        CoreUObject::TObjectRef<Engine::UImage> mNoticePanel{};
    };

}
