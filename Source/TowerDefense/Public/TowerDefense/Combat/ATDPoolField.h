/**
 * @file ATDPoolField.h
 * @brief 장판탑이 바닥에 까는 피해 장판입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "Engine/AActor.h"
#include "TowerDefense/Core/TowerDefenseTypes.h"
#include "ATDPoolField.generated.h"

namespace TowerDefense {

    /**
     * @brief 잠시 바닥에 남아 위를 지나는 적에게 계속 피해를 주는 보라 장판입니다. (소유: C)
     * @details 반투명 보라 원판과 피어오르는 연기 파티클(Particles/PS_PoolField.masset)로 그립니다.
     *          Balance::PoolTickInterval마다 반경 안의 적에게 초당 피해를 나눠 넣고,
     *          잃은 체력이 많은 적일수록 Balance::PoolMissingHPBonus배까지 더 아프게 합니다.
     *          체력이 없어 적이 노릴 수 없고, Balance::PoolDuration이 지나면 사라집니다.
     */
    UCLASS()
    class ATDPoolField : public Engine::AActor {
        GENERATED_BODY()

    public:
        ATDPoolField();
        ~ATDPoolField() override;

        bool InitializeDefaultComponents() override;
        void Tick(float DeltaTime) override;

        /**
         * @param[in] Info Amount는 초당 피해입니다. Instigator는 장판탑입니다.
         */
        void Start(const TowerDefense::FDamageInfo& Info, float Radius, float Duration, TowerDefense::ETeam HitTeam);

    private:
        void DealDamage(float Seconds);
        void UpdateDiscScale();

        TowerDefense::FDamageInfo mInfo{};
        TowerDefense::ETeam mHitTeam{ TowerDefense::ETeam::Neutral };
        float mRadius{};
        float mDuration{};
        float mAge{};
        float mDamageTimer{};
        bool mStarted{};
    };

}
