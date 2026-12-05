/**
 * @file ATDLaserTower.cpp
 * @brief 레이저탑 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/ATDLaserTower.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/UWorld.h"
#include "TowerDefense/Combat/ATDLaserBeam.h"
#include "TowerDefense/Combat/CombatLibrary.h"
#include "TowerDefense/Combat/UAttackComponent.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Economy/TowerDefenseBalance.h"
#include "TowerDefense/Input/UTDBuildingComponent.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace {
    // 옛 키트 몸통 위에 새 키트 뾰족 지붕(tower-top)을 얹어 경비탑·치유탑·벌레탑과 구분합니다.
    namespace LaserMesh {
        constexpr const char* Base{ "Meshes/Castle/Ally/SM_TowerBase.masset" };
        constexpr const char* Mid{ "Meshes/Castle/Ally/SM_TowerMidWindows.masset" };
        constexpr const char* Top{ "Meshes/Castle/Models/FBX format/tower-top/tower-top.masset" };
    }

    constexpr std::array<TowerDefense::ATDTower::FTowerPieces, 3> LaserLevelPieces{ {
        { LaserMesh::Base, LaserMesh::Top, nullptr, nullptr },
        { LaserMesh::Base, LaserMesh::Mid, LaserMesh::Top, nullptr },
        { LaserMesh::Base, LaserMesh::Mid, LaserMesh::Mid, LaserMesh::Top },
    } };

    static_assert(LaserLevelPieces.size() == TowerDefense::Balance::LaserTowerLevels.size(), "단계 수와 조각표 수가 같아야 합니다.");

    // 타워 조각 한 칸 높이(1m x 1.6배)입니다. 빔은 맨 위 칸 지붕 아래에서 나갑니다.
    constexpr float FloorHeight{ 1.6f };
    constexpr float MuzzleBelowTop{ 0.5f };
    // 유닛 발밑이 액터 위치이므로 몸 가운데쯤을 겨눕니다.
    constexpr float AimHeight{ 0.6f };

    // 빔 파티클 굵기 배율: 처음엔 가늘다가 오래 지질수록 굵어지고, 살짝 일렁입니다.
    constexpr float BeamMinWidth{ 0.8f };
    constexpr float BeamMaxWidth{ 1.8f };
    constexpr float BeamFlicker{ 0.12f };
    constexpr float FlickerRate{ 37.0f };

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

    ATDLaserTower::ATDLaserTower() = default;

    ATDLaserTower::~ATDLaserTower() = default;

    bool ATDLaserTower::InitializeDefaultComponents() {
        if (!ATDTower::InitializeDefaultComponents()) {
            return false;
        }

        // 맵에서 이름을 바꿨다면 직렬화 값이 이 기본값을 덮습니다.
        if (TowerDefense::UTDBuildingComponent * Building{ GetBuildingComponent() }) {
            Building->SetDisplayName("레이저탑");
        }

        return true;
    }

    void ATDLaserTower::EndPlay() {
        // 타워가 부서지거나 맵이 닫히면 빔 액터도 함께 지웁니다.
        if (Engine::AActor * Beam{ mBeam.Get() }) {
            Beam->Destroy();
        }
        mBeam = {};

        ATDTower::EndPlay();
    }

    void ATDLaserTower::Tick(float DeltaTime) {
        ATDTower::Tick(DeltaTime);

        // 부서졌거나 게임이 끝나면 TickTower가 불리지 않으므로 여기서 빔을 끕니다.
        const TowerDefense::UHealthComponent* Health{ GetHealthComponent() };
        const TowerDefense::ATDGameMode* GameMode{ TowerDefense::ATDGameMode::Get(this) };

        if (Health == nullptr || Health->IsDead() || (GameMode != nullptr && GameMode->IsGameOver())) {
            ReleaseTarget();
        }
    }

    const TowerDefense::Balance::FTowerLevelStats* ATDLaserTower::FindLevelStats(Int32 Level) const {
        return TowerDefense::Balance::FindLaserTowerLevel(Level);
    }

    const ATDTower::FTowerPieces* ATDLaserTower::FindLevelPieces(Int32 Level) const {
        if (Level < 1 || Level > static_cast<Int32>(LaserLevelPieces.size())) {
            return nullptr;
        }

        return &LaserLevelPieces[static_cast<std::size_t>(Level - 1)];
    }

    const char* ATDLaserTower::GetPowerLabel() const {
        return "초당 피해";
    }

    void ATDLaserTower::TickTower(float DeltaTime) {
        const TowerDefense::UHealthComponent* Health{ GetHealthComponent() };
        const TowerDefense::UAttackComponent* Stats{ GetAttackComponent() };

        if (Health == nullptr || Stats == nullptr) {
            ReleaseTarget();
            return;
        }

        const TowerDefense::ETeam HitTeam{ GetOpposingTeam(Health->GetTeam()) };

        if (HitTeam == TowerDefense::ETeam::Neutral) {
            ReleaseTarget();
            return;
        }

        // 지지던 대상이 살아 있고 사거리 안이면 놓지 않고 따라갑니다. 아니면 가장 가까운 적으로 옮깁니다.
        Engine::AActor* Target{ mTarget.Get() };
        const TowerDefense::UHealthComponent* TargetHealth{ TowerDefense::Combat::FindHealth(Target) };

        if (TargetHealth == nullptr || TargetHealth->IsDead() || !Stats->IsInRange(Target)) {
            ReleaseTarget();
            Target = TowerDefense::Combat::FindClosestTarget(this, GetActorLocation(), Stats->GetRange(), HitTeam);
            TargetHealth = TowerDefense::Combat::FindHealth(Target);

            if (Target == nullptr || TargetHealth == nullptr) {
                return;
            }

            mTarget = Target;
        }

        mLockSeconds += DeltaTime;
        mDamageTimer += DeltaTime;
        mFlickerTime += DeltaTime;

        const FVector Muzzle{ GetActorLocation() + FVector{ 0.0f, 0.0f, FloorHeight * static_cast<float>(GetLevel() + 1) - MuzzleBelowTop } };
        const FVector HitPoint{ Target->GetActorLocation() + FVector{ 0.0f, 0.0f, AimHeight } };
        ShowBeam(Muzzle, HitPoint);

        // 초당 피해를 짧은 간격으로 나눠 넣습니다. 오래 붙어 있을수록 배율이 오릅니다.
        const float Interval{ std::max(Stats->GetCooldown(), 0.02f) };

        if (mDamageTimer < Interval) {
            return;
        }

        const float Heat{ std::min(mLockSeconds / TowerDefense::Balance::LaserRampSeconds, 1.0f) };
        const float Ramp{ 1.0f + (TowerDefense::Balance::LaserMaxRamp - 1.0f) * Heat };

        TowerDefense::FDamageInfo Info{};
        Info.Amount = Stats->GetDamage() * mDamageTimer * Ramp;
        Info.Instigator = this;
        Info.HitLocation = HitPoint;
        mDamageTimer = 0.0f;

        // 피해로 대상이 죽으면 다음 Tick에 새 대상을 찾습니다.
        TowerDefense::Combat::ApplyDamage(Target, Info);
    }

    void ATDLaserTower::ShowBeam(const FVector& From, const FVector& To) {
        auto* Beam{ CoreUObject::Cast<TowerDefense::ATDLaserBeam>(mBeam.Get()) };

        // 처음 쏠 때 빔 액터를 만듭니다.
        if (Beam == nullptr) {
            Engine::UWorld* World{ GetWorld() };
            Beam = World != nullptr ? CoreUObject::Cast<TowerDefense::ATDLaserBeam>(World->SpawnActor(TowerDefense::ATDLaserBeam::StaticClass())) : nullptr;

            if (Beam == nullptr) {
                return;
            }

            mBeam = Beam;
        }

        const float Heat{ std::min(mLockSeconds / TowerDefense::Balance::LaserRampSeconds, 1.0f) };
        const float Width{ BeamMinWidth + (BeamMaxWidth - BeamMinWidth) * Heat + BeamFlicker * std::sin(mFlickerTime * FlickerRate) };
        Beam->ShowBeam(From, To, Width);
    }

    void ATDLaserTower::HideBeam() {
        if (auto* Beam{ CoreUObject::Cast<TowerDefense::ATDLaserBeam>(mBeam.Get()) }) {
            Beam->HideBeam();
        }
    }

    void ATDLaserTower::ReleaseTarget() {
        mTarget = {};
        mLockSeconds = 0.0f;
        mDamageTimer = 0.0f;
        HideBeam();
    }

}
