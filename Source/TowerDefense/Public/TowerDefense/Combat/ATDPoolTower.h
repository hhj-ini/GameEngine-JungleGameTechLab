/**
 * @file ATDPoolTower.h
 * @brief 탑 둘레에 늘 장판을 깔아 두고 그 위의 적에게 계속 피해를 주는 타워입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "CoreUObject/TObjectRef.h"
#include "TowerDefense/Combat/ATDTower.h"
#include "ATDPoolTower.generated.h"

namespace TowerDefense {

    /**
     * @brief 장판탑입니다. 단계 수치는 Balance::PoolTowerLevels를 씁니다.
     * @details Attack 컴포넌트는 수치 보관용입니다. Range = 장판 반경, Damage = 장판 위 초당 피해, Cooldown = 피해를 나눠 넣는 간격.
     *          장판은 탑 발밑이 중심이고 쿨타임 없이 늘 깔려 있으며, 반경 안의 적에게 지속 피해를 줍니다.
     *          겉모습은 별도 액터(ATDPoolField)입니다. 이유는 ATDPoolField.h에 적었습니다.
     */
    UCLASS()
    class ATDPoolTower : public TowerDefense::ATDTower {
        GENERATED_BODY()

    public:
        ATDPoolTower();
        ~ATDPoolTower() override;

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
        void ShowField(float Radius);

        // 장판 겉모습 액터입니다. 처음 깔 때 만들고 타워가 사라질 때 같이 지웁니다.
        CoreUObject::TObjectRef<Engine::AActor> mField{};
        // 다음 피해를 넣기까지 모인 시간입니다.
        float mDamageTimer{};
    };

}
