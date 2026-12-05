/**
 * @file ATDPoolTower.h
 * @brief 적 발밑에 피해 장판을 까는 타워입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "TowerDefense/Combat/ATDTower.h"
#include "ATDPoolTower.generated.h"

namespace TowerDefense {

    /**
     * @brief 장판탑입니다. 단계 수치는 Balance::PoolTowerLevels를 씁니다.
     * @details Attack 컴포넌트는 수치 보관용입니다. Range = 장판을 까는 사거리, Damage = 장판 위 초당 피해, Cooldown = 장판을 새로 까는 간격.
     *          사거리 안 적이 가장 많이 모인 자리를 골라 ATDPoolField를 깝니다. 장판은 타워가 부서져도 시간이 다할 때까지 남습니다.
     */
    UCLASS()
    class ATDPoolTower : public TowerDefense::ATDTower {
        GENERATED_BODY()

    public:
        ATDPoolTower();
        ~ATDPoolTower() override;

        bool InitializeDefaultComponents() override;

    protected:
        const TowerDefense::Balance::FTowerLevelStats* FindLevelStats(Int32 Level) const override;
        const FTowerPieces* FindLevelPieces(Int32 Level) const override;
        const char* GetPowerLabel() const override;
        void TickTower(float DeltaTime) override;

    private:
        bool CastPool(const FVector& Center);

        // 다음 장판을 깔 수 있을 때까지 남은 시간입니다.
        float mCastCooldown{};
    };

}
