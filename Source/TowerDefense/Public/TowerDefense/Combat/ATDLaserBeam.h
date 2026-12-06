/**
 * @file ATDLaserBeam.h
 * @brief 레이저탑이 쏘는 빔의 겉모습만 맡는 액터입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "Engine/AActor.h"
#include "ATDLaserBeam.generated.h"

namespace Engine {
    class UParticleSystemComponent;
}

namespace TowerDefense {

    /**
     * @brief 두 점 사이에 레이저 빔 파티클(Particles/PS_LaserBeam.masset)을 띄웁니다. 피해는 레이저탑이 넣고, 이 액터는 그리기만 합니다. (소유: C)
     * @details 빔을 타워의 컴포넌트로 두면 타워의 경계가 빔 끝까지 커져,
     *          적 유닛이 목표 크기(ATDUnit의 GetTargetRadius)를 잴 때 빔까지 타워로 봅니다. 그래서 따로 둡니다.
     *          에셋의 빔은 에미터 Y축으로 6m 뻗습니다. 액터 Y 크기로 길이를, X 크기로 굵기 배율을 맞춥니다.
     */
    UCLASS()
    class ATDLaserBeam : public Engine::AActor {
        GENERATED_BODY()

    public:
        ATDLaserBeam();
        ~ATDLaserBeam() override;

        bool InitializeDefaultComponents() override;

        /** @brief From에서 To까지 빔을 띄웁니다. WidthScale은 에셋 굵기에 곱하는 배율입니다. */
        void ShowBeam(const FVector& From, const FVector& To, float WidthScale);
        void HideBeam();

    private:
        Engine::UParticleSystemComponent* FindEffect(const char* Name);

        // 파티클을 켜 두었는지입니다. 켤 때 한 번만 다시 시작합니다.
        bool mVisible{};
    };

}
