#pragma once

#include "Core/Types.h"

#include <array>
#include <cstddef>

namespace TowerDefense::Balance 
{

    struct FTowerLevelStats 
    {
        Int32 UpgradeCost{};
        float Range{};
        float Damage{};
        float Cooldown{};
        // 맵에 정한 1단계 최대 체력에 곱하는 배율입니다.
        float MaxHPScale{ 1.0f };
    };

    inline constexpr Int32 TowerBuildCost{ 100 };


    inline constexpr std::array<FTowerLevelStats, 3> TowerLevels{ {
        { 0,   6.0f, 10.0f, 1.0f,  1.0f },
        { 60,  8.0f, 16.0f, 0.9f,  1.4f },
        { 120, 9.0f, 25.0f, 0.75f, 1.8f },
    } };

    inline constexpr Int32 TowerMaxLevel{ static_cast<Int32>(TowerLevels.size()) };

    
    inline const FTowerLevelStats* FindTowerLevel(Int32 Level) 
    {
        if (Level < 1 || Level > TowerMaxLevel) 
        {
            return nullptr;
        }

        return &TowerLevels[static_cast<std::size_t>(Level - 1)];
    }

    // 치유탑 단계입니다. Damage는 한 번에 채우는 체력, Cooldown은 치유 간격(초)으로 읽습니다.
    inline constexpr std::array<FTowerLevelStats, 3> HealingTowerLevels{ {
        { 0,   5.0f, 8.0f,  1.0f, 1.0f },
        { 70,  6.0f, 14.0f, 1.0f, 1.4f },
        { 140, 7.0f, 22.0f, 1.0f, 1.8f },
    } };

    static_assert(HealingTowerLevels.size() == TowerLevels.size(), "타워 종류마다 단계 수가 같아야 합니다.");

    inline const FTowerLevelStats* FindHealingTowerLevel(Int32 Level)
    {
        if (Level < 1 || Level > TowerMaxLevel)
        {
            return nullptr;
        }

        return &HealingTowerLevels[static_cast<std::size_t>(Level - 1)];
    }

    struct FTowerKind
    {
        const char* DisplayName{};
        // 설치할 때 만들 ATDTower 계열 클래스 이름입니다.
        const char* ClassName{};
        Int32 Cost{};
        // 설치 미리보기에 그릴 사거리입니다. 1단계 Range와 같게 둡니다.
        float PreviewRange{};
    };

    // 건설 버튼으로 고를 수 있는 타워입니다. 첫 칸이 기본입니다.
    inline constexpr std::array<FTowerKind, 2> BuildableTowers{ {
        { "경비탑", "ATDTower",        TowerBuildCost, 6.0f },
        { "치유탑", "ATDHealingTower", 120,            5.0f },
    } };

    inline constexpr Int32 BuildableTowerCount{ static_cast<Int32>(BuildableTowers.size()) };

    inline const FTowerKind* FindBuildableTower(Int32 Index)
    {
        if (Index < 0 || Index >= BuildableTowerCount)
        {
            return nullptr;
        }

        return &BuildableTowers[static_cast<std::size_t>(Index)];
    }

    struct FUnitStats
    {
        const char* DisplayName{};
        // 맵에 IsSpawnTemplate을 켜 두고 이 이름을 준 ATDUnit의 체력·공격을 본뜹니다.
        const char* TemplateName{};
        Int32 Cost{};
        float BuildTime{};
    };

    // 본진에서 고를 수 있는 병종입니다. 시대·경험치 대신 비싼 병종일수록 강합니다(체력·공격은 템플릿에 둡니다).
    inline constexpr std::array<FUnitStats, 2> ProducibleUnits{ {
        { "보병",   "AllyTemplate",      50,  5.0f  },
        { "중장병", "AllyHeavyTemplate", 150, 10.0f },
    } };

    inline constexpr Int32 ProducibleUnitCount{ static_cast<Int32>(ProducibleUnits.size()) };

    inline const FUnitStats* FindProducibleUnit(Int32 Index)
    {
        if (Index < 0 || Index >= ProducibleUnitCount)
        {
            return nullptr;
        }

        return &ProducibleUnits[static_cast<std::size_t>(Index)];
    }

}