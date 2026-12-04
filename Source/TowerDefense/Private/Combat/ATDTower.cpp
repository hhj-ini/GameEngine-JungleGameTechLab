/**
 * @file ATDTower.cpp
 * @brief 타워 액터 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/ATDTower.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/Component/UStaticMeshComponent.h"
#include "TowerDefense/Combat/UAttackComponent.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Combat/CombatLibrary.h"
#include "TowerDefense/Economy/ATDGameMode.h"

#include <utility>

namespace {
    constexpr const char* MeshComponentName{ "TowerMesh" };
    constexpr const char* HealthComponentName{ "Health" };
    constexpr const char* AttackComponentName{ "Attack" };

    // 상대팀 getter
    TowerDefense::ETeam GetOpposingTeam(TowerDefense::ETeam Team) {
        switch (Team) {
        case TowerDefense::ETeam::Ally:
            return TowerDefense::ETeam::Enemy;
        case TowerDefense::ETeam::Enemy:
            return TowerDefense::ETeam::Ally;
        default:
            return TowerDefense::ETeam::Neutral;
        }
    }
}

namespace TowerDefense {

    TowerDefense::ATDTower::ATDTower() = default;

    TowerDefense::ATDTower::~ATDTower() = default;

    bool TowerDefense::ATDTower::InitializeDefaultComponents() {
        if (!GetComponents().empty()) {
            return false;
        }

        // 첫 번째로 붙는 씬 컴포넌트(메시)가 루트가 되어 SetActorLocation의 기준이 됩니다.
        auto Mesh{ CoreUObject::NewObject<Engine::UStaticMeshComponent>() };
        Mesh->SetName(MeshComponentName);

        if (!AddComponent(std::move(Mesh))) {
            return false;
        }

        auto Health{ CoreUObject::NewObject<TowerDefense::UHealthComponent>() };
        Health->SetName(HealthComponentName);
        Health->SetTeam(TowerDefense::ETeam::Ally);

        if (!AddComponent(std::move(Health))) {
            return false;
        }

        auto Attack{ CoreUObject::NewObject<TowerDefense::UAttackComponent>() };
        Attack->SetName(AttackComponentName);

        return AddComponent(std::move(Attack));
    }

    void ATDTower::Tick(float DeltaTime)
    {
        Engine::AActor::Tick(DeltaTime);

        const TowerDefense::ATDGameMode* GameMode{ TowerDefense::ATDGameMode::Get(this) };

        if (GameMode != nullptr && GameMode->IsGameOver()) {
            return;
        }

        TowerDefense::UHealthComponent* Health{ GetHealthComponent() };
        TowerDefense::UAttackComponent* Attack{ GetAttackComponent() };

        if (Health == nullptr || Attack == nullptr || Health->IsDead() || !Attack->CanAttack()) {
            return;
        }

        const TowerDefense::ETeam HitTeam{ GetOpposingTeam(Health->GetTeam()) };

        // 중립은 early return
        if (HitTeam == TowerDefense::ETeam::Neutral) {
            return;
        }

        // 쏘던 대상이 살아 있고 사거리 안이면 계속 쏨
        Engine::AActor* Target{ Attack->GetTarget() };
        const TowerDefense::UHealthComponent* TargetHealth{ TowerDefense::Combat::FindHealth(Target) };

        if (TargetHealth == nullptr || TargetHealth->IsDead() || !Attack->IsInRange(Target)) {
            Target = TowerDefense::Combat::FindClosestTarget(this, GetActorLocation(), Attack->GetRange(), HitTeam);
        }

        if (Target != nullptr) {
            Attack->BeginAttack(Target);
            Attack->Fire();
        }
    }

    Engine::UStaticMeshComponent* TowerDefense::ATDTower::GetMeshComponent() const {
        return static_cast<Engine::UStaticMeshComponent*>(FindDefaultComponent(Engine::UStaticMeshComponent::StaticClass(), Core::FName{ MeshComponentName }));
    }

    TowerDefense::UHealthComponent* TowerDefense::ATDTower::GetHealthComponent() const {
        return static_cast<TowerDefense::UHealthComponent*>(FindDefaultComponent(TowerDefense::UHealthComponent::StaticClass(), Core::FName{ HealthComponentName }));
    }

    TowerDefense::UAttackComponent* TowerDefense::ATDTower::GetAttackComponent() const {
        return static_cast<TowerDefense::UAttackComponent*>(FindDefaultComponent(TowerDefense::UAttackComponent::StaticClass(), Core::FName{ AttackComponentName }));
    }

}