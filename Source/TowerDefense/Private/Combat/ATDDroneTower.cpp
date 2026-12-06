/**
 * @file ATDDroneTower.cpp
 * @brief 자폭 벌레탑 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/ATDDroneTower.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/UWorld.h"
#include "TowerDefense/Combat/ATDDrone.h"
#include "TowerDefense/Combat/CombatLibrary.h"
#include "TowerDefense/Combat/UAttackComponent.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Economy/TowerDefenseBalance.h"
#include "TowerDefense/Input/UTDBuildingComponent.h"

#include <algorithm>
#include <array>

namespace {
    // 새 Kenney 조각 중 칠하지 않은 탑과 테두리 지붕입니다. 경비탑(옛 조각)·치유탑(칠한 탑)과 구분됩니다.
    namespace DroneMesh {
        constexpr const char* Base{ "Meshes/Castle/Models/FBX format/tower-base/tower-base.masset" };
        constexpr const char* Mid{ "Meshes/Castle/Models/FBX format/tower/tower.masset" };
        constexpr const char* Top{ "Meshes/Castle/Models/FBX format/tower-edge/tower-edge.masset" };
    }

    constexpr std::array<TowerDefense::ATDTower::FTowerPieces, 3> DroneLevelPieces{ {
        { DroneMesh::Base, DroneMesh::Top, nullptr, nullptr },
        { DroneMesh::Base, DroneMesh::Mid, DroneMesh::Top, nullptr },
        { DroneMesh::Base, DroneMesh::Mid, DroneMesh::Mid, DroneMesh::Top },
    } };

    static_assert(DroneLevelPieces.size() == TowerDefense::Balance::DroneTowerLevels.size(), "단계 수와 조각표 수가 같아야 합니다.");

    // 벌레가 나오는 자리: 탑 중심에서 이만큼 떨어진 바닥입니다.
    constexpr float ExitDistance{ 1.1f };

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

    ATDDroneTower::ATDDroneTower() = default;

    ATDDroneTower::~ATDDroneTower() = default;

    bool ATDDroneTower::InitializeDefaultComponents() {
        if (!ATDTower::InitializeDefaultComponents()) {
            return false;
        }

        // 맵에서 이름을 바꿨다면 직렬화 값이 이 기본값을 덮습니다.
        if (TowerDefense::UTDBuildingComponent * Building{ GetBuildingComponent() }) {
            Building->SetDisplayName("벌레탑");
        }

        return true;
    }

    const TowerDefense::Balance::FTowerLevelStats* ATDDroneTower::FindLevelStats(Int32 Level) const {
        return TowerDefense::Balance::FindDroneTowerLevel(Level);
    }

    const char* ATDDroneTower::GetEnemyMeshPath() const {
        // 적 팀은 같은 크기로 만든 SF 메시를 씁니다. Tools/generate_scifi_towers.ps1로 만듭니다.
        return "Meshes/SciFi/SM_SciFi_Drone.masset";
    }

    float ATDDroneTower::GetEnemyPieceScale(Int32 Level) const {
        // 아군은 조각 수로 키가 자라지만 SF 격납고는 한 덩어리라 단계마다 배율로 키웁니다.
        constexpr std::array<float, 3> Scales{ 2.4f, 3.0f, 3.6f };
        const Int32 Index{ std::clamp(Level, 1, static_cast<Int32>(Scales.size())) - 1 };
        return Scales[static_cast<std::size_t>(Index)];
    }

    const ATDTower::FTowerPieces* ATDDroneTower::FindLevelPieces(Int32 Level) const {
        if (Level < 1 || Level > static_cast<Int32>(DroneLevelPieces.size())) {
            return nullptr;
        }

        return &DroneLevelPieces[static_cast<std::size_t>(Level - 1)];
    }

    const char* ATDDroneTower::GetPowerLabel() const {
        return "폭발 피해";
    }

    void ATDDroneTower::TickTower(float DeltaTime) {
        mLaunchCooldown = std::max(mLaunchCooldown - DeltaTime, 0.0f);

        // 터졌거나 수명이 다한 벌레는 목록에서 뺍니다.
        mDrones.erase(std::remove_if(mDrones.begin(), mDrones.end(), [](const CoreUObject::TObjectRef<Engine::AActor>& Ref) {
            const auto* Drone{ CoreUObject::Cast<TowerDefense::ATDDrone>(Ref.Get()) };
            return Drone == nullptr || !Drone->IsLaunched();
        }), mDrones.end());

        if (mLaunchCooldown > 0.0f || static_cast<Int32>(mDrones.size()) >= TowerDefense::Balance::DroneMaxActive) {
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

        Engine::AActor* Target{ TowerDefense::Combat::FindClosestTarget(this, GetActorLocation(), Stats->GetRange(), HitTeam) };

        if (Target != nullptr && LaunchDrone(Target)) {
            mLaunchCooldown = Stats->GetCooldown();
        }
    }

    bool ATDDroneTower::LaunchDrone(Engine::AActor* Target) {
        Engine::UWorld* World{ GetWorld() };
        const TowerDefense::UHealthComponent* Health{ GetHealthComponent() };
        const TowerDefense::UAttackComponent* Stats{ GetAttackComponent() };

        if (World == nullptr || Health == nullptr || Stats == nullptr) {
            return false;
        }

        auto* Drone{ CoreUObject::Cast<TowerDefense::ATDDrone>(World->SpawnActor(TowerDefense::ATDDrone::StaticClass())) };

        if (Drone == nullptr) {
            return false;
        }

        // 탑 밑동에서 표적 쪽으로 기어 나옵니다. 탑 몸통(폭 약 1.6m)에 파묻히지 않게 바깥에서 시작합니다.
        const FVector Base{ GetActorLocation() };
        FVector Out{ Target->GetActorLocation() - Base };
        Out.z = 0.0f;
        Out = Out.LengthSquared() > 0.0001f ? Out.Normalized() : FVector{ 1.0f, 0.0f, 0.0f };
        Drone->SetActorLocation(Base + Out * ExitDistance);

        TowerDefense::FDamageInfo Info{};
        Info.Amount = Stats->GetDamage();
        Info.Instigator = this;

        // 표적을 잃으면 감지 반경의 1.5배 안에서 새 표적을 찾습니다. 탑에서 너무 멀리 쫓아가지 않게 합니다.
        Drone->Launch(Target, Info, TowerDefense::Balance::DroneSplashRadius, Stats->GetRange() * 1.5f, GetOpposingTeam(Health->GetTeam()));
        mDrones.push_back(CoreUObject::MakeObjectRef<Engine::AActor>(Drone));

        return true;
    }

}
