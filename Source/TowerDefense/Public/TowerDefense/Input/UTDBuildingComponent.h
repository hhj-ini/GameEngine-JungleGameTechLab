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
        /** @brief 병종 전환 요청을 받을 쪽입니다. 등록하면 HUD에 전환 안내가 뜹니다. */
        void SetCycleHandler(std::function<void()> Handler);
        /** @brief 생산 중인 한 기를 포함한 주문 수, 대기열 한도와 남은 시간을 HUD에 전달합니다. */
        void SetProductionQueue(Int32 Count, Int32 Capacity, float RemainingSeconds);
        /** @brief 지금 생산 중인 주문의 병종명과 전체 생산 시간입니다. 대기열에 병종이 섞여도 진행률이 맞게 합니다. */
        void SetProductionFront(const Core::FString& Name, float Seconds);
        /** @brief 생산 버튼이 다음에 넣을 병종입니다. */
        void SetProductionOption(const Core::FString& Name, Int32 Cost, float Seconds);
        bool RequestCycle(bool Requested);
        /** @brief 다음 단계에서 제공하는 수치만 표시합니다. 음수인 항목은 비교에서 빠집니다. */
        void SetUpgradeState(Int32 Level, Int32 NextCost, float NextRange = -1.0f, float NextDamage = -1.0f, float NextMaxHP = -1.0f);
        /** @brief 강화 비교에서 NextDamage를 부를 이름입니다. 치유탑은 "치유량"입니다. */
        void SetPowerLabel(const Core::FString& Label);
        void SetDisplayName(const Core::FString& Name);
        /** @brief 0~1 건설 진행도와 남은 초입니다. 1 미만이면 HUD가 건설 중으로 보여 줍니다. */
        void SetConstructionState(float Progress, float RemainingSeconds);
        bool IsUnderConstruction() const { return mConstructionProgress < 1.0f; }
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

        /** @brief 다음 단계 최대 체력입니다. 음수면 강화 비교에서 빠집니다. */
        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        float mNextMaxHP{-1.0f};

        UPROPERTY(Edit, Serialize, Category = "Building", Meta = (LuaReadable = "true"))
        float mProductionSeconds{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Int32 mQueueCount{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        bool mQueueFull{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        float mRemainingSeconds{};

        UPROPERTY(Transient, Setter = TrySelect, Meta = (LuaWritable = "true"))
        bool mSelectionRequested{};

        UPROPERTY(Transient, Setter = RequestAction, Meta = (LuaWritable = "true"))
        bool mActionRequested{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Core::FString mActionResult{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Core::FString mQueueName{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        float mQueueSeconds{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        bool mCanCycle{};

        UPROPERTY(Transient, Setter = RequestCycle, Meta = (LuaWritable = "true"))
        bool mCycleRequested{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Core::FString mPowerLabel{"공격력"};

        /** @brief 0~1 건설 진행도입니다. 맵에 놓인 건물과 다 지은 건물은 1입니다. */
        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        float mConstructionProgress{1.0f};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        float mConstructionRemaining{};

        FActionHandler mActionHandler{};
        std::function<void()> mCycleHandler{};
    };
}
