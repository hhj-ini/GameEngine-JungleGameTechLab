/**
 * @file FFlowFieldMovementProvider.h
 * @brief 흐름장 화살표를 따라 유닛을 옮기는 이동 방식입니다. M7 4단계입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "TowerDefense/Units/IMovementProvider.h"

#include <unordered_map>

namespace TowerDefense {

    class FFlowField;

    /**
     * @brief 흐름장 이동 방식입니다. (소유: B)
     * @details 웨이브 하나가 흐름장 하나와 이 방식 하나를 만들고, 그 웨이브의 적이 모두 같이 씁니다.
     *          NavMesh 방식은 유닛마다 경로를 따로 구하지만, 이 방식은 자기 칸의 화살표만 읽으므로 적이 늘어도 길찾기 비용이 늘지 않습니다.
     *          흐름장은 목표가 하나뿐입니다. 그래서 목표가 흐름장 목표와 다른 이동(예: 적을 쫓는 Chase)은 NavMesh 방식에 넘깁니다.
     */
    class FFlowFieldMovementProvider final : public TowerDefense::IMovementProvider {
    public:
        /**
         * @param[in] Field 다 만들어진(3단계까지) 흐름장입니다. 이 객체보다 오래 살아야 합니다.
         */
        explicit FFlowFieldMovementProvider(const TowerDefense::FFlowField& Field);

        bool RequestMove(TowerDefense::ATDUnit& Unit, const FVector& Goal) override;
        Engine::EPathFollowingStatus Advance(TowerDefense::ATDUnit& Unit, float DeltaTime) override;
        void Stop(TowerDefense::ATDUnit& Unit) override;

    private:
        /**
         * @brief 이 거리(m) 안의 목표는 흐름장 목표로 봅니다. 예: 흐름장 목표 (0,-12), 요청 (0.3,-12) → 흐름장으로 갑니다.
         */
        static constexpr float SameGoalRadius{1.0f};

        /**
         * @brief 목표까지 이 칸 수 이하면 도착입니다. 0이면 목표 칸(본진 둘레 칸)에 들어섰을 때입니다.
         * @details 목표가 본진 둘레 전체라서, 앞 적이 한 칸을 차지해도 뒤 적은 옆 둘레 칸으로 갑니다. 그래도 막히면 BlockedTime 뒤 멈춥니다.
         */
        static constexpr std::uint16_t ArriveDistance{0};

        /**
         * @brief 이만큼(초) 목표 쪽으로 한 칸도 못 가면 막힌 것으로 끝냅니다. 엔진 UPathFollowingComponent의 BlockedTime과 같은 값입니다.
         * @details 예: 앞 적이 길을 막아 30칸 → 30칸 → 30칸이 1초 이어지면 Blocked → 유닛은 Idle로 섭니다.
         */
        static constexpr float BlockedTime{1.0f};

        /**
         * @brief 목표 영역(본진 상자) 가장자리에서 이 거리(m) 안이면 도착입니다.
         * @details 둘레 칸(거리 0)은 1m 칸이라 칸 안 어디에 섰는지에 따라 가장자리에서 최대 1.5m 떨어집니다.
         *          그래서 둘레 칸에 들어선 뒤에는 상자의 가장 가까운 점으로 곧장 걸어 이 거리까지 붙습니다.
         *          장애물 둘레 NavMesh 구멍이 약 0.35m라 그보다 조금 크게 둡니다.
         */
        static constexpr float ArriveGap{0.6f};

        /**
         * @brief 흐름장으로 걷는 유닛 하나의 진행 상태입니다.
         */
        struct FFlowMove {
            FVector Goal{};                     ///< 요청 목표(발 높이)입니다. 화살표가 없는 칸에서 NavMesh로 넘길 때 씁니다. NavMesh는 발 높이 목표가 있어야 바닥을 찾습니다.
            std::uint16_t BestDistance{0xFFFF}; ///< 지금까지 가장 가까웠던 칸 수입니다.
            bool FinalApproach{};               ///< 둘레 칸에 한 번 들어섰으면 true. 이후 가장자리로 붙다가 구멍 가장자리 칸(벽 칸)에 들어가도 계속 붙습니다.
            float BestGap{1.0e9f};              ///< 둘레 칸에 들어선 뒤 본진 가장자리까지 가장 가까웠던 거리(m)입니다.
            float TimeWithoutProgress{};        ///< BestDistance(둘레 칸에서는 BestGap)가 줄지 않은 채 지난 시간(초)입니다.
        };

        const TowerDefense::FFlowField& mField;

        /**
         * @brief 지금 흐름장으로 걷는 유닛입니다. 여기 없는 유닛은 NavMesh 방식으로 걷습니다.
         */
        std::unordered_map<const TowerDefense::ATDUnit*, FFlowMove> mFlowUnits{};
    };

}
