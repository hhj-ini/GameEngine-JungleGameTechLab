/**
 * @file ATDPoolField.h
 * @brief 장판탑 둘레에 깔리는 장판의 겉모습만 맡는 액터입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "Engine/AActor.h"
#include "ATDPoolField.generated.h"

namespace TowerDefense {

    /**
     * @brief 반투명 보라 원판과 피어오르는 연기 파티클(Particles/PS_PoolField.masset)입니다. 피해는 장판탑이 넣습니다. (소유: C)
     * @details 장판을 타워의 컴포넌트로 두면 타워의 경계가 장판 끝까지 커져,
     *          적 유닛이 목표 크기(ATDUnit의 GetTargetRadius)를 잴 때 장판까지 타워로 봅니다. 그래서 따로 둡니다(ATDLaserBeam과 같은 이유).
     *          이 엔진은 컴포넌트 Transform이 월드 기준이라, 원판·연기 위치도 월드 좌표로 맞춥니다.
     */
    UCLASS()
    class ATDPoolField : public Engine::AActor {
        GENERATED_BODY()

    public:
        ATDPoolField();
        ~ATDPoolField() override;

        bool InitializeDefaultComponents() override;

        /** @brief Center(바닥)를 중심으로 반경 Radius(m) 장판을 보입니다. 반경이 바뀌면 크기만 맞춥니다. */
        void ShowField(const FVector& Center, float Radius);
        void HideField();

    private:
        // 마지막으로 맞춘 중심과 반경입니다. 같으면 매 프레임 Transform을 다시 쓰지 않습니다.
        FVector mCenter{};
        float mRadius{ -1.0f };
        bool mVisible{};
    };

}
