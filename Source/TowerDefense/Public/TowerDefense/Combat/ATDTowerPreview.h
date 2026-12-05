/**
 * @file ATDTowerPreview.h
 * @brief 타워 설치 미리보기에 실제 타워 모양을 반투명하게 그리는 액터입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "Engine/AActor.h"
#include "TowerDefense/Combat/ATDTower.h"
#include "ATDTowerPreview.generated.h"

namespace TowerDefense {

    /**
     * @brief 고른 타워 종류의 1단계 모양을 초록(설치 가능)·빨강(불가) 반투명으로 보여 줍니다. (소유: C)
     * @details 모양은 ATDTower::FindClassLayout으로 타워와 같은 조각표에서 읽습니다. 그림만 맡아 충돌·피킹·그림자가 없습니다.
     *          이 엔진은 컴포넌트 Transform이 월드 기준이라 칸마다 월드 위치로 맞춥니다.
     */
    UCLASS()
    class ATDTowerPreview : public Engine::AActor {
        GENERATED_BODY()

    public:
        ATDTowerPreview();
        ~ATDTowerPreview() override;

        bool InitializeDefaultComponents() override;

        /** @brief TowerClass 모양을 Feet(바닥)에 보입니다. Blocked면 빨강, 아니면 초록입니다. */
        void ShowTower(const CoreUObject::UClass* TowerClass, const FVector& Feet, bool Blocked);
        void HideTower();

    private:
        // 마지막으로 그린 상태입니다. 같으면 매 프레임 메시·머티리얼을 다시 쓰지 않습니다.
        const CoreUObject::UClass* mClass{};
        // mClass의 1단계 모양입니다. 종류가 바뀔 때만 다시 읽습니다.
        TowerDefense::ATDTower::FLevelLayout mLayout{};
        FVector mFeet{};
        bool mBlocked{};
        bool mVisible{};
    };

}
