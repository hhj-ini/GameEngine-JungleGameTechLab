/**
 * @file ATDTankTower.h
 * @brief 공격하지 않고 체력만 아주 많은 몸빵탑입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "TowerDefense/Combat/ATDTower.h"
#include "ATDTankTower.generated.h"

namespace TowerDefense {

    /**
     * @brief 몸빵탑입니다. 단계 수치는 Balance::TankTowerLevels를 씁니다.
     * @details 공격·치유 같은 능력 없이 적의 길목에서 맞아 주는 벽 역할입니다. 강화하면 최대 체력만 오릅니다.
     *          Attack 컴포넌트는 기본 타워 구성을 따르려고 남아 있을 뿐 쓰지 않습니다(사거리 0).
     */
    UCLASS()
    class ATDTankTower : public TowerDefense::ATDTower {
        GENERATED_BODY()

    public:
        ATDTankTower();
        ~ATDTankTower() override;

        bool InitializeDefaultComponents() override;
        bool GetLevelLayout(Int32 Level, FLevelLayout& Out) const override;
        float GetFootprintSize() const override;

    protected:
        const TowerDefense::Balance::FTowerLevelStats* FindLevelStats(Int32 Level) const override;
        const FTowerPieces* FindLevelPieces(Int32 Level) const override;
        const char* GetEnemyMeshPath() const override;
        float GetPieceScale(Int32 Level) const override;
        const char* GetPowerLabel() const override;
        void TickTower(float DeltaTime) override;
    };

}
