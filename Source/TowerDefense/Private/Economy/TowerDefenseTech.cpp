/**
 * @file TowerDefenseTech.cpp
 * @brief 타워 테크 트리 조건 검사 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Economy/TowerDefenseTech.h"
#include "CoreUObject/Reflection/FReflectionRegistry.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Economy/TowerDefenseBalance.h"

#include <string>

namespace {
    // 조건 문구에 쓸 타워 이름입니다. 건설 버튼과 같은 이름을 씁니다.
    const char* GetDisplayName(std::string_view ClassName) {
        for (const TowerDefense::Balance::FTowerKind& Kind : TowerDefense::Balance::BuildableTowers) {
            if (ClassName == Kind.ClassName) {
                return Kind.DisplayName;
            }
        }

        return "?";
    }

    void Append(Core::FString& Text, const Core::FString& Part) {
        if (!Text.empty()) {
            Text += ", ";
        }
        Text += Part;
    }
}

namespace TowerDefense::Tech {

    const FTowerTech* FindTowerTech(std::string_view ClassName) {
        for (const FTowerTech& Tech : TowerTechTree) {
            if (ClassName == Tech.ClassName) {
                return &Tech;
            }
        }

        return nullptr;
    }

    const FTowerTech* FindTowerTechByDisplayName(std::string_view DisplayName) {
        for (const TowerDefense::Balance::FTowerKind& Kind : TowerDefense::Balance::BuildableTowers) {
            if (DisplayName == Kind.DisplayName) {
                return FindTowerTech(Kind.ClassName);
            }
        }

        return nullptr;
    }

    const char* GetBranchLabel(EBranch Branch) {
        return Branch == EBranch::Support ? "방어·지원" : "공격·화력";
    }

    Core::FString GetTierLabel(const FTowerTech& Tech) {
        return "T" + std::to_string(Tech.Tier) + " · " + GetBranchLabel(Tech.Branch);
    }

    Core::FString GetMissingRequirement(const TowerDefense::ATDGameMode& Mode, std::string_view ClassName, TowerDefense::ETeam Team) {
        const FTowerTech* Tech{ FindTowerTech(ClassName) };

        if (Tech == nullptr) {
            return {};
        }

        Core::FString Missing{};

        for (const FRequirement& Requirement : Tech->Requires) {
            if (Requirement.ClassName == nullptr || Requirement.Count <= 0) {
                continue;
            }

            const CoreUObject::UClass* Class{ CoreUObject::FReflectionRegistry::FindClass(Requirement.ClassName) };
            const Int32 Have{ Mode.CountTowers(Class, Team) };

            if (Have >= Requirement.Count) {
                continue;
            }

            Core::FString Part{ GetDisplayName(Requirement.ClassName) };

            if (Requirement.Count > 1) {
                Part += " " + std::to_string(Requirement.Count) + "개 (" + std::to_string(Have) + "/" + std::to_string(Requirement.Count) + ")";
            }

            Append(Missing, Part);
        }

        if (Tech->MinTowersBuilt > 0 && Mode.GetTowersBuilt() < Tech->MinTowersBuilt) {
            Append(Missing, "타워 " + std::to_string(Tech->MinTowersBuilt) + "회 건설 (" + std::to_string(Mode.GetTowersBuilt()) + "/" + std::to_string(Tech->MinTowersBuilt) + ")");
        }

        return Missing.empty() ? Missing : Missing + " 필요";
    }

}
