/**
 * @file UProductionComponent.cpp
 * @brief 생산 대기열의 스텁 구현입니다. 대기열 추가·취소와 골드 처리를 채웠고 생산 진행·스폰은 C가 채웁니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Economy/UProductionComponent.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "Engine/AActor.h"
#include "Engine/UWorld.h"

namespace TowerDefense {

    TowerDefense::UProductionComponent::UProductionComponent() = default;

    TowerDefense::UProductionComponent::~UProductionComponent() = default;

    void TowerDefense::UProductionComponent::Tick(float DeltaTime) 
    {
        Engine::UActorComponent::Tick(DeltaTime);

        if (mQueue.empty()) 
        {
            return;
        }

        TowerDefense::ATDGameMode* GameMode{ TowerDefense::ATDGameMode::Get(GetOwner()) };

        if (GameMode == nullptr || GameMode->IsGameOver()) 
        {
            return;
        }

        // 맨 앞 주문만 시간이 줄어듭니다.
        TowerDefense::FProductionOrder& Front{ mQueue.front() };
        Front.Remaining -= DeltaTime;

        if (Front.Remaining > 0.0f) 
        {
            return;
        }

        // 스폰 도중 대기열이 바뀔 수 있으니 먼저 복사해 빼 둡니다.
        const TowerDefense::FProductionOrder Order{ Front };
        mQueue.erase(mQueue.begin());

        if (Engine::AActor * Unit{ SpawnUnit(Order) }) 
        {
            mOnUnitProduced.Broadcast(Unit);
        }
        else 
        {
            // 스폰에 실패하면 낸 골드를 돌려줍니다.
            GameMode->AddGold(Order.Cost);
        }

        mOnQueueChanged.Broadcast();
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

    Engine::AActor* UProductionComponent::SpawnUnit(const TowerDefense::FProductionOrder& Order)
    {
        Engine::AActor* Owner{ GetOwner() };
        Engine::UWorld* World{ Owner != nullptr ? Owner->GetWorld() : nullptr };

        if (World == nullptr || Order.UnitClass == nullptr) 
        {
            return nullptr;
        }

        Engine::AActor* Unit{ World->SpawnActor(Order.UnitClass) };

        if (Unit != nullptr) 
        {
            Unit->SetActorLocation(Owner->GetActorLocation() + mSpawnOffset);
        }

        return Unit;
    }

}
