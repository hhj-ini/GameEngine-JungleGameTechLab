/**
 * @file ATDHealingTower.cpp
 * @brief 치유탑 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/ATDHealingTower.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/UWorld.h"
#include "TowerDefense/Combat/ATDHealField.h"
#include "TowerDefense/Combat/UAttackComponent.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Economy/ATDBase.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Economy/TowerDefenseBalance.h"
#include "TowerDefense/Input/UTDBuildingComponent.h"

#include <algorithm>
#include <array>

namespace {
    // 아이스 아메리카노 컵 메시 하나를 씁니다. 단계가 올라도 모양은 같고 크기만 커집니다.
    constexpr const char* CupMesh{ "Meshes/tower/iced_americano_cup_lowpoly/iced_americano_cup_lowpoly.masset" };

    constexpr std::array<TowerDefense::ATDTower::FTowerPieces, 3> HealingLevelPieces{ {
        { CupMesh, nullptr, nullptr, nullptr },
        { CupMesh, nullptr, nullptr, nullptr },
        { CupMesh, nullptr, nullptr, nullptr },
    } };

    // 빨대까지 포함한 높이를 3.0~4.0m로 맞춥니다.
    constexpr std::array<float, 3> CupScales{ 18.75f, 21.75f, 24.75f };

    static_assert(HealingLevelPieces.size() == TowerDefense::Balance::HealingTowerLevels.size(), "단계 수와 조각표 수가 같아야 합니다.");
    static_assert(CupScales.size() == TowerDefense::Balance::HealingTowerLevels.size(), "단계 수와 크기표 수가 같아야 합니다.");
}

namespace TowerDefense {

    ATDHealingTower::ATDHealingTower() = default;

    ATDHealingTower::~ATDHealingTower() = default;

    bool ATDHealingTower::InitializeDefaultComponents() {
        if (!ATDTower::InitializeDefaultComponents()) {
            return false;
        }

        // 맵에서 이름을 바꿨다면 직렬화 값이 이 기본값을 덮습니다.
        if (TowerDefense::UTDBuildingComponent * Building{ GetBuildingComponent() }) {
            Building->SetDisplayName("치유탑");
        }

        return true;
    }

    const TowerDefense::Balance::FTowerLevelStats* ATDHealingTower::FindLevelStats(Int32 Level) const {
        return TowerDefense::Balance::FindHealingTowerLevel(Level);
    }

    const char* ATDHealingTower::GetEnemyMeshPath() const {
        // 적 팀은 같은 크기로 만든 SF 메시를 씁니다. Tools/generate_scifi_towers.ps1로 만듭니다.
        return "Meshes/SciFi/SM_SciFi_Healing.masset";
    }

    const ATDTower::FTowerPieces* ATDHealingTower::FindLevelPieces(Int32 Level) const {
        if (Level < 1 || Level > static_cast<Int32>(HealingLevelPieces.size())) {
            return nullptr;
        }

        return &HealingLevelPieces[static_cast<std::size_t>(Level - 1)];
    }

    float ATDHealingTower::GetPieceScale(Int32 Level) const {
        const Int32 Index{ std::clamp(Level, 1, static_cast<Int32>(CupScales.size())) - 1 };
        return CupScales[static_cast<std::size_t>(Index)];
    }

    const char* ATDHealingTower::GetPowerLabel() const {
        return "치유량";
    }

    void ATDHealingTower::Tick(float DeltaTime) {
        ATDTower::Tick(DeltaTime);

        // 부서졌거나 게임이 끝나면 TickTower가 불리지 않으므로 여기서 장판을 걷습니다.
        const TowerDefense::UHealthComponent* Health{ GetHealthComponent() };
        const TowerDefense::ATDGameMode* GameMode{ TowerDefense::ATDGameMode::Get(this) };

        if (Health == nullptr || Health->IsDead() || (GameMode != nullptr && GameMode->IsGameOver())) {
            if (auto* Field{ CoreUObject::Cast<TowerDefense::ATDHealField>(mField.Get()) }) {
                Field->HideField();
            }
        }
    }

    void ATDHealingTower::EndPlay() {
        // 타워가 사라지면 장판 액터도 함께 지웁니다.
        if (Engine::AActor * Field{ mField.Get() }) {
            Field->Destroy();
        }
        mField = {};

        ATDTower::EndPlay();
    }

    void ATDHealingTower::ShowField(float Radius) {
        auto* Field{ CoreUObject::Cast<TowerDefense::ATDHealField>(mField.Get()) };

        // 처음 깔 때 장판 액터를 만듭니다.
        if (Field == nullptr) {
            Engine::UWorld* World{ GetWorld() };
            Field = World != nullptr ? CoreUObject::Cast<TowerDefense::ATDHealField>(World->SpawnActor(TowerDefense::ATDHealField::StaticClass())) : nullptr;

            if (Field == nullptr) {
                return;
            }

            mField = Field;
        }

        Field->ShowField(GetActorLocation(), Radius);
    }

    void ATDHealingTower::TickTower(float DeltaTime) {
        // 치유 장판은 탑 발밑을 중심으로 늘 깔려 있습니다. 강화로 반경(Range)이 바뀌면 크기도 따라갑니다.
        if (const TowerDefense::UAttackComponent * RangeStats{ GetAttackComponent() }) {
            ShowField(RangeStats->GetRange());
        }

        mHealCooldown = std::max(mHealCooldown - DeltaTime, 0.0f);

        if (mHealCooldown > 0.0f) {
            return;
        }

        const TowerDefense::UHealthComponent* Self{ GetHealthComponent() };
        const TowerDefense::UAttackComponent* Stats{ GetAttackComponent() };
        const TowerDefense::ATDGameMode* GameMode{ TowerDefense::ATDGameMode::Get(this) };

        if (Self == nullptr || Stats == nullptr || GameMode == nullptr) {
            return;
        }

        const FVector Center{ GetActorLocation() };
        bool Healed{};

        for (TowerDefense::UHealthComponent* Other : GameMode->GetCombatants()) {
            if (Other == nullptr || Other == Self || Other->GetTeam() != Self->GetTeam() || Other->IsDead() || Other->GetHP() >= Other->GetMaxHP()) {
                continue;
            }

            const Engine::AActor* Owner{ Other->GetOwner() };

            // 본진은 체력이 커서 치유하면 승패가 늘어지기만 합니다.
            if (Owner == nullptr || CoreUObject::Cast<TowerDefense::ATDBase>(Owner) != nullptr) {
                continue;
            }

            // 몸집 가장자리가 반경에 닿으면 치유합니다.
            const float Reach{ Stats->GetRange() + Other->GetHitRadius() };

            if (Owner->GetActorLocation().DistanceSquared(Center) > Reach * Reach) {
                continue;
            }

            Other->Heal(Stats->GetDamage());
            Healed = true;
        }

        if (Healed) {
            mHealCooldown = Stats->GetCooldown();
        }
    }

}
