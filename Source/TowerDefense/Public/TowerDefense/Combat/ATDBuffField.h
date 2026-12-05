/**
 * @file ATDBuffField.h
 * @brief 버프탑 둘레에 깔리는 버프 범위의 겉모습만 맡는 액터입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "TowerDefense/Combat/ATDPoolField.h"
#include "ATDBuffField.generated.h"

namespace TowerDefense {

    /**
     * @brief 반투명 주황 원판(Materials/BuffOrange.masset)과 불씨가 솟는 파티클(Particles/PS_BuffField.masset)입니다. (소유: C)
     * @details 버프는 버프탑이 겁니다. 따로 액터로 두는 이유는 ATDPoolField와 같습니다.
     */
    UCLASS()
    class ATDBuffField : public TowerDefense::ATDPoolField {
        GENERATED_BODY()

    public:
        ATDBuffField();
        ~ATDBuffField() override;

    protected:
        const char* GetDiscMaterialPath() const override;
        const char* GetMistParticlePath() const override;
        float GetMistAuthoredRadius() const override;
        bool ScaleMistUniformly() const override;
    };

}
