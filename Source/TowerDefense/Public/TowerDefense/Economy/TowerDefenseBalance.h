#pragma once

#include "Core/Types.h"

#include <algorithm>
#include <array>
#include <cmath>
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

    inline constexpr float CoachAuraRadius{10.0f};
    inline constexpr float CoachAuraAttackRate{1.25f};
    inline constexpr float CoachQuestionStunSeconds{2.0f};
    inline constexpr float CoachQuestionCooldown{4.0f};

    // 적 처치 시 기본 현상금(Bounty)에 곱하는 골드 배율입니다. 각 유닛의 Bounty 값 자체가 최종 처치 골드입니다.
    inline constexpr float KillGoldMultiplier{ 1.0f };

    // 웨이브가 진행될 때마다 아군 유닛 생산 시간을 20%씩 줄입니다(× 0.8^(Wave - 1)).
    inline constexpr float BuildTimeScalePerWave{ 0.8f };
    inline constexpr float MinUnitBuildTime{ 0.25f };

    inline float ScaleUnitBuildTime(float BaseBuildTime, Int32 WaveIndex)
    {
        const Int32 Steps{ WaveIndex > 1 ? WaveIndex - 1 : 0 };
        return std::max(MinUnitBuildTime, BaseBuildTime * std::pow(BuildTimeScalePerWave, static_cast<float>(Steps)));
    }

    inline constexpr Int32 TowerBuildCost{ 100 };

    // 설치한 타워가 다 지어지기까지 걸리는 시간(초)입니다. 건설 중에는 공격·강화하지 않고 맞으면 부서질 수 있습니다.
    inline constexpr float TowerConstructionSeconds{ 8.0f };
    // 건설을 막 시작했을 때 채워 둘 체력 비율입니다. 나머지는 진행도만큼 차오릅니다.
    inline constexpr float TowerConstructionStartHP{ 0.1f };


    inline constexpr std::array<FTowerLevelStats, 3> TowerLevels{ {
        { 0,   12.0f, 10.0f, 1.0f,  1.0f },
        { 60,  16.0f, 16.0f, 0.9f,  1.4f },
        { 120, 18.0f, 25.0f, 0.75f, 1.8f },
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
        { 0,   10.0f, 8.0f,  1.0f, 1.0f },
        { 70,  12.0f, 14.0f, 1.0f, 1.4f },
        { 140, 14.0f, 22.0f, 1.0f, 1.8f },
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

    // 자폭 벌레탑 단계입니다. Range는 적을 찾아 벌레를 내보내는 반경, Damage는 벌레 한 마리의 폭발 피해, Cooldown은 벌레 생산 간격(초)으로 읽습니다.
    inline constexpr std::array<FTowerLevelStats, 3> DroneTowerLevels{ {
        { 0,   16.0f, 30.0f, 4.0f, 1.0f },
        { 80,  18.0f, 45.0f, 3.5f, 1.4f },
        { 160, 20.0f, 65.0f, 3.0f, 1.8f },
    } };

    static_assert(DroneTowerLevels.size() == TowerLevels.size(), "타워 종류마다 단계 수가 같아야 합니다.");

    inline const FTowerLevelStats* FindDroneTowerLevel(Int32 Level)
    {
        if (Level < 1 || Level > TowerMaxLevel)
        {
            return nullptr;
        }

        return &DroneTowerLevels[static_cast<std::size_t>(Level - 1)];
    }

    // 자폭 벌레 공통 수치입니다(코드 이름은 Drone).
    inline constexpr float DroneSpeed{ 4.0f };          // m/s. 내달릴 땐 1.4배, 멈칫하는 시간을 합치면 평균 약 4m/s입니다.
    inline constexpr float DroneSplashRadius{ 1.5f };   // 폭발 반경(m)
    inline constexpr float DroneLifetime{ 15.0f };      // 표적을 못 찾으면 이 시간 뒤 사라집니다.
    inline constexpr Int32 DroneMaxActive{ 3 };         // 타워 하나가 동시에 띄우는 최대 수

    // 레이저탑 단계입니다. Damage는 초당 피해(DPS), Cooldown은 피해를 나눠 넣는 간격(초)으로 읽습니다.
    inline constexpr std::array<FTowerLevelStats, 3> LaserTowerLevels{ {
        { 0,   14.0f, 12.0f, 0.1f, 1.0f },
        { 90,  16.0f, 20.0f, 0.1f, 1.4f },
        { 170, 18.0f, 32.0f, 0.1f, 1.8f },
    } };

    static_assert(LaserTowerLevels.size() == TowerLevels.size(), "타워 종류마다 단계 수가 같아야 합니다.");

    inline const FTowerLevelStats* FindLaserTowerLevel(Int32 Level)
    {
        if (Level < 1 || Level > TowerMaxLevel)
        {
            return nullptr;
        }

        return &LaserTowerLevels[static_cast<std::size_t>(Level - 1)];
    }

    // 같은 대상을 계속 지지면 피해가 오릅니다. LaserRampSeconds 동안 붙어 있으면 LaserMaxRamp배가 되고, 대상을 바꾸면 처음부터입니다.
    inline constexpr float LaserMaxRamp{ 2.0f };
    inline constexpr float LaserRampSeconds{ 2.5f };

    // 장판탑 단계입니다. 탑을 중심으로 늘 깔린 장판입니다. Range = 장판 반경, Damage = 장판 위 초당 피해(DPS), Cooldown = 피해를 나눠 넣는 간격(초).
    inline constexpr std::array<FTowerLevelStats, 3> PoolTowerLevels{ {
        { 0,   7.0f, 8.0f,  0.25f, 1.0f },
        { 85,  8.0f, 13.0f, 0.25f, 1.4f },
        { 165, 9.0f, 20.0f, 0.25f, 1.8f },
    } };

    static_assert(PoolTowerLevels.size() == TowerLevels.size(), "타워 종류마다 단계 수가 같아야 합니다.");

    inline const FTowerLevelStats* FindPoolTowerLevel(Int32 Level)
    {
        if (Level < 1 || Level > TowerMaxLevel)
        {
            return nullptr;
        }

        return &PoolTowerLevels[static_cast<std::size_t>(Level - 1)];
    }

    // 장판 위 적은 잃은 체력 비율만큼 최대 PoolMissingHPBonus배까지 더 아프게 맞습니다(다 죽어 가는 적일수록 셉니다).
    inline constexpr float PoolMissingHPBonus{ 1.5f };

    // 몸빵탑 단계입니다. 공격하지 않고 체력만 아주 많습니다. Range·Damage·Cooldown은 쓰지 않으며, 강화하면 최대 체력만 오릅니다.
    // MaxHPScale은 1단계 기본 체력(100)에 곱합니다. 경비탑 1단계의 6배에서 시작합니다(본진은 2000).
    inline constexpr std::array<FTowerLevelStats, 3> TankTowerLevels{ {
        { 0,   0.0f, 0.0f, 1.0f, 6.0f },
        { 70,  0.0f, 0.0f, 1.0f, 9.0f },
        { 140, 0.0f, 0.0f, 1.0f, 13.0f },
    } };

    static_assert(TankTowerLevels.size() == TowerLevels.size(), "타워 종류마다 단계 수가 같아야 합니다.");

    inline const FTowerLevelStats* FindTankTowerLevel(Int32 Level)
    {
        if (Level < 1 || Level > TowerMaxLevel)
        {
            return nullptr;
        }

        return &TankTowerLevels[static_cast<std::size_t>(Level - 1)];
    }

    // 버프탑(공격력 증가탑) 단계입니다. 공격하지 않고, 반경(Range) 안 아군 타워·유닛의 피해를 키웁니다.
    // Damage = 피해 배율(1.25면 25% 증가), Cooldown = 버프를 다시 거는 간격(초)입니다.
    inline constexpr std::array<FTowerLevelStats, 3> BuffTowerLevels{ {
        { 0,   10.0f, 1.25f, 0.5f, 1.0f },
        { 90,  11.0f, 1.4f,  0.5f, 1.4f },
        { 180, 12.0f, 1.6f,  0.5f, 1.8f },
    } };

    static_assert(BuffTowerLevels.size() == TowerLevels.size(), "타워 종류마다 단계 수가 같아야 합니다.");

    inline const FTowerLevelStats* FindBuffTowerLevel(Int32 Level)
    {
        if (Level < 1 || Level > TowerMaxLevel)
        {
            return nullptr;
        }

        return &BuffTowerLevels[static_cast<std::size_t>(Level - 1)];
    }

    // 버프는 다시 걸지 않으면 이만큼 뒤에 풀립니다. 반경을 벗어난 아군은 곧 원래 피해로 돌아갑니다.
    inline constexpr float BuffLingerSeconds{ 1.0f };

    struct FTowerKind
    {
        const char* DisplayName{};
        // 설치할 때 만들 ATDTower 계열 클래스 이름입니다.
        const char* ClassName{};
        Int32 Cost{};
        // 설치 미리보기에 그릴 사거리입니다. 1단계 Range와 같게 둡니다.
        float PreviewRange{};
        const char* Icon{};
    };

    // 건설 버튼으로 고를 수 있는 타워입니다. 첫 칸이 기본입니다.
    inline constexpr std::array<FTowerKind, 7> BuildableTowers{ {
        { "경비탑",   "ATDTower",        TowerBuildCost, 12.0f, "UI/Icons/Tower.png" },
        { "치유탑",   "ATDHealingTower", 100,            10.0f, "UI/Icons/HealTower.png" },
        { "벌레탑",   "ATDDroneTower",   200,            16.0f, "UI/Icons/DroneTower.png" },
        { "레이저탑", "ATDLaserTower",   200,            14.0f, "UI/Icons/LaserTower.png" },
        { "장판탑",   "ATDPoolTower",    100,            7.0f,  "UI/Icons/PoolTower.png" },
        { "몸빵탑",   "ATDTankTower",    110,            0.0f,  "UI/Icons/TankTower.png" },
        { "버프탑",   "ATDBuffTower",    200,            10.0f, "UI/Icons/BuffTower.png" },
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

    enum class EArmyTier { Light, Medium, Heavy };

    struct FUnitStats
    {
        const char* DisplayName{};
        // 맵에 IsSpawnTemplate을 켜 두고 이 이름을 준 ATDUnit의 체력·공격을 본뜹니다.
        const char* TemplateName{};
        const char* Role{};
        Int32 Cost{};
        float BuildTime{};
        Int32 Footprint{};
        const char* Icon{};
        const char* Portrait{};
        EArmyTier Tier{EArmyTier::Light};
        const char* ShortName{};
        char TrainingKey{};
    };

    // 본진에서 고를 수 있는 병종입니다. 시대·경험치 대신 비싼 병종일수록 강합니다(체력·공격은 템플릿에 둡니다).
    inline constexpr std::array<FUnitStats, 9> ProducibleUnits{ {
        { "정글러", "AllyTemplate", "근접 전투 / 출격할 때 랩 결정",   50,  3.5f, 1, "UI/Icons/Trainee.png", "UI/Portraits/Trainee.png", EArmyTier::Light, nullptr, 'J' },
        { "피카츄", "AllyPikachuTemplate", "뭉친 적에게 자동 광역 공격",       50,  3.5f, 1, "UI/Icons/Pikachu.png", "UI/Portraits/Pikachu.png", EArmyTier::Light, nullptr, 'P' },
        { "치이카와", "AllyChiikawaTemplate", "초급 중 체력이 가장 높음", 50,  3.5f,  1, "UI/Icons/Chiikawa.png", "UI/Portraits/Chiikawa.png", EArmyTier::Light, nullptr, 'C' },
        { "페페",     "AllyPepeTemplate", "한 대상에 집중 공격",     120, 5.6f,  1, "UI/Icons/Pepe.png", "UI/Portraits/Pepe.png", EArmyTier::Medium, nullptr, 'E' },
        { "포도",     "AllyGrapeTemplate", "공격한 대상 주변까지 피해",    120, 5.6f,  1, "UI/Icons/Grape.png", "UI/Portraits/Grape.png", EArmyTier::Medium, nullptr, 'G' },
        { "오이이아 고양이", "AllyCatTemplate", "빠르게 접근해 연속 공격", 120, 5.6f, 1, "UI/Icons/Cat.png", "UI/Portraits/Cat.png", EArmyTier::Medium, "오이이아", 'O' },
        { "히토리",   "AllyHitoriTemplate", "높은 체력으로 전선 돌파",   250, 9.8f, 2, "UI/Icons/AnimalHitori.png", "UI/Portraits/AnimalHitori.png", EArmyTier::Heavy, nullptr, 'H' },
        { "코치",   "CoachTemplate", "근접 공격 / Q로 적 기절", 150, 7.0f, 2, "UI/Icons/Coach.png",   "UI/Portraits/Coach.png", EArmyTier::Heavy, nullptr, 'K' },
        { "마카우",   "AllyMacawTemplate", "긴 사거리와 강한 광역 공격", 200, 8.4f, 2, "UI/Icons/Macaw.png", "UI/Portraits/Macaw.png", EArmyTier::Heavy, nullptr, 'M' },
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
