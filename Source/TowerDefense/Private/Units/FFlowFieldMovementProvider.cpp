/**
 * @file FFlowFieldMovementProvider.cpp
 * @brief 흐름장 이동 방식의 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Units/FFlowFieldMovementProvider.h"
#include "TowerDefense/Units/ATDUnit.h"
#include "TowerDefense/Units/FFlowField.h"
#include "TowerDefense/Units/FNavMeshMovementProvider.h"
#include "Core/Log/Log.h"

#include <algorithm>

namespace TowerDefense {

    TowerDefense::FFlowFieldMovementProvider::FFlowFieldMovementProvider(const TowerDefense::FFlowField& Field)
        : mField{Field} {}

    bool TowerDefense::FFlowFieldMovementProvider::RequestMove(TowerDefense::ATDUnit& Unit, const FVector& Goal) {
        FVector Offset{Goal - mField.GetGoal()};
        Offset.z = 0.0f;

        // 흐름장 목표가 아닌 곳(예: 쫓는 적)은 NavMesh로 갑니다.
        if (Offset.LengthSquared() > SameGoalRadius * SameGoalRadius) {
            mFlowUnits.erase(&Unit);
            return TowerDefense::FNavMeshMovementProvider::Get().RequestMove(Unit, Goal);
        }

        // 목표에서 이어지지 않은 칸에 서 있으면 화살표가 없으니 NavMesh로 갑니다.
        if (mField.GetDistance(Unit.GetActorLocation()) == TowerDefense::FFlowField::Unreached) {
            UE_LOG(LogTemp, Warning, "[Flow] {}: standing on unreached cell, falls back to NavMesh", Unit.GetName());
            mFlowUnits.erase(&Unit);
            return TowerDefense::FNavMeshMovementProvider::Get().RequestMove(Unit, Goal);
        }

        // 이전 NavMesh 경로가 남아 있으면 지웁니다. 흐름장은 경로가 없으니 요청은 늘 성공입니다.
        TowerDefense::FNavMeshMovementProvider::Get().Stop(Unit);
        mFlowUnits[&Unit] = FFlowMove{Goal};
        UE_LOG(LogTemp, Verbose, "[Flow] {}: follows flow field ({} cells to goal)", Unit.GetName(), mField.GetDistance(Unit.GetActorLocation()));
        return true;
    }

    Engine::EPathFollowingStatus TowerDefense::FFlowFieldMovementProvider::Advance(TowerDefense::ATDUnit& Unit, float DeltaTime) {
        const auto Found{mFlowUnits.find(&Unit)};

        if (Found == mFlowUnits.end()) {
            return TowerDefense::FNavMeshMovementProvider::Get().Advance(Unit, DeltaTime);
        }

        const FVector Location{Unit.GetActorLocation()};

        // 예: 본진 둘레 칸(0)에 들어서면 도착. 1 이상이면 계속 걷습니다.
        const std::uint16_t Distance{mField.GetDistance(Location)};
        FFlowMove& Move{Found->second};

        // 마지막 몇 걸음: 둘레 칸(0)에 들어섰으면 화살표 대신 본진 상자의 가장 가까운 점으로 곧장 갑니다.
        // 예: 상자 X −5.75~−2.25, Y −9.75~−6.25, 나 (−1.5, −5.0) → 가장 가까운 점 (−2.25, −6.25), 남은 거리 약 1.46m → 계속 걷기.
        const FBox* Area{mField.GetGoalArea()};

        if (Area != nullptr && Distance <= ArriveDistance) {
            Move.FinalApproach = true;
        }

        if (Area != nullptr && Move.FinalApproach) {
            const FVector Closest{std::clamp(Location.x, Area->mMinimum.x, Area->mMaximum.x), std::clamp(Location.y, Area->mMinimum.y, Area->mMaximum.y),
                Location.z};
            const FVector ToEdge{Closest - Location};
            const float Gap{ToEdge.Length()};

            if (Gap <= ArriveGap) {
                UE_LOG(LogTemp, Verbose, "[Flow] {}: arrived at ({:.1f}, {:.1f}), {:.2f}m from goal edge", Unit.GetName(), Location.x, Location.y, Gap);
                mFlowUnits.erase(Found);
                return Engine::EPathFollowingStatus::Arrived;
            }

            // 5cm 이상 가까워지면 시계를 다시 0으로. 앞 적에 막혀 1초 동안 못 다가가면 그 자리에 섭니다.
            if (Gap < Move.BestGap - 0.05f) {
                Move.BestGap = Gap;
                Move.TimeWithoutProgress = 0.0f;
            } else if ((Move.TimeWithoutProgress += DeltaTime) >= BlockedTime) {
                UE_LOG(LogTemp, Verbose, "[Flow] {}: blocked at ({:.1f}, {:.1f}), {:.2f}m from goal edge", Unit.GetName(), Location.x, Location.y, Gap);
                mFlowUnits.erase(Found);
                return Engine::EPathFollowingStatus::Blocked;
            }

            Unit.AddMovementInput(ToEdge / Gap, 1.0f);
            return Engine::EPathFollowingStatus::Moving;
        }

        // 목표 영역이 없으면(한 점 목표) 목표 칸에 들어서면 도착입니다.
        if (Distance <= ArriveDistance) {
            UE_LOG(LogTemp, Verbose, "[Flow] {}: arrived at ({:.1f}, {:.1f})", Unit.GetName(), Location.x, Location.y);
            mFlowUnits.erase(Found);
            return Engine::EPathFollowingStatus::Arrived;
        }

        // 한 칸이라도 가까워지면 시계를 다시 0으로. 1초 동안 못 줄이면(앞 적에 막힘 등) 막힘으로 끝냅니다.
        if (Distance < Move.BestDistance) {
            Move.BestDistance = Distance;
            Move.TimeWithoutProgress = 0.0f;
        } else if ((Move.TimeWithoutProgress += DeltaTime) >= BlockedTime) {
            UE_LOG(LogTemp, Verbose, "[Flow] {}: blocked at ({:.1f}, {:.1f}), {} cells to goal", Unit.GetName(), Location.x, Location.y, Distance);
            mFlowUnits.erase(Found);
            return Engine::EPathFollowingStatus::Blocked;
        }

        // 내 칸의 화살표 = 갈 방향입니다. 예: '↗'이면 (0.707, 0.707, 0).
        const FVector Direction{mField.GetDirection(Location)};

        // 화살표가 없는 칸(밀려서 벽 칸 위에 섰을 때 등)이면 이번 이동만 NavMesh로 이어 갑니다.
        if (Direction.LengthSquared() < 0.0001f) {
            UE_LOG(LogTemp, Warning, "[Flow] {}: no arrow at ({:.1f}, {:.1f}), falls back to NavMesh", Unit.GetName(), Location.x, Location.y);
            const FVector Goal{Found->second.Goal};
            mFlowUnits.erase(Found);
            return TowerDefense::FNavMeshMovementProvider::Get().RequestMove(Unit, Goal) ? Engine::EPathFollowingStatus::Moving
                                                                                         : Engine::EPathFollowingStatus::Blocked;
        }

        // 속도·회전은 캐릭터 이동 컴포넌트가 맡습니다. 우리는 "이쪽으로 최대 세기로"만 넣습니다.
        Unit.AddMovementInput(Direction, 1.0f);
        return Engine::EPathFollowingStatus::Moving;
    }

    void TowerDefense::FFlowFieldMovementProvider::Stop(TowerDefense::ATDUnit& Unit) {
        mFlowUnits.erase(&Unit);
        TowerDefense::FNavMeshMovementProvider::Get().Stop(Unit);
    }

}
