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
    };

    inline constexpr Int32 TowerBuildCost{ 100 };

    
    inline constexpr std::array<FTowerLevelStats, 3> TowerLevels{ {
        { 0,   6.0f, 10.0f, 1.0f  },
        { 60,  8.0f, 16.0f, 0.9f  },
        { 120, 9.0f, 25.0f, 0.75f },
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

    struct FUnitStats
    {
        const char* DisplayName{};
        // 맵에 IsSpawnTemplate을 켜 두고 이 이름을 준 ATDUnit의 체력·공격을 본뜹니다.
        const char* TemplateName{};
        Int32 Cost{};
        float BuildTime{};
        Int32 Footprint{};
        const char* Icon{};
        const char* Portrait{};
    };

    // 본진에서 고를 수 있는 병종입니다. 시대·경험치 대신 비싼 병종일수록 강합니다(체력·공격은 템플릿에 둡니다).
    inline constexpr std::array<FUnitStats, 2> ProducibleUnits{ {
        { "기본 병사", "AllyTemplate",       50,  5.0f, 1, "UI/Icons/Infantry.png", "UI/Portraits/Infantry.png" },
        { "중갑병",    "AllyHeavyTemplate", 150, 10.0f, 2, "UI/Icons/HeavyInfantry.png", "UI/Portraits/HeavyInfantry.png" },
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
