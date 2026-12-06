#include "TowerDefense/Input/UTDBuildingComponent.h"
#include "TowerDefense/Combat/CombatLibrary.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Economy/ATDGameMode.h"

#include <algorithm>
#include <utility>

namespace TowerDefense {

    void UTDBuildingComponent::SetActionHandler(FActionHandler Handler) {
        mActionHandler = std::move(Handler);
    }

    void UTDBuildingComponent::SetProductionQueue(Int32 Count, Int32 Capacity, float RemainingSeconds) {
        mQueueCount = std::max(0, Count);
        mQueueFull = mQueueCount >= Capacity;
        mRemainingSeconds = mQueueCount > 0 ? std::max(0.0f, RemainingSeconds) : 0.0f;
    }

    void UTDBuildingComponent::SetCycleHandler(std::function<void()> Handler) {
        mCycleHandler = std::move(Handler);
        mCanCycle = static_cast<bool>(mCycleHandler);
    }

    void UTDBuildingComponent::SetProductionFront(const Core::FString& Name, float Seconds) {
        mQueueName = Name;
        mQueueSeconds = std::max(0.0f, Seconds);
    }

    void UTDBuildingComponent::SetProductionOption(const Core::FString& Name, Int32 Cost, float Seconds) {
        mActionName = Name;
        mActionCost = Cost;
        mProductionSeconds = Seconds;
    }

    bool UTDBuildingComponent::RequestCycle(bool Requested) {
        if (!Requested || !mCycleHandler || !IsSelectable()) {
            return false;
        }

        mCycleHandler();
        return true;
    }

    void UTDBuildingComponent::SetUpgradeState(Int32 Level, Int32 NextCost, float NextRange, float NextDamage, float NextMaxHP) {
        mLevel = Level;
        mActionCost = NextCost;
        mNextRange = NextRange;
        mNextDamage = NextDamage;
        mNextMaxHP = NextMaxHP;
    }

    void UTDBuildingComponent::SetPowerLabel(const Core::FString& Label) {
        mPowerLabel = Label;
    }

    void UTDBuildingComponent::SetDisplayName(const Core::FString& Name) {
        mDisplayName = Name;
    }

    void UTDBuildingComponent::SetConstructionState(float Progress, float RemainingSeconds) {
        mConstructionProgress = std::clamp(Progress, 0.0f, 1.0f);
        mConstructionRemaining = mConstructionProgress < 1.0f ? std::max(0.0f, RemainingSeconds) : 0.0f;
    }

    bool UTDBuildingComponent::IsSelectable() const {
        const auto* Health{Combat::FindHealth(GetOwner())};
        return Health != nullptr && Health->GetTeam() == ETeam::Ally && !Health->IsDead();
    }

    bool UTDBuildingComponent::RequestAction(bool Requested) {
        mActionResult.clear();
        const auto* Mode{ATDGameMode::Get(GetOwner())};
        if (!Requested || !IsSelectable() || Mode == nullptr || Mode->IsGameOver() || mActionCost < 0) {
            return false;
        }

        if (IsUnderConstruction()) {
            mActionResult = "건설 중";
            return false;
        }

        if (Mode->GetGold() < mActionCost) {
            mActionResult = "골드 부족";
            return false;
        }

        if (!mActionHandler) {
            mActionResult = mIsBase ? "생산 시스템 대기" : "강화 시스템 대기";
            return false;
        }

        const bool Accepted{mActionHandler(mActionResult)};
        if (!Accepted && mActionResult.empty()) {
            mActionResult = mIsBase ? "생산 거절" : "강화 거절";
        }
        return Accepted;
    }
}
