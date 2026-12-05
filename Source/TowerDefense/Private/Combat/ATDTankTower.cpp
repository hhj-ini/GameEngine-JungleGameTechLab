/**
 * @file ATDTankTower.cpp
 * @brief 몸빵탑 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/ATDTankTower.h"
#include "TowerDefense/Economy/TowerDefenseBalance.h"
#include "TowerDefense/Input/UTDBuildingComponent.h"

#include <array>

namespace {
    // 둥근 탑들과 달리 네모난 성벽 블록을 쌓고 톱니 테두리를 얹어, 한눈에 단단한 요새로 보이게 합니다.
    namespace TankMesh {
        constexpr const char* Base{ "Meshes/Castle/Models/FBX format/wall-fortified-paint/wall-fortified-paint.masset" };
        constexpr const char* Mid{ "Meshes/Castle/Models/FBX format/wall-fortified/wall-fortified.masset" };
        constexpr const char* Top{ "Meshes/Castle/Models/FBX format/tower-edge/tower-edge.masset" };
    }

    constexpr std::array<TowerDefense::ATDTower::FTowerPieces, 3> TankLevelPieces{ {
        { TankMesh::Base, TankMesh::Top, nullptr, nullptr },
        { TankMesh::Base, TankMesh::Mid, TankMesh::Top, nullptr },
        { TankMesh::Base, TankMesh::Mid, TankMesh::Mid, TankMesh::Top },
    } };

    static_assert(TankLevelPieces.size() == TowerDefense::Balance::TankTowerLevels.size(), "단계 수와 조각표 수가 같아야 합니다.");
}

namespace TowerDefense {

    ATDTankTower::ATDTankTower() = default;

    ATDTankTower::~ATDTankTower() = default;

    bool ATDTankTower::InitializeDefaultComponents() {
        if (!ATDTower::InitializeDefaultComponents()) {
            return false;
        }

        // 맵에서 이름을 바꿨다면 직렬화 값이 이 기본값을 덮습니다.
        if (TowerDefense::UTDBuildingComponent * Building{ GetBuildingComponent() }) {
            Building->SetDisplayName("몸빵탑");
        }

        return true;
    }

    const TowerDefense::Balance::FTowerLevelStats* ATDTankTower::FindLevelStats(Int32 Level) const {
        return TowerDefense::Balance::FindTankTowerLevel(Level);
    }

    const ATDTower::FTowerPieces* ATDTankTower::FindLevelPieces(Int32 Level) const {
        if (Level < 1 || Level > static_cast<Int32>(TankLevelPieces.size())) {
            return nullptr;
        }

        return &TankLevelPieces[static_cast<std::size_t>(Level - 1)];
    }

    const char* ATDTankTower::GetPowerLabel() const {
        // 공격력이 늘 0이라 강화 비교에 나오지 않습니다. 체력 변화는 HUD가 따로 보여 줍니다.
        return "공격력";
    }

    void ATDTankTower::TickTower(float) {
        // 아무것도 하지 않습니다. 맞아 주는 것이 할 일입니다.
    }

}
