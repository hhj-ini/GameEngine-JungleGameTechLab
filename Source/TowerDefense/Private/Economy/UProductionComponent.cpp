/**
 * @file UProductionComponent.cpp
 * @brief 생산 대기열 구현입니다. 골드 처리, 생산 진행, 유닛 스폰과 실패 시 환불을 담습니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Economy/UProductionComponent.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Units/ATDUnit.h"
#include "Core/Log/Log.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/UClass.h"
#include "Engine/AActor.h"
#include "Engine/ULevel.h"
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

    bool TowerDefense::UProductionComponent::TryQueueUnit(const CoreUObject::UClass* UnitClass, Int32 Cost, float BuildTime, const Core::FString& TemplateName) {
        if (UnitClass == nullptr || static_cast<Int32>(mQueue.size()) >= mMaxQueueSize) {
            return false;
        }

        TowerDefense::ATDGameMode* GameMode{TowerDefense::ATDGameMode::Get(GetOwner())};

        if (GameMode == nullptr || GameMode->IsGameOver() || !GameMode->TrySpendGold(Cost)) {
            return false;
        }

        mQueue.push_back(TowerDefense::FProductionOrder{UnitClass, Cost, BuildTime, BuildTime, TemplateName});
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

        // ATDUnit은 맵의 템플릿을 본떠 만듭니다. 그냥 SpawnActor하면 메시·애니·명령 받기가 비어 보이지도, 클릭되지도 않습니다.
        // 순서는 웨이브 스포너와 같습니다: 지연 스폰 → 위치 → 템플릿 복사 → FinishSpawning(여기서 BeginPlay).
        if (Order.UnitClass->IsChildOf(TowerDefense::ATDUnit::StaticClass()))
        {
            // 병종마다 다른 템플릿을 본뜹니다. 주문에 이름이 없으면 기본 템플릿입니다.
            const Core::FString& TemplateName{ Order.TemplateName.empty() ? mUnitTemplateName : Order.TemplateName };
            const TowerDefense::ATDUnit* Template{ FindUnitTemplate(TemplateName) };

            if (Template == nullptr)
            {
                UE_LOG(LogTemp, Warning, "[Production] {}: template '{}' not found", Owner->GetName(), TemplateName);
                return nullptr;
            }

            auto* Unit{ CoreUObject::Cast<TowerDefense::ATDUnit>(World->SpawnActorDeferred(Order.UnitClass)) };

            if (Unit == nullptr)
            {
                return nullptr;
            }

            Unit->SetActorLocation(Owner->GetActorLocation() + mSpawnOffset);
            Unit->CopySpawnSettingsFrom(*Template);
            Unit->FinishSpawning();
            UE_LOG(LogTemp, Log, "[Production] {}: produced {} from {}", Owner->GetName(), Unit->GetName(), TemplateName);
            return Unit;
        }

        Engine::AActor* Unit{ World->SpawnActor(Order.UnitClass) };

        if (Unit != nullptr)
        {
            Unit->SetActorLocation(Owner->GetActorLocation() + mSpawnOffset);
        }

        return Unit;
    }

    const TowerDefense::ATDUnit* UProductionComponent::FindUnitTemplate(const Core::FString& Name) const
    {
        const Engine::AActor* Owner{ GetOwner() };
        const Engine::UWorld* World{ Owner != nullptr ? Owner->GetWorld() : nullptr };

        if (World == nullptr || World->GetPersistentLevel() == nullptr)
        {
            return nullptr;
        }

        for (const auto& Actor : World->GetPersistentLevel()->GetActors())
        {
            const auto* Unit{ CoreUObject::Cast<TowerDefense::ATDUnit>(Actor.get()) };

            if (Unit != nullptr && Unit->IsSpawnTemplate() && Unit->GetName() == Name)
            {
                return Unit;
            }
        }

        return nullptr;
    }

}
