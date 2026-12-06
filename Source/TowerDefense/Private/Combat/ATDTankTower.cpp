/**
 * @file ATDTankTower.cpp
 * @brief 몸빵탑 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/ATDTankTower.h"
#include "TowerDefense/Economy/TowerDefenseBalance.h"
#include "TowerDefense/Input/UTDBuildingComponent.h"

#include <algorithm>
#include <array>

namespace {
    // 책(Real-Time Rendering 4e) 메시 하나를 씁니다. 단계가 올라도 모양은 같고 크기만 커집니다.
    constexpr const char* BookMesh{ "Meshes/tower/RealTimeRendering_4e/RealTimeRendering_4e.masset" };

    constexpr std::array<TowerDefense::ATDTower::FTowerPieces, 3> TankLevelPieces{ {
        { BookMesh, nullptr, nullptr, nullptr },
        { BookMesh, nullptr, nullptr, nullptr },
        { BookMesh, nullptr, nullptr, nullptr },
    } };

    // 다른 타워(2배)보다 더 커 보이게 원래 크기의 3배로 키운 값입니다.
    // 예전 10.5배에서 책 폭이 2m 안이었으므로, 31.5배에서는 6m 안에 들어옵니다.
    constexpr std::array<float, 3> BookScales{ 27.0f, 29.25f, 31.5f };
    // 최고 단계 책이 다 들어가는 바닥 크기(m)입니다. 건설 격자 3 × 3칸입니다.
    constexpr float BookFootprintSize{ 6.0f };

    static_assert(TankLevelPieces.size() == TowerDefense::Balance::TankTowerLevels.size(), "단계 수와 조각표 수가 같아야 합니다.");
    static_assert(BookScales.size() == TowerDefense::Balance::TankTowerLevels.size(), "단계 수와 크기표 수가 같아야 합니다.");
}

namespace TowerDefense {

    ATDTankTower::ATDTankTower() = default;

    ATDTankTower::~ATDTankTower() = default;

    bool ATDTankTower::GetLevelLayout(Int32 Level, FLevelLayout& Out) const {
        if (!ATDTower::GetLevelLayout(Level, Out)) return false;
        // 책 메시의 앞표지(Cover_Front)는 +Y를 향합니다. 게임 맵(MapGame·Map_Blood) 카메라는 Yaw -90으로 -Y를 보므로,
        // 돌리지 않아야 앞표지가 카메라 쪽(+Y)을 봅니다. 미리보기와 완성된 탑이 이 값을 함께 씁니다.
        Out[0].Yaw = 0.0f;
        return true;
    }

    float ATDTankTower::GetFootprintSize() const {
        return BookFootprintSize;
    }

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

    const char* ATDTankTower::GetEnemyMeshPath() const {
        // 적 팀은 같은 크기로 만든 SF 메시를 씁니다. Tools/generate_scifi_towers.ps1로 만듭니다.
        return "Meshes/SciFi/SM_SciFi_Tank.masset";
    }

    const ATDTower::FTowerPieces* ATDTankTower::FindLevelPieces(Int32 Level) const {
        if (Level < 1 || Level > static_cast<Int32>(TankLevelPieces.size())) {
            return nullptr;
        }

        return &TankLevelPieces[static_cast<std::size_t>(Level - 1)];
    }

    float ATDTankTower::GetPieceScale(Int32 Level) const {
        const Int32 Index{ std::clamp(Level, 1, static_cast<Int32>(BookScales.size())) - 1 };
        return BookScales[static_cast<std::size_t>(Index)];
    }

    const char* ATDTankTower::GetPowerLabel() const {
        // 공격력이 늘 0이라 강화 비교에 나오지 않습니다. 체력 변화는 HUD가 따로 보여 줍니다.
        return "공격력";
    }

    void ATDTankTower::TickTower(float) {
        // 아무것도 하지 않습니다. 맞아 주는 것이 할 일입니다.
    }

}
