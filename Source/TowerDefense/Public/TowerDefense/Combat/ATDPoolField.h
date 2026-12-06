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
     * @brief 바닥에 투영되는 장판 데칼(Textures/Effects/PoolFieldDecal.png)과 피어오르는 연기 파티클(Particles/PS_PoolField.masset)입니다. 피해는 장판탑이 넣습니다. (소유: C)
     * @details 장판을 타워의 컴포넌트로 두면 타워의 경계가 장판 끝까지 커져,
     *          적 유닛이 목표 크기(ATDUnit의 GetTargetRadius)를 잴 때 장판까지 타워로 봅니다. 그래서 따로 둡니다(ATDLaserBeam과 같은 이유).
     *          이 엔진은 컴포넌트 Transform이 월드 기준이라, 데칼·파티클 위치도 월드 좌표로 맞춥니다.
     */
    UCLASS()
    class ATDPoolField : public Engine::AActor {
        GENERATED_BODY()

    public:
        ATDPoolField();
        ~ATDPoolField() override;

        bool InitializeDefaultComponents() override;

        /** @brief Center(바닥)를 중심으로 반경 Radius(m) 장판을 보입니다. 반경이 바뀌면 크기만 맞춥니다. */
        virtual void ShowField(const FVector& Center, float Radius);
        virtual void HideField();

    protected:
        // 겉모습을 바꾸는 파생 장판(ATDHealField, ATDBuffField 등)이 덮어씁니다.
        virtual const char* GetDecalTexturePath() const;
        virtual float GetDecalOpacity() const;
        /** @brief 떠오르는 파티클 에셋 경로입니다. nullptr 또는 빈 문자열이면 파티클 컴포넌트를 만들지 않습니다. */
        virtual const char* GetMistParticlePath() const;
        /** @brief 파티클 에셋을 만든 기준 반경(m)입니다. 실제 반경과의 비율로 파티클 컴포넌트를 늘입니다. */
        virtual float GetMistAuthoredRadius() const;
        /** @brief true면 파티클을 높이까지 같은 비율로 키웁니다. 메시 파티클이 납작하게 찌그러지지 않게 합니다. */
        virtual bool ScaleMistUniformly() const;

    private:
        // 마지막으로 맞춘 중심과 반경입니다. 같으면 매 프레임 Transform을 다시 쓰지 않습니다.
        FVector mCenter{};
        float mRadius{ -1.0f };
        bool mVisible{};
    };

}
