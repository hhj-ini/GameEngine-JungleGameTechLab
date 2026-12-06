/**
 * @file ATDHealField.h
 * @brief 치유탑 둘레에 깔리는 치유 장판의 겉모습만 맡는 액터입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "TowerDefense/Combat/ATDPoolField.h"
#include "ATDHealField.generated.h"

namespace TowerDefense {

    /**
     * @brief 바닥 초록 데칼(Textures/Effects/HealFieldDecal.png)과 나침반 마크가 떠오르는 파티클(Particles/PS_HealField.masset)입니다. (소유: C)
     * @details 치유는 치유탑이 합니다. 따로 액터로 두는 이유는 ATDPoolField와 같습니다.
     *          파티클 안에 메시 파티클이 있어, 반경이 바뀌면 높이까지 같은 비율로 키워 모양이 찌그러지지 않게 합니다.
     */
    UCLASS()
    class ATDHealField : public TowerDefense::ATDPoolField {
        GENERATED_BODY()

    public:
        ATDHealField();
        ~ATDHealField() override;

    protected:
        const char* GetDecalTexturePath() const override;
        const char* GetMistParticlePath() const override;
        float GetMistAuthoredRadius() const override;
        bool ScaleMistUniformly() const override;
    };

}
