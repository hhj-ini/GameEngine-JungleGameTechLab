#pragma once

#include <functional>
#include "Engine/Component/UActorComponent.h"
#include "UTDBuildingComponent.generated.h"

namespace TowerDefense {

    /** @brief 아군 본진·타워가 선택 HUD에 제공하는 상태와 생산·강화 요청입니다. */
    UCLASS()
    class UTDBuildingComponent : public Engine::UActorComponent {
        GENERATED_BODY()

    public:
        /** @brief 담당 시스템이 비용·대상을 다시 검사하고, 실패하면 거절 사유를 채웁니다. */
        using FActionHandler = std::function<bool(Core::FString&)>;

        void SetActionHandler(FActionHandler Handler);
        /** @brief 현재 생산 중인 한 기를 포함한 전체 수량과 그 한 기의 남은 시간을 HUD에 전달합니다. */
        void SetProductionQueue(Int32 Count, float RemainingSeconds);
        /** @brief 다음 단계에서 제공하는 수치만 표시합니다. 음수인 항목은 비교에서 빠집니다. */
        void SetUpgradeState(Int32 Level, Int32 NextCost, float NextRange = -1.0f, float NextDamage = -1.0f);
        bool IsSelectable() const;
        bool TrySelect(bool Selected) { return Selected && IsSelectable(); }
        bool RequestAction(bool Requested);

    private:
        UPROPERTY(Edit, Serialize, Category = "Building", Meta = (LuaReadable = "true"))
        bool mIsBase{};

        UPROPERTY(Transient, ReadOnly, Getter = IsSelectable, Meta = (LuaReadable = "true"))
        bool mSelectable{};

        UPROPERTY(Edit, Serialize, Category = "Building", Meta = (LuaReadable = "true"))
        Core::FString mDisplayName{"타워"};

        /** @brief 본진은 생산 병종명, 타워는 강화 동작의 표시명입니다. */
        UPROPERTY(Edit, Serialize, Category = "Building", Meta = (LuaReadable = "true"))
        Core::FString mActionName{"업그레이드"};

        /** @brief 다음 생산·강화 비용입니다. 음수면 제공할 동작이 없습니다. */
        UPROPERTY(Edit, Serialize, Category = "Building", Meta = (LuaReadable = "true"))
        Int32 mActionCost{-1};

        UPROPERTY(Edit, Serialize, Category = "Building", Meta = (LuaReadable = "true"))
        Int32 mLevel{1};

        UPROPERTY(Edit, Serialize, Category = "Building", Meta = (LuaReadable = "true"))
        float mNextRange{-1.0f};

        UPROPERTY(Edit, Serialize, Category = "Building", Meta = (LuaReadable = "true"))
        float mNextDamage{-1.0f};

        UPROPERTY(Edit, Serialize, Category = "Building", Meta = (LuaReadable = "true"))
        float mProductionSeconds{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Int32 mQueueCount{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        float mRemainingSeconds{};

        UPROPERTY(Transient, Setter = TrySelect, Meta = (LuaWritable = "true"))
        bool mSelectionRequested{};

        UPROPERTY(Transient, Setter = RequestAction, Meta = (LuaWritable = "true"))
        bool mActionRequested{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Core::FString mActionResult{};

        FActionHandler mActionHandler{};
    };
}
