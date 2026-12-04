/**
 * @file UProductionComponent.cpp
 * @brief 생산 대기열의 스텁 구현입니다. 대기열 추가·취소와 골드 처리를 채웠고 생산 진행·스폰은 C가 채웁니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Economy/UProductionComponent.h"
#include "TowerDefense/Economy/ATDGameMode.h"

namespace TowerDefense {

    TowerDefense::UProductionComponent::UProductionComponent() = default;

    TowerDefense::UProductionComponent::~UProductionComponent() = default;

    void TowerDefense::UProductionComponent::Tick(float DeltaTime) {
        Engine::UActorComponent::Tick(DeltaTime);
        // TODO(C): 맨 앞 항목 Remaining 감소 → 0 이하면 GetWorld()->SpawnActor(UnitClass),
        //          본진 위치 + mSpawnOffset으로 SetActorLocation → 대기열에서 빼고
        //          mOnUnitProduced.Broadcast(유닛), mOnQueueChanged.Broadcast()
        (void)DeltaTime;
    }

    bool TowerDefense::UProductionComponent::TryQueueUnit(const CoreUObject::UClass* UnitClass, Int32 Cost, float BuildTime) {
        if (UnitClass == nullptr || static_cast<Int32>(mQueue.size()) >= mMaxQueueSize) {
            return false;
        }

        TowerDefense::ATDGameMode* GameMode{TowerDefense::ATDGameMode::Get(GetOwner())};

        if (GameMode == nullptr || GameMode->IsGameOver() || !GameMode->TrySpendGold(Cost)) {
            return false;
        }

        mQueue.push_back(TowerDefense::FProductionOrder{UnitClass, Cost, BuildTime, BuildTime});
        mOnQueueChanged.Broadcast();

        return true;
    }

    bool TowerDefense::UProductionComponent::CancelOrder(Int32 Index) {
        if (Index < 0 || Index >= static_cast<Int32>(mQueue.size())) {
            return false;
        }

        const Int32 Refund{mQueue[Index].Cost};
        mQueue.erase(mQueue.begin() + Index);

        if (TowerDefense::ATDGameMode* GameMode{TowerDefense::ATDGameMode::Get(GetOwner())}) {
            GameMode->AddGold(Refund);
        }

        mOnQueueChanged.Broadcast();

        return true;
    }

    const Core::TArray<TowerDefense::FProductionOrder>& TowerDefense::UProductionComponent::GetQueue() const {
        return mQueue;
    }

    Int32 TowerDefense::UProductionComponent::GetMaxQueueSize() const {
        return mMaxQueueSize;
    }

    TowerDefense::UProductionComponent::FQueueChangedDelegate& TowerDefense::UProductionComponent::GetOnQueueChanged() {
        return mOnQueueChanged;
    }

    TowerDefense::UProductionComponent::FUnitProducedDelegate& TowerDefense::UProductionComponent::GetOnUnitProduced() {
        return mOnUnitProduced;
    }

}
