/**
 * @file ATDBuffField.cpp
 * @brief 버프 범위 겉모습 액터 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/ATDBuffField.h"

namespace TowerDefense {

    ATDBuffField::ATDBuffField() = default;

    ATDBuffField::~ATDBuffField() = default;

    const char* ATDBuffField::GetDiscMaterialPath() const {
        return "Materials/BuffOrange.masset";
    }

    const char* ATDBuffField::GetMistParticlePath() const {
        return "Particles/PS_BuffField.masset";
    }

    float ATDBuffField::GetMistAuthoredRadius() const {
        // PS_BuffField는 버프탑 1단계 반경(5m)에 맞춰 만들었습니다.
        return 5.0f;
    }

    bool ATDBuffField::ScaleMistUniformly() const {
        // 스프라이트 불씨뿐이라 높이는 그대로 두고 가로로만 늘입니다.
        return false;
    }

}
