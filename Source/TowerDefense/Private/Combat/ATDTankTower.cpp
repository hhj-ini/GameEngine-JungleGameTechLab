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

    // 책 원본은 실제 크기(폭 0.18m, 두께 0.06m, 높이 0.24m)입니다. 몸빵답게 다른 탑(1.6m)보다 조금 넓게 키우고, 단계마다 더 키웁니다.
    // 폭/높이(m): 1단계 1.8/2.4, 2단계 2.16/2.88, 3단계 2.52/3.36
    constexpr std::array<float, 3> BookScales{ 10.0f, 12.0f, 14.0f };

    // 책 앞표지(Cover_Front)는 메시의 +Y를 봅니다. 전장 카메라는 Yaw 0이라 +X를 내려다보므로,
    // Z축으로 90도 돌려 표지가 -X(카메라 쪽)를 보게 합니다.
    constexpr float BookYawRadians{ 1.5707963f };

    static_assert(TankLevelPieces.size() == TowerDefense::Balance::TankTowerLevels.size(), "단계 수와 조각표 수가 같아야 합니다.");
    static_assert(BookScales.size() == TowerDefense::Balance::TankTowerLevels.size(), "단계 수와 크기표 수가 같아야 합니다.");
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

    float ATDTankTower::GetPieceScale(Int32 Level) const {
        const Int32 Index{ std::clamp(Level, 1, static_cast<Int32>(BookScales.size())) - 1 };
        return BookScales[static_cast<std::size_t>(Index)];
    }

    FQuat ATDTankTower::GetPieceRotation(Int32) const {
        return FQuat{ FVector{ 0.0f, 0.0f, 1.0f }, BookYawRadians };
    }

    const char* ATDTankTower::GetPowerLabel() const {
        // 공격력이 늘 0이라 강화 비교에 나오지 않습니다. 체력 변화는 HUD가 따로 보여 줍니다.
        return "공격력";
    }

    void ATDTankTower::TickTower(float) {
        // 아무것도 하지 않습니다. 맞아 주는 것이 할 일입니다.
    }

}
