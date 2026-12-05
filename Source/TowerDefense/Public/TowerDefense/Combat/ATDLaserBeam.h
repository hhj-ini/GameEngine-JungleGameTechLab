/**
 * @file ATDLaserBeam.h
 * @brief 레이저탑이 쏘는 빔의 겉모습만 맡는 액터입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "Engine/AActor.h"
#include "ATDLaserBeam.generated.h"

namespace TowerDefense {

    /**
     * @brief 두 점 사이에 늘인 빨간 막대입니다. 피해는 레이저탑이 넣고, 이 액터는 그리기만 합니다. (소유: C)
     * @details 빔을 타워의 컴포넌트로 두면 타워의 경계가 빔 끝까지 커져,
     *          적 유닛이 목표 크기(ATDUnit의 GetTargetRadius)를 잴 때 빔까지 타워로 봅니다. 그래서 따로 둡니다.
     */
    UCLASS()
    class ATDLaserBeam : public Engine::AActor {
        GENERATED_BODY()

    public:
        ATDLaserBeam();
        ~ATDLaserBeam() override;

        bool InitializeDefaultComponents() override;

        /** @brief From에서 To까지 굵기 Width(m)로 빔을 그립니다. */
        void ShowBeam(const FVector& From, const FVector& To, float Width);
        void HideBeam();
    };

}
