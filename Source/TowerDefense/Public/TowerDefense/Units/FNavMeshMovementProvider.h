/**
 * @file FNavMeshMovementProvider.h
 * @brief NavMesh 경로로 유닛을 옮기는 이동 방식입니다. 엔진 UPathFollowingComponent를 감쌉니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "TowerDefense/Units/IMovementProvider.h"

#include <unordered_map>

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

    private:
        /**
         * @brief 한 프레임에 실제로 길을 찾는 이동 요청의 상한입니다. 넘는 요청은 다음 프레임들로 미룹니다.
         * @details 적 수십 명이 같은 프레임에 길을 구하면 그 프레임이 튑니다. 예: 상한 8이면 253명이 동시에 출발해도 약 32프레임에 나눠 구합니다.
         */
        static constexpr Int32 MaxRequestsPerFrame{8};

        /**
         * @brief 상한과 무관하게 지금 길을 구합니다. RequestMove의 원래 동작입니다.
         */
        bool RequestMoveNow(TowerDefense::ATDUnit& Unit, const FVector& Goal);

        /**
         * @brief 이번 프레임의 요청 수를 세고, 아직 상한 안이면 하나를 쓰고 true를 돌려줍니다. 월드 시간이 바뀌면 새 프레임으로 보고 0부터 셉니다.
         */
        bool TryUseRequestBudget(const TowerDefense::ATDUnit& Unit);

        /** @brief 상한 때문에 미뤄진 요청입니다. 유닛당 마지막 목표 하나만 남습니다. 키는 비교만 하고 역참조하지 않습니다. */
        std::unordered_map<const TowerDefense::ATDUnit*, FVector> mPending{};

        float mBudgetTime{-1.0f};
        Int32 mRequestsThisFrame{};
    };

}
