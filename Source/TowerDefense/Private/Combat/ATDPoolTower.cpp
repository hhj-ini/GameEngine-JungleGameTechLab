/**
 * @file ATDPoolTower.cpp
 * @brief 장판탑 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/ATDPoolTower.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/UWorld.h"
#include "TowerDefense/Combat/ATDPoolField.h"
#include "TowerDefense/Combat/CombatLibrary.h"
#include "TowerDefense/Combat/UAttackComponent.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Economy/TowerDefenseBalance.h"
#include "TowerDefense/Input/UTDBuildingComponent.h"

#include <algorithm>
#include <array>

namespace {
    // 칠한 탑 몸통에 옛 키트 높은 지붕을 얹어 치유탑(칠한 몸통 + 뾰족 지붕)과 구분합니다.
    namespace PoolMesh {
        constexpr const char* Base{ "Meshes/Castle/Models/FBX format/tower-paint-base/tower-paint-base.masset" };
        constexpr const char* Mid{ "Meshes/Castle/Models/FBX format/tower-paint/tower-paint.masset" };
        constexpr const char* Top{ "Meshes/Castle/Ally/SM_TowerRoofHigh.masset" };
    }

    constexpr std::array<TowerDefense::ATDTower::FTowerPieces, 3> PoolLevelPieces{ {
        { PoolMesh::Base, PoolMesh::Top, nullptr, nullptr },
        { PoolMesh::Base, PoolMesh::Mid, PoolMesh::Top, nullptr },
        { PoolMesh::Base, PoolMesh::Mid, PoolMesh::Mid, PoolMesh::Top },
    } };

    static_assert(PoolLevelPieces.size() == TowerDefense::Balance::PoolTowerLevels.size(), "단계 수와 조각표 수가 같아야 합니다.");

    TowerDefense::ETeam GetOpposingTeam(TowerDefense::ETeam Team) {
        switch (Team) {
        case TowerDefense::ETeam::Ally:
            return TowerDefense::ETeam::Enemy;
        case TowerDefense::ETeam::Enemy:
            return TowerDefense::ETeam::Ally;
        default:
            return TowerDefense::ETeam::Neutral;
        }
    }
}

namespace TowerDefense {

    ATDPoolTower::ATDPoolTower() = default;

    ATDPoolTower::~ATDPoolTower() = default;

    bool ATDPoolTower::InitializeDefaultComponents() {
        if (!ATDTower::InitializeDefaultComponents()) {
            return false;
        }

        // 맵에서 이름을 바꿨다면 직렬화 값이 이 기본값을 덮습니다.
        if (TowerDefense::UTDBuildingComponent * Building{ GetBuildingComponent() }) {
            Building->SetDisplayName("장판탑");
        }

        return true;
    }

    const TowerDefense::Balance::FTowerLevelStats* ATDPoolTower::FindLevelStats(Int32 Level) const {
        return TowerDefense::Balance::FindPoolTowerLevel(Level);
    }

    const ATDTower::FTowerPieces* ATDPoolTower::FindLevelPieces(Int32 Level) const {
        if (Level < 1 || Level > static_cast<Int32>(PoolLevelPieces.size())) {
            return nullptr;
        }

        return &PoolLevelPieces[static_cast<std::size_t>(Level - 1)];
    }

    const char* ATDPoolTower::GetPowerLabel() const {
        return "장판 초당 피해";
    }

    void ATDPoolTower::TickTower(float DeltaTime) {
        mCastCooldown = std::max(mCastCooldown - DeltaTime, 0.0f);

        if (mCastCooldown > 0.0f) {
            return;
        }

        const TowerDefense::UHealthComponent* Health{ GetHealthComponent() };
        const TowerDefense::UAttackComponent* Stats{ GetAttackComponent() };

        if (Health == nullptr || Stats == nullptr) {
            return;
        }

        const TowerDefense::ETeam HitTeam{ GetOpposingTeam(Health->GetTeam()) };

        if (HitTeam == TowerDefense::ETeam::Neutral) {
            return;
        }

        const Core::TArray<Engine::AActor*> InRange{ TowerDefense::Combat::FindTargets(this, GetActorLocation(), Stats->GetRange(), HitTeam) };

        if (InRange.empty()) {
            return;
        }

        // 사거리 안 적마다 그 자리에 깔면 몇 명이 장판에 들어오는지 세어, 가장 많이 걸리는 적 발밑에 깝니다.
        // 같으면 먼저 찾은 쪽입니다. 적 수가 많지 않아 전부 짝지어 세도 됩니다.
        const float RadiusSquared{ TowerDefense::Balance::PoolRadius * TowerDefense::Balance::PoolRadius };
        const Engine::AActor* Best{};
        Int32 BestCount{ -1 };

        for (const Engine::AActor* Candidate : InRange) {
            const FVector Center{ Candidate->GetActorLocation() };
            Int32 Count{};

            for (const Engine::AActor* Other : InRange) {
                if (Other->GetActorLocation().DistanceSquared(Center) <= RadiusSquared) {
                    ++Count;
                }
            }

            if (Count > BestCount) {
                Best = Candidate;
                BestCount = Count;
            }
        }

        if (Best != nullptr && CastPool(Best->GetActorLocation())) {
            mCastCooldown = Stats->GetCooldown();
        }
    }

    bool ATDPoolTower::CastPool(const FVector& Center) {
        Engine::UWorld* World{ GetWorld() };
        const TowerDefense::UHealthComponent* Health{ GetHealthComponent() };
        const TowerDefense::UAttackComponent* Stats{ GetAttackComponent() };

        if (World == nullptr || Health == nullptr || Stats == nullptr) {
            return false;
        }

        auto* Pool{ CoreUObject::Cast<TowerDefense::ATDPoolField>(World->SpawnActor(TowerDefense::ATDPoolField::StaticClass())) };

        if (Pool == nullptr) {
            return false;
        }

        // 유닛 발밑이 액터 위치라 그 자리가 곧 바닥입니다.
        Pool->SetActorLocation(Center);

        TowerDefense::FDamageInfo Info{};
        Info.Amount = Stats->GetDamage();
        Info.Instigator = this;

        Pool->Start(Info, TowerDefense::Balance::PoolRadius, TowerDefense::Balance::PoolDuration, GetOpposingTeam(Health->GetTeam()));

        return true;
    }

}
