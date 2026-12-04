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
        UE_LOG(LogTemp, Log, "[Flow] {}: follows flow field ({} cells to goal)", Unit.GetName(), mField.GetDistance(Unit.GetActorLocation()));
        return true;
    }

    Engine::EPathFollowingStatus TowerDefense::FFlowFieldMovementProvider::Advance(TowerDefense::ATDUnit& Unit, float DeltaTime) {
        const auto Found{mFlowUnits.find(&Unit)};

        if (Found == mFlowUnits.end()) {
            return TowerDefense::FNavMeshMovementProvider::Get().Advance(Unit, DeltaTime);
        }

        const FVector Location{Unit.GetActorLocation()};

        // 예: 목표 칸 0, 옆 칸 1 → 도착. 2 이상이면 계속 걷습니다.
        const std::uint16_t Distance{mField.GetDistance(Location)};

        if (Distance <= ArriveDistance) {
            UE_LOG(LogTemp, Log, "[Flow] {}: arrived at ({:.1f}, {:.1f})", Unit.GetName(), Location.x, Location.y);
            mFlowUnits.erase(Found);
            return Engine::EPathFollowingStatus::Arrived;
        }

        // 한 칸이라도 가까워지면 시계를 다시 0으로. 1초 동안 못 줄이면(앞 적에 막힘 등) 막힘으로 끝냅니다.
        FFlowMove& Move{Found->second};

        if (Distance < Move.BestDistance) {
            Move.BestDistance = Distance;
            Move.TimeWithoutProgress = 0.0f;
        } else if ((Move.TimeWithoutProgress += DeltaTime) >= BlockedTime) {
            UE_LOG(LogTemp, Log, "[Flow] {}: blocked at ({:.1f}, {:.1f}), {} cells to goal", Unit.GetName(), Location.x, Location.y, Distance);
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
