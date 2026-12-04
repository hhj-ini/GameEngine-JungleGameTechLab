/**
 * @file FNavMeshMovementProvider.h
 * @brief NavMesh 경로로 유닛을 옮기는 이동 방식입니다. 엔진 UPathFollowingComponent를 감쌉니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "TowerDefense/Units/IMovementProvider.h"

namespace TowerDefense {

    /**
     * @brief NavMesh 이동 방식입니다. (소유: B)
     * @details 상태를 갖지 않습니다. 경로는 각 유닛의 UPathFollowingComponent에 들어 있어서
     *          모든 유닛이 Get()의 인스턴스 하나를 같이 씁니다.
     */
    class FNavMeshMovementProvider final : public TowerDefense::IMovementProvider {
    public:
        static TowerDefense::FNavMeshMovementProvider& Get();

        bool RequestMove(TowerDefense::ATDUnit& Unit, const FVector& Goal) override;
        Engine::EPathFollowingStatus Advance(TowerDefense::ATDUnit& Unit, float DeltaTime) override;
        void Stop(TowerDefense::ATDUnit& Unit) override;
    };

}
