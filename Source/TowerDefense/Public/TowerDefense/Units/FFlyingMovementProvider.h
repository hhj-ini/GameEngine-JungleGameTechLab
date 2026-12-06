/**
 * @file FFlyingMovementProvider.h
 * @brief 공중 유닛이 지형과 NavMesh를 무시하고 목표로 곧장 나는 이동 방식입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "TowerDefense/Units/IMovementProvider.h"

#include <unordered_map>

namespace TowerDefense {

    /**
     * @brief 공중 유닛의 이동 방식입니다.
     * @details 경로를 찾지 않습니다. 목표 방향으로 캐릭터 이동 컴포넌트의 최대 속도와 회전 속도로 수평 이동하며, 높이는 ATDUnit이 맡습니다.
     *          유닛마다 목표를 알아야 하므로 목표를 이 객체가 기억하고, 모든 공중 유닛이 Get()의 인스턴스 하나를 같이 씁니다.
     */
    class FFlyingMovementProvider final : public TowerDefense::IMovementProvider {
    public:
        static TowerDefense::FFlyingMovementProvider& Get();

        bool RequestMove(TowerDefense::ATDUnit& Unit, const FVector& Goal) override;
        Engine::EPathFollowingStatus Advance(TowerDefense::ATDUnit& Unit, float DeltaTime) override;
        void Stop(TowerDefense::ATDUnit& Unit) override;

    private:
        /** @brief 이 수평 거리(m) 안이면 도착입니다. 걷는 유닛의 도착 오차와 비슷합니다. */
        static constexpr float ArriveDistance{0.4f};

        /** @brief 지금 날아가고 있는 유닛과 그 목표(수평만 씁니다)입니다. */
        std::unordered_map<const TowerDefense::ATDUnit*, FVector> mGoals{};
    };

}
