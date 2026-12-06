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
     * @brief 바닥에 투영되어 주인을 따라다니는 버프 범위 데칼(Textures/Effects/BuffFieldDecal.png) 액터입니다. (소유: C)
     * @details 버프는 버프탑 또는 오라 유닛(Sol 등)이 겁니다. 따로 액터로 두는 이유는 ATDPoolField와 같습니다.
     */
    UCLASS()
    class ATDBuffField : public TowerDefense::ATDPoolField {
        GENERATED_BODY()

    public:
        ATDBuffField();
        ~ATDBuffField() override;

    protected:
        const char* GetDecalTexturePath() const override;
        const char* GetMistParticlePath() const override;
    };

}
