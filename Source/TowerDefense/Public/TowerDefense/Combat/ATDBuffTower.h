/**
 * @file ATDBuffTower.h
 * @brief 공격하지 않고, 반경 안 아군 타워·유닛의 공격력을 올려 주는 버프탑입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "TowerDefense/Combat/ATDTower.h"
#include "ATDBuffTower.generated.h"

namespace TowerDefense {

    /**
     * @brief 버프탑(공격력 증가탑)입니다. 단계 수치는 Balance::BuffTowerLevels를 씁니다. (소유: C)
     * @details Attack 컴포넌트는 수치 보관용입니다. Range = 버프 반경, Damage = 피해 배율, Cooldown = 버프를 다시 거는 간격.
     *          범위 안 아군의 UAttackComponent에 Balance::BuffLingerSeconds짜리 버프를 계속 다시 걸어,
     *          범위 안에 있는 동안만 효과가 이어집니다. 다른 버프탑과 본진은 건너뜁니다.
     *          테크 트리에서는 치유탑과 장판탑을 모두 가져야 열립니다(TowerDefenseTech.h).
     */
    UCLASS()
    class ATDBuffTower : public TowerDefense::ATDTower {
        GENERATED_BODY()

    public:
        ATDBuffTower();
        ~ATDBuffTower() override;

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
        // 버프 반경만큼 주황 장판(ATDBuffField)을 깔고, 없으면 만듭니다.
        void ShowField(float Radius);

        // 버프 범위 겉모습 액터입니다. 타워가 사라질 때 함께 지웁니다.
        CoreUObject::TObjectRef<Engine::AActor> mField{};

        // 다음 버프까지 남은 시간입니다.
        float mBuffTimer{};
    };

}
