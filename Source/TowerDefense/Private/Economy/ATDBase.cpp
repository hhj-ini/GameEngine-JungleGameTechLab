#include "TowerDefense/Economy/ATDBase.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/Component/UStaticMeshComponent.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Economy/UProductionComponent.h"
#include "TowerDefense/Input/UTDBuildingComponent.h"
#include "TowerDefense/Economy/TowerDefenseBalance.h"
#include "TowerDefense/Units/ATDUnit.h"

#include <utility>

namespace {
    constexpr const char* MeshComponentName{ "BaseMesh" };
    constexpr const char* HealthComponentName{ "Health" };
    constexpr const char* ProductionComponentName{ "Production" };
    constexpr const char* BuildingComponentName{ "Building" };

    constexpr float BaseMaxHP{ 2000.0f };
    constexpr float BaseHitRadius{ 3.0f };
}

namespace TowerDefense {

    TowerDefense::ATDBase::ATDBase() = default;

    TowerDefense::ATDBase::~ATDBase() = default;

    bool TowerDefense::ATDBase::InitializeDefaultComponents() {
        if (!GetComponents().empty()) {
            return false;
        }

        auto Mesh{ CoreUObject::NewObject<Engine::UStaticMeshComponent>() };
        Mesh->SetName(MeshComponentName);

        if (!AddComponent(std::move(Mesh))) {
            return false;
        }

        auto Health{ CoreUObject::NewObject<TowerDefense::UHealthComponent>() };
        Health->SetName(HealthComponentName);
        Health->SetMaxHP(BaseMaxHP);
        Health->SetHitRadius(BaseHitRadius);

        if (!AddComponent(std::move(Health))) {
            return false;
        }

        auto Production{ CoreUObject::NewObject<TowerDefense::UProductionComponent>() };
        Production->SetName(ProductionComponentName);

        if (!AddComponent(std::move(Production))) {
            return false;
        }

        auto Building{ CoreUObject::NewObject<TowerDefense::UTDBuildingComponent>() };
        Building->SetName(BuildingComponentName);

        return AddComponent(std::move(Building));
    }

    void TowerDefense::ATDBase::BeginPlay() 
    {
        Engine::AActor::BeginPlay();

        if (TowerDefense::UHealthComponent * Health{ GetHealthComponent() }) {
            Health->SetTeam(mBaseTeam);

            if (TowerDefense::ATDGameMode * GameMode{ TowerDefense::ATDGameMode::Get(this) }) {
                GameMode->RegisterBase(Health);
            }
        }

        // 생산 버튼은 아군 본진만 씁니다.
        if (mBaseTeam != TowerDefense::ETeam::Ally) {
            return;
        }

        if (TowerDefense::UTDBuildingComponent * Building{ GetBuildingComponent() }) {
            Building->SetActionHandler([this](Core::FString& Reason) { return TryProduceInfantry(Reason); });
        }
    }

    void ATDBase::Tick(float DeltaTime)
    {
        Engine::AActor::Tick(DeltaTime);

        const TowerDefense::UProductionComponent* Production{ GetProductionComponent() };
        TowerDefense::UTDBuildingComponent* Building{ GetBuildingComponent() };

        if (Production == nullptr || Building == nullptr) {
            return;
        }

        // HUD가 매 프레임 남은 시간을 읽으므로 매 Tick 갱신합니다.
        const Core::TArray<TowerDefense::FProductionOrder>& Queue{ Production->GetQueue() };
        Building->SetProductionQueue(static_cast<Int32>(Queue.size()), Queue.empty() ? 0.0f : Queue.front().Remaining);
    }

    bool TowerDefense::ATDBase::TryProduceInfantry(Core::FString& Reason) {
        Reason.clear();

        TowerDefense::UProductionComponent* Production{ GetProductionComponent() };

        if (Production == nullptr) {
            Reason = "생산 불가";
            return false;
        }

        if (static_cast<Int32>(Production->GetQueue().size()) >= Production->GetMaxQueueSize()) {
            Reason = "대기열 가득 참";
            return false;
        }

        const TowerDefense::Balance::FUnitStats& Stats{ TowerDefense::Balance::Infantry };

        if (!Production->TryQueueUnit(TowerDefense::ATDUnit::StaticClass(), Stats.Cost, Stats.BuildTime)) {
            Reason = "생산 불가";
            return false;
        }

        return true;
    }

    TowerDefense::ETeam TowerDefense::ATDBase::GetBaseTeam() const {
        return mBaseTeam;
    }

    Engine::UStaticMeshComponent* TowerDefense::ATDBase::GetMeshComponent() const {
        return static_cast<Engine::UStaticMeshComponent*>(FindDefaultComponent(Engine::UStaticMeshComponent::StaticClass(), Core::FName{ MeshComponentName }));
    }

    TowerDefense::UHealthComponent* TowerDefense::ATDBase::GetHealthComponent() const {
        return static_cast<TowerDefense::UHealthComponent*>(FindDefaultComponent(TowerDefense::UHealthComponent::StaticClass(), Core::FName{ HealthComponentName }));
    }

    TowerDefense::UProductionComponent* TowerDefense::ATDBase::GetProductionComponent() const {
        return static_cast<TowerDefense::UProductionComponent*>(FindDefaultComponent(TowerDefense::UProductionComponent::StaticClass(), Core::FName{ ProductionComponentName }));
    }

    TowerDefense::UTDBuildingComponent* TowerDefense::ATDBase::GetBuildingComponent() const {
        return static_cast<TowerDefense::UTDBuildingComponent*>(FindDefaultComponent(TowerDefense::UTDBuildingComponent::StaticClass(), Core::FName{ BuildingComponentName }));
    }
}