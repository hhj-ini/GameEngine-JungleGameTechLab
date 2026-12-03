/**
 * @file FNavMeshMovementProvider.cpp
 * @brief NavMesh 이동 방식의 구현입니다. 유닛의 UPathFollowingComponent에 요청을 그대로 넘깁니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Units/FNavMeshMovementProvider.h"
#include "TowerDefense/Units/ATDUnit.h"

namespace TowerDefense {

    TowerDefense::FNavMeshMovementProvider& TowerDefense::FNavMeshMovementProvider::Get() {
        static TowerDefense::FNavMeshMovementProvider Instance{};
        return Instance;
    }

    bool TowerDefense::FNavMeshMovementProvider::RequestMove(TowerDefense::ATDUnit& Unit, const FVector& Goal) {
        Engine::UPathFollowingComponent* PathFollowing{Unit.GetPathFollowing()};
        // NavMesh가 없거나 목표에 닿는 길이 없으면 엔진이 false를 돌려줍니다.
        return PathFollowing != nullptr && PathFollowing->RequestMove(Unit, Goal);
    }

    Engine::EPathFollowingStatus TowerDefense::FNavMeshMovementProvider::Advance(TowerDefense::ATDUnit& Unit, float DeltaTime) {
        Engine::UPathFollowingComponent* PathFollowing{Unit.GetPathFollowing()};
        return PathFollowing != nullptr ? PathFollowing->Advance(Unit, DeltaTime) : Engine::EPathFollowingStatus::Blocked;
    }

    void TowerDefense::FNavMeshMovementProvider::Stop(TowerDefense::ATDUnit& Unit) {
        if (Engine::UPathFollowingComponent* PathFollowing{Unit.GetPathFollowing()}) {
            PathFollowing->CancelMove();
        }
    }

}
