/**
 * @file ATDLaserTower.cpp
 * @brief 레이저탑 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/ATDLaserTower.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Core/Math/FTransform.h"
#include "Engine/Component/UStaticMeshComponent.h"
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
#include <numbers>

namespace {
    // 레이저탑은 판다 한 마리입니다. 단계가 오를수록 크기만 커집니다.
    constexpr const char* PandaMesh{ "Meshes/tower/Panda/Panda.masset" };

    constexpr std::array<TowerDefense::ATDTower::FTowerPieces, 3> LaserLevelPieces{ {
        { PandaMesh, nullptr, nullptr, nullptr },
        { PandaMesh, nullptr, nullptr, nullptr },
        { PandaMesh, nullptr, nullptr, nullptr },
    } };

    // 판다 원본은 높이 1.07m, 폭 0.8m입니다. 단계별 배율입니다.
    constexpr std::array<float, 3> PandaScales{ 4.4f, 5.2f, 6.0f };
    static_assert(PandaScales.size() == LaserLevelPieces.size(), "단계 수와 크기표 수가 같아야 합니다.");

    // 판다 메시는 +Y를 봅니다. 두 눈 앞면 가운데(메시 좌표, 배율 1)에서 빔이 나갑니다.
    constexpr std::array<float, 2> EyeSideX{ -0.113f, 0.113f };
    constexpr float EyeFrontY{ 0.31f };
    constexpr float EyeHeight{ 0.808f };

    // 쉴 때는 전장 카메라(Yaw 0, +X를 봄) 쪽을 보도록 Z축으로 90도 돌려 둡니다. +Y가 -X로 갑니다.
    constexpr float IdleYaw{ std::numbers::pi_v<float> * 0.5f };
    // 대상 쪽으로 고개를 돌리는 빠르기(라디안/초)입니다.
    constexpr float TurnRate{ std::numbers::pi_v<float> * 3.0f };
    constexpr const char* BodyComponentName{ "Piece0" };

    static_assert(LaserLevelPieces.size() == TowerDefense::Balance::LaserTowerLevels.size(), "단계 수와 조각표 수가 같아야 합니다.");

    // 유닛 발밑이 액터 위치이므로 몸 가운데쯤을 겨눕니다.
    constexpr float AimHeight{ 0.6f };

    // 빔 파티클 굵기 배율: 처음엔 가늘다가 오래 지질수록 굵어지고, 살짝 일렁입니다.
    constexpr float BeamMinWidth{ 0.8f };
    constexpr float BeamMaxWidth{ 1.8f };
    constexpr float BeamFlicker{ 0.12f };
    constexpr float FlickerRate{ 37.0f };
    // 눈 두 개에서 나가므로 빔 하나는 원래 굵기보다 가늘게 씁니다.
    constexpr float EyeBeamWidth{ 0.6f };

    // 각도 차이를 -pi..pi로 맞춥니다.
    float WrapAngle(float Radians) {
        constexpr float Turn{ 2.0f * std::numbers::pi_v<float> };
        Radians = std::fmod(Radians + std::numbers::pi_v<float>, Turn);
        return (Radians < 0.0f ? Radians + Turn : Radians) - std::numbers::pi_v<float>;
    }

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
        for (auto& BeamRef : mBeams) {
            if (Engine::AActor * Beam{ BeamRef.Get() }) {
                Beam->Destroy();
            }
            BeamRef = {};
        }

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

        // 지질 대상이 없으면 다시 카메라 쪽을 봅니다. 대상이 있을 때는 TickTower가 고개를 돌립니다.
        if (mTarget.Get() == nullptr) {
            TurnToward(IdleYaw, DeltaTime);
        }
    }

    const TowerDefense::Balance::FTowerLevelStats* ATDLaserTower::FindLevelStats(Int32 Level) const {
        return TowerDefense::Balance::FindLaserTowerLevel(Level);
    }

    const char* ATDLaserTower::GetEnemyMeshPath() const {
        // 적 팀은 같은 크기로 만든 SF 메시를 씁니다. Tools/generate_scifi_towers.ps1로 만듭니다.
        return "Meshes/SciFi/SM_SciFi_Laser.masset";
    }

    const ATDTower::FTowerPieces* ATDLaserTower::FindLevelPieces(Int32 Level) const {
        if (Level < 1 || Level > static_cast<Int32>(LaserLevelPieces.size())) {
            return nullptr;
        }

        return &LaserLevelPieces[static_cast<std::size_t>(Level - 1)];
    }

    float ATDLaserTower::GetPieceScale(Int32 Level) const {
        const Int32 Index{ std::clamp(Level, 1, static_cast<Int32>(PandaScales.size())) - 1 };
        return PandaScales[static_cast<std::size_t>(Index)];
    }

    bool ATDLaserTower::GetLevelLayout(Int32 Level, FLevelLayout& Out) const {
        if (!ATDTower::GetLevelLayout(Level, Out)) {
            return false;
        }

        // 설치 미리보기와 처음 지었을 때는 카메라 쪽을 봅니다.
        Out[0].Yaw = IdleYaw * 180.0f / std::numbers::pi_v<float>;
        return true;
    }

    FQuat ATDLaserTower::GetFacing() const {
        return GetActorTransform().mRotation * FQuat{ FVector{ 0.0f, 0.0f, 1.0f }, mYaw };
    }

    void ATDLaserTower::TurnToward(float DesiredYaw, float DeltaTime) {
        const float Step{ TurnRate * DeltaTime };
        const float Delta{ WrapAngle(DesiredYaw - mYaw) };
        mYaw = WrapAngle(mYaw + std::clamp(Delta, -Step, Step));

        // 강화하면 조각 회전이 기본값으로 돌아가므로 매번 다시 줍니다.
        auto* Body{ CoreUObject::Cast<Engine::UStaticMeshComponent>(FindDefaultComponent(Engine::UStaticMeshComponent::StaticClass(), Core::FName{ BodyComponentName })) };

        if (Body != nullptr) {
            FTransform Transform{ Body->GetTransform() };
            Transform.mRotation = GetFacing();
            Body->SetTransform(Transform);
        }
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

        const FVector HitPoint{ Target->GetActorLocation() + FVector{ 0.0f, 0.0f, AimHeight } };

        // 판다가 대상 쪽으로 고개를 돌립니다. 메시 앞(+Y)이 Yaw만큼 돌면 (-sin, cos)를 보므로 그 역입니다.
        const FVector ToTarget{ HitPoint - GetActorLocation() };
        TurnToward(std::atan2(-ToTarget.x, ToTarget.y), DeltaTime);

        // 두 눈에서 같은 점으로 모이는 빔을 쏩니다.
        const FQuat Facing{ GetFacing() };
        const float Scale{ GetPieceScale(GetLevel()) };

        for (std::size_t Eye{}; Eye < EyeSideX.size(); ++Eye) {
            const FVector Offset{ Facing.RotateVector(FVector{ EyeSideX[Eye], EyeFrontY, EyeHeight } * Scale) };
            ShowBeam(Eye, GetActorLocation() + Offset, HitPoint);
        }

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

    void ATDLaserTower::ShowBeam(std::size_t Eye, const FVector& From, const FVector& To) {
        auto* Beam{ CoreUObject::Cast<TowerDefense::ATDLaserBeam>(mBeams[Eye].Get()) };

        // 처음 쏠 때 빔 액터를 만듭니다.
        if (Beam == nullptr) {
            Engine::UWorld* World{ GetWorld() };
            Beam = World != nullptr ? CoreUObject::Cast<TowerDefense::ATDLaserBeam>(World->SpawnActor(TowerDefense::ATDLaserBeam::StaticClass())) : nullptr;

            if (Beam == nullptr) {
                return;
            }

            mBeams[Eye] = Beam;
        }

        const float Heat{ std::min(mLockSeconds / TowerDefense::Balance::LaserRampSeconds, 1.0f) };
        const float Width{ BeamMinWidth + (BeamMaxWidth - BeamMinWidth) * Heat + BeamFlicker * std::sin(mFlickerTime * FlickerRate) };
        Beam->ShowBeam(From, To, Width * EyeBeamWidth);
    }

    void ATDLaserTower::HideBeam() {
        for (const auto& BeamRef : mBeams) {
            if (auto* Beam{ CoreUObject::Cast<TowerDefense::ATDLaserBeam>(BeamRef.Get()) }) {
                Beam->HideBeam();
            }
        }
    }

    void ATDLaserTower::ReleaseTarget() {
        mTarget = {};
        mLockSeconds = 0.0f;
        mDamageTimer = 0.0f;
        HideBeam();
    }

}
