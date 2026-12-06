/**
 * @file ATDBuffTower.cpp
 * @brief 버프탑 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/ATDBuffTower.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/UWorld.h"
#include "TowerDefense/Combat/ATDBuffField.h"
#include "TowerDefense/Combat/CombatLibrary.h"
#include "TowerDefense/Combat/UAttackComponent.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Economy/ATDBase.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Economy/TowerDefenseBalance.h"
#include "TowerDefense/Input/UTDBuildingComponent.h"

#include <algorithm>
#include <array>

namespace {
    // 초코 그린티 블렌디드 컵 메시 하나를 씁니다. 단계가 올라도 모양은 같고 크기만 커집니다.
    constexpr const char* DrinkMesh{ "Meshes/tower/choco_greentea_blended_lowpoly/choco_greentea_blended_lowpoly.masset" };

    constexpr std::array<TowerDefense::ATDTower::FTowerPieces, 3> BuffLevelPieces{ {
        { DrinkMesh, nullptr, nullptr, nullptr },
        { DrinkMesh, nullptr, nullptr, nullptr },
        { DrinkMesh, nullptr, nullptr, nullptr },
    } };

    // 컵 원본은 실제 크기(폭 0.1m, 높이 0.2m)입니다. 1단계 폭이 다른 탑(1.6m)과 비슷하도록 키우고, 단계마다 더 키웁니다.
    // 폭/높이(m): 1단계 1.5/3.0, 2단계 1.75/3.5, 3단계 2.0/4.0
    constexpr std::array<float, 3> DrinkScales{ 22.5f, 26.25f, 30.0f };

    static_assert(BuffLevelPieces.size() == TowerDefense::Balance::BuffTowerLevels.size(), "단계 수와 조각표 수가 같아야 합니다.");
    static_assert(DrinkScales.size() == TowerDefense::Balance::BuffTowerLevels.size(), "단계 수와 크기표 수가 같아야 합니다.");
}

namespace TowerDefense {

    ATDBuffTower::ATDBuffTower() = default;

    ATDBuffTower::~ATDBuffTower() = default;

    bool ATDBuffTower::InitializeDefaultComponents() {
        if (!ATDTower::InitializeDefaultComponents()) {
            return false;
        }

        // 맵에서 이름을 바꿨다면 직렬화 값이 이 기본값을 덮습니다.
        if (TowerDefense::UTDBuildingComponent * Building{ GetBuildingComponent() }) {
            Building->SetDisplayName("버프탑");
        }

        return true;
    }

    const TowerDefense::Balance::FTowerLevelStats* ATDBuffTower::FindLevelStats(Int32 Level) const {
        return TowerDefense::Balance::FindBuffTowerLevel(Level);
    }

    const char* ATDBuffTower::GetEnemyMeshPath() const {
        // 적 팀은 같은 크기로 만든 SF 메시를 씁니다. Tools/generate_scifi_towers.ps1로 만듭니다.
        return "Meshes/SciFi/SM_SciFi_Buff.masset";
    }

    const ATDTower::FTowerPieces* ATDBuffTower::FindLevelPieces(Int32 Level) const {
        if (Level < 1 || Level > static_cast<Int32>(BuffLevelPieces.size())) {
            return nullptr;
        }

        return &BuffLevelPieces[static_cast<std::size_t>(Level - 1)];
    }

    float ATDBuffTower::GetPieceScale(Int32 Level) const {
        const Int32 Index{ std::clamp(Level, 1, static_cast<Int32>(DrinkScales.size())) - 1 };
        return DrinkScales[static_cast<std::size_t>(Index)];
    }

    const char* ATDBuffTower::GetPowerLabel() const {
        return "공격력 배율";
    }

    void ATDBuffTower::Tick(float DeltaTime) {
        ATDTower::Tick(DeltaTime);

        // 부서졌거나 게임이 끝나면 TickTower가 불리지 않으므로 여기서 장판을 걷습니다.
        const TowerDefense::UHealthComponent* Health{ GetHealthComponent() };
        const TowerDefense::ATDGameMode* GameMode{ TowerDefense::ATDGameMode::Get(this) };

        if (Health == nullptr || Health->IsDead() || (GameMode != nullptr && GameMode->IsGameOver())) {
            if (auto* Field{ CoreUObject::Cast<TowerDefense::ATDBuffField>(mField.Get()) }) {
                Field->HideField();
            }
        }
    }

    void ATDBuffTower::EndPlay() {
        // 타워가 사라지면 장판 액터도 함께 지웁니다.
        if (Engine::AActor * Field{ mField.Get() }) {
            Field->Destroy();
        }
        mField = {};

        ATDTower::EndPlay();
    }

    void ATDBuffTower::ShowField(float Radius) {
        auto* Field{ CoreUObject::Cast<TowerDefense::ATDBuffField>(mField.Get()) };

        // 처음 깔 때 장판 액터를 만듭니다.
        if (Field == nullptr) {
            Engine::UWorld* World{ GetWorld() };
            Field = World != nullptr ? CoreUObject::Cast<TowerDefense::ATDBuffField>(World->SpawnActor(TowerDefense::ATDBuffField::StaticClass())) : nullptr;

            if (Field == nullptr) {
                return;
            }

            mField = Field;
        }

        Field->ShowField(GetActorLocation(), Radius);
    }

    void ATDBuffTower::TickTower(float DeltaTime) {
        // 버프 범위는 탑 발밑을 중심으로 늘 깔려 있습니다. 강화로 반경(Range)이 바뀌면 크기도 따라갑니다.
        if (const TowerDefense::UAttackComponent * RangeStats{ GetAttackComponent() }) {
            ShowField(RangeStats->GetRange());
        }

        mBuffTimer = std::max(mBuffTimer - DeltaTime, 0.0f);

        if (mBuffTimer > 0.0f) {
            return;
        }

        const TowerDefense::UHealthComponent* Self{ GetHealthComponent() };
        const TowerDefense::UAttackComponent* Stats{ GetAttackComponent() };
        const TowerDefense::ATDGameMode* GameMode{ TowerDefense::ATDGameMode::Get(this) };

        if (Self == nullptr || Stats == nullptr || GameMode == nullptr) {
            return;
        }

        mBuffTimer = std::max(Stats->GetCooldown(), 0.1f);

        const FVector Center{ GetActorLocation() };
        const float Multiplier{ Stats->GetDamage() };
        // 다시 거는 간격보다 넉넉히 길게 걸어, 범위 안에 있는 동안 끊기지 않게 합니다.
        const float Duration{ mBuffTimer + TowerDefense::Balance::BuffLingerSeconds };

        for (TowerDefense::UHealthComponent* Other : GameMode->GetCombatants()) {
            if (Other == nullptr || Other == Self || Other->GetTeam() != Self->GetTeam() || Other->IsDead()) {
                continue;
            }

            const Engine::AActor* Owner{ Other->GetOwner() };

            // 버프탑끼리는 서로 올려 줄 공격력이 없고, 본진은 승패만 늘어지므로 건너뜁니다.
            if (Owner == nullptr || CoreUObject::Cast<TowerDefense::ATDBuffTower>(Owner) != nullptr || CoreUObject::Cast<TowerDefense::ATDBase>(Owner) != nullptr) {
                continue;
            }

            // 몸집 가장자리가 반경에 닿으면 버프를 겁니다.
            const float Reach{ Stats->GetRange() + Other->GetHitRadius() };

            if (Owner->GetActorLocation().DistanceSquared(Center) > Reach * Reach) {
                continue;
            }

            if (TowerDefense::UAttackComponent * Attack{ TowerDefense::Combat::FindAttack(Owner) }) {
                Attack->ApplyDamageBuff(Multiplier, Duration);
            }
        }
    }

}
