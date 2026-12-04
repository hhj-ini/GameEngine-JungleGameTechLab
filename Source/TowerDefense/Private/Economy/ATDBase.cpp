#include "TowerDefense/Economy/ATDBase.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/Component/UStaticMeshComponent.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Economy/UProductionComponent.h"
#include "TowerDefense/Input/UTDBuildingComponent.h"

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

    void TowerDefense::ATDBase::BeginPlay() {
        Engine::AActor::BeginPlay();

        TowerDefense::UHealthComponent* Health{ GetHealthComponent() };

        if (Health == nullptr) {
            return;
        }

        // RegisterBase는 등록 순간의 Team을 읽으므로 반드시 SetTeam이 먼저입니다.
        Health->SetTeam(mBaseTeam);

        if (TowerDefense::ATDGameMode * GameMode{ TowerDefense::ATDGameMode::Get(this) }) {
            GameMode->RegisterBase(Health);
        }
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