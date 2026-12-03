/**
 * @file IMovementProvider.h
 * @brief 유닛 이동 방식을 바꿔 끼우는 지점입니다. 첫 통합은 NavMesh, 발표는 적 웨이브용 플로우 필드입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "Core/Math/FVector.h"
#include "Engine/Component/UPathFollowingComponent.h"

namespace TowerDefense {

    class ATDUnit;

    /**
     * @brief 목적지까지 유닛을 옮기는 방법입니다. (소유: B)
     * @details 유닛은 이 인터페이스만 부릅니다. NavMesh 구현을 플로우 필드 구현으로 바꿔도 유닛 코드는 그대로입니다.
     */
    class IMovementProvider {
    public:
        virtual ~IMovementProvider() = default;

        /**
         * @brief Goal로 가는 이동을 시작합니다. 갈 수 없으면 false입니다.
         */
        virtual bool RequestMove(TowerDefense::ATDUnit& Unit, const FVector& Goal) = 0;

        /**
         * @brief 한 프레임 이동을 진행하고 상태(이동 중/도착/실패)를 돌려줍니다.
         */
        virtual Engine::EPathFollowingStatus Advance(TowerDefense::ATDUnit& Unit, float DeltaTime) = 0;

        /**
         * @brief 진행 중인 이동을 멈춥니다.
         */
        virtual void Stop(TowerDefense::ATDUnit& Unit) = 0;
    };

}
