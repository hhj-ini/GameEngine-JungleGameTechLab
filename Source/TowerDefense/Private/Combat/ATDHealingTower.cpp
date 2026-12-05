/**
 * @file ATDHealingTower.cpp
 * @brief 치유탑 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/ATDHealingTower.h"
#include "CoreUObject/Reflection/Cast.h"
#include "TowerDefense/Combat/UAttackComponent.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Economy/ATDBase.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Economy/TowerDefenseBalance.h"
#include "TowerDefense/Input/UTDBuildingComponent.h"

#include <algorithm>
#include <array>

namespace {
    // 새 Kenney 조각 중 칠한 탑입니다. 경비탑(회색 돌)과 한눈에 구분됩니다.
    namespace HealingMesh {
        constexpr const char* Base{ "Meshes/Castle/Models/FBX format/tower-paint-base/tower-paint-base.masset" };
        constexpr const char* Mid{ "Meshes/Castle/Models/FBX format/tower-paint/tower-paint.masset" };
        constexpr const char* Top{ "Meshes/Castle/Models/FBX format/tower-top/tower-top.masset" };
    }

    constexpr std::array<TowerDefense::ATDTower::FTowerPieces, 3> HealingLevelPieces{ {
        { HealingMesh::Base, HealingMesh::Top, nullptr, nullptr },
        { HealingMesh::Base, HealingMesh::Mid, HealingMesh::Top, nullptr },
        { HealingMesh::Base, HealingMesh::Mid, HealingMesh::Mid, HealingMesh::Top },
    } };

    static_assert(HealingLevelPieces.size() == TowerDefense::Balance::HealingTowerLevels.size(), "단계 수와 조각표 수가 같아야 합니다.");
}

namespace TowerDefense {

    ATDHealingTower::ATDHealingTower() = default;

    ATDHealingTower::~ATDHealingTower() = default;

    bool ATDHealingTower::InitializeDefaultComponents() {
        if (!ATDTower::InitializeDefaultComponents()) {
            return false;
        }

        // 맵에서 이름을 바꿨다면 직렬화 값이 이 기본값을 덮습니다.
        if (TowerDefense::UTDBuildingComponent * Building{ GetBuildingComponent() }) {
            Building->SetDisplayName("치유탑");
        }

        return true;
    }

    const TowerDefense::Balance::FTowerLevelStats* ATDHealingTower::FindLevelStats(Int32 Level) const {
        return TowerDefense::Balance::FindHealingTowerLevel(Level);
    }

    const ATDTower::FTowerPieces* ATDHealingTower::FindLevelPieces(Int32 Level) const {
        if (Level < 1 || Level > static_cast<Int32>(HealingLevelPieces.size())) {
            return nullptr;
        }

        return &HealingLevelPieces[static_cast<std::size_t>(Level - 1)];
    }

    const char* ATDHealingTower::GetPowerLabel() const {
        return "치유량";
    }

    void ATDHealingTower::TickTower(float DeltaTime) {
        mHealCooldown = std::max(mHealCooldown - DeltaTime, 0.0f);

        if (mHealCooldown > 0.0f) {
            return;
        }

        const TowerDefense::UHealthComponent* Self{ GetHealthComponent() };
        const TowerDefense::UAttackComponent* Stats{ GetAttackComponent() };
        const TowerDefense::ATDGameMode* GameMode{ TowerDefense::ATDGameMode::Get(this) };

        if (Self == nullptr || Stats == nullptr || GameMode == nullptr) {
            return;
        }

        const FVector Center{ GetActorLocation() };
        bool Healed{};

        for (TowerDefense::UHealthComponent* Other : GameMode->GetCombatants()) {
            if (Other == nullptr || Other == Self || Other->GetTeam() != Self->GetTeam() || Other->IsDead() || Other->GetHP() >= Other->GetMaxHP()) {
                continue;
            }

            const Engine::AActor* Owner{ Other->GetOwner() };

            // 본진은 체력이 커서 치유하면 승패가 늘어지기만 합니다.
            if (Owner == nullptr || CoreUObject::Cast<TowerDefense::ATDBase>(Owner) != nullptr) {
                continue;
            }

            // 몸집 가장자리가 반경에 닿으면 치유합니다.
            const float Reach{ Stats->GetRange() + Other->GetHitRadius() };

            if (Owner->GetActorLocation().DistanceSquared(Center) > Reach * Reach) {
                continue;
            }

            Other->Heal(Stats->GetDamage());
            Healed = true;
        }

        if (Healed) {
            mHealCooldown = Stats->GetCooldown();
        }
    }

}
