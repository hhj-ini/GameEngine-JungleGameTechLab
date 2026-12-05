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
    };

    // 본진에서 고를 수 있는 병종입니다. 시대·경험치 대신 비싼 병종일수록 강합니다(체력·공격은 템플릿에 둡니다).
    // 등급: 약(피카츄·치이카와) / 중(페페·포도·고양이) / 강(히토리). 약·중·강 칸 UI가 생기기 전까지는 순서대로 돌려 고릅니다.
    inline constexpr std::array<FUnitStats, 7> ProducibleUnits{ {
        { "보병",   "AllyTemplate",      50,  5.0f  },
        { "중장병", "AllyHeavyTemplate", 150, 10.0f },
        { "페페",   "AllyPepeTemplate",   120, 8.0f  },
        { "포도",   "AllyGrapeTemplate",  120, 8.0f  },
        { "고양이", "AllyCatTemplate",    120, 8.0f  },
        { "히토리", "AllyHitoriTemplate", 250, 14.0f },
        { "치이카와", "AllyChiikawaTemplate", 50, 5.0f },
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