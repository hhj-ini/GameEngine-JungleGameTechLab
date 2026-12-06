/**
 * @file ATDBuffField.cpp
 * @brief 버프 범위 데칼 액터 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/ATDBuffField.h"

namespace TowerDefense {

    ATDBuffField::ATDBuffField() = default;

    ATDBuffField::~ATDBuffField() = default;

    const char* ATDBuffField::GetDecalTexturePath() const {
        return "Textures/Effects/BuffFieldDecal.png";
    }

    const char* ATDBuffField::GetMistParticlePath() const {
        return nullptr;
    }

}
