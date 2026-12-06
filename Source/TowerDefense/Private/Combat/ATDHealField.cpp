/**
 * @file ATDHealField.cpp
 * @brief 치유 장판 겉모습 액터 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/ATDHealField.h"

namespace TowerDefense {

    ATDHealField::ATDHealField() = default;

    ATDHealField::~ATDHealField() = default;

    const char* ATDHealField::GetDecalTexturePath() const {
        return "Textures/Effects/HealFieldDecal.png";
    }

    const char* ATDHealField::GetMistParticlePath() const {
        return "Particles/PS_HealField.masset";
    }

    float ATDHealField::GetMistAuthoredRadius() const {
        // PS_HealField는 치유탑 1단계 반경(5m)에 맞춰 만들었습니다.
        return 5.0f;
    }

    bool ATDHealField::ScaleMistUniformly() const {
        return true;
    }

}
