/**
 * @file TowerDefenseTech.h
 * @brief 타워 테크 트리입니다. 특정 타워를 갖고 있어야 다음 타워를 지을 수 있습니다. (소유: C)
 * @ingroup TowerDefense
 */

#pragma once

#include "Core/Types.h"
#include "TowerDefense/Core/TowerDefenseTypes.h"

#include <array>
#include <string_view>

namespace TowerDefense {
    class ATDGameMode;
}

namespace TowerDefense::Tech {

    /**
     * @brief 테크 계열입니다. 초반에 어느 쪽에 투자할지 고르게 하려고 두 갈래로 나눕니다.
     */
    enum class EBranch : Uint8 {
        Support, ///< 방어·지원: 몸빵탑 → 치유탑 → 벌레탑
        Assault, ///< 공격·화력: 경비탑 → 장판탑 → 레이저탑
    };

    /**
     * @brief 선행 건물 조건 하나입니다. ClassName 타워를 Count개 이상 "지금" 갖고 있어야 합니다.
     * @details 지은 뒤 부서지면 다시 잠깁니다(선행 건물 유지 조건). ClassName이 nullptr이면 빈 칸입니다.
     */
    struct FRequirement {
        const char* ClassName{};
        Int32 Count{ 1 };
    };

    /**
     * @brief 타워 한 종류의 테크 정보입니다.
     * @details Requires는 모두 만족해야 합니다(테크 조합 조건: 두 칸에 서로 다른 타워를 넣으면 둘 다 필요).
     *          MinTowersBuilt는 이번 판에 지금까지 지은 타워 수(부서진 것 포함) 조건입니다. 0이면 없습니다.
     */
    struct FTowerTech {
        const char* ClassName{};
        Int32 Tier{ 1 };
        EBranch Branch{ EBranch::Assault };
        std::array<FRequirement, 2> Requires{};
        Int32 MinTowersBuilt{};
    };

    // 조건 예시:
    //  - 건물 개수:  { "ATDTower", 2 }                       경비탑 2개 이상
    //  - 테크 조합:  { { "ATDHealingTower", 1 }, { "ATDPoolTower", 1 } }  치유탑과 장판탑 모두
    //  - 건설 단계:  MinTowersBuilt = 5                       이번 판에 타워를 5번 이상 지음
    inline constexpr std::array<FTowerTech, 7> TowerTechTree{ {
        // Tier 1 · 기본 방어 테크: 조건 없음
        { "ATDTower",        1, EBranch::Assault, {}, 0 },
        { "ATDTankTower",    1, EBranch::Support, {}, 0 },
        // Tier 2 · 특수 기능 테크
        { "ATDHealingTower", 2, EBranch::Support, { { { "ATDTankTower", 1 } } }, 0 },
        { "ATDPoolTower",    2, EBranch::Assault, { { { "ATDTower", 1 } } }, 0 },
        // Tier 3 · 고급 무기 테크
        { "ATDDroneTower",   3, EBranch::Support, { { { "ATDHealingTower", 1 } } }, 0 },
        { "ATDLaserTower",   3, EBranch::Assault, { { { "ATDPoolTower", 1 } } }, 0 },
        // 버프탑은 두 계열의 2단계(치유탑·장판탑)를 모두 갖춰야 열리는 합류 테크입니다(테크 조합 조건).
        // 한쪽만 파고들던 플레이어가 다른 쪽에도 투자하게 만드는 보상입니다.
        { "ATDBuffTower",    3, EBranch::Assault, { { { "ATDHealingTower", 1 }, { "ATDPoolTower", 1 } } }, 0 },
    } };

    /** @brief 클래스 이름의 테크 정보입니다. 표에 없으면 nullptr이고, 조건 없이 지을 수 있다고 봅니다. */
    const FTowerTech* FindTowerTech(std::string_view ClassName);

    /** @brief 건설 버튼 이름(Balance::BuildableTowers의 DisplayName)으로 테크 정보를 찾습니다. */
    const FTowerTech* FindTowerTechByDisplayName(std::string_view DisplayName);

    const char* GetBranchLabel(EBranch Branch);

    /** @brief 툴팁에 붙일 "T2 · 방어·지원" 같은 표시입니다. 표에 없으면 빈 문자열입니다. */
    Core::FString GetTierLabel(const FTowerTech& Tech);

    /**
     * @brief Team이 ClassName 타워를 지을 조건을 다 채웠는지 봅니다.
     * @return 다 채웠으면 빈 문자열, 아니면 "몸빵탑 필요", "경비탑 2개 필요 (1/2)"처럼 모자란 조건입니다.
     */
    Core::FString GetMissingRequirement(const TowerDefense::ATDGameMode& Mode, std::string_view ClassName, TowerDefense::ETeam Team = TowerDefense::ETeam::Ally);

}
