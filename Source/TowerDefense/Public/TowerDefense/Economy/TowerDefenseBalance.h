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
        Int32 Cost{};
        float BuildTime{};
    };

    inline constexpr FUnitStats Infantry{ 50, 5.0f };

}