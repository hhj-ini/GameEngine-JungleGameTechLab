/**
 * @file ATDHealingTower.h
 * @brief 공격하지 않고, 사거리 안의 다친 아군 유닛·타워를 주기적으로 치유하는 타워입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "TowerDefense/Combat/ATDTower.h"
#include "ATDHealingTower.generated.h"

namespace TowerDefense {

    /**
     * @brief 치유탑입니다. 단계 수치는 Balance::HealingTowerLevels를 씁니다.
     * @details Attack 컴포넌트는 수치 보관용입니다. Range = 치유 반경, Damage = 1회 치유량, Cooldown = 치유 간격.
     *          본진과 자기 자신은 치유하지 않습니다.
     */
    UCLASS()
    class ATDHealingTower : public TowerDefense::ATDTower {
        GENERATED_BODY()

    public:
        ATDHealingTower();
        ~ATDHealingTower() override;

        bool InitializeDefaultComponents() override;
        void Tick(float DeltaTime) override;
        void EndPlay() override;

    protected:
        const TowerDefense::Balance::FTowerLevelStats* FindLevelStats(Int32 Level) const override;
        const FTowerPieces* FindLevelPieces(Int32 Level) const override;
        const char* GetEnemyMeshPath() const override;
        float GetPieceScale(Int32 Level) const override;
        const char* GetPowerLabel() const override;
        void TickTower(float DeltaTime) override;

    private:
        // 치유 반경만큼 초록 장판(ATDHealField)을 깔고, 없으면 만듭니다.
        void ShowField(float Radius);

        // 치유 장판 겉모습 액터입니다. 타워가 사라질 때 함께 지웁니다.
        CoreUObject::TObjectRef<Engine::AActor> mField{};

        // 다음 치유까지 남은 시간입니다. 치유할 대상이 없으면 0에 머물러, 누가 다치는 즉시 치유합니다.
        float mHealCooldown{};
    };

}
