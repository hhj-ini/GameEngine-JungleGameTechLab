/**
 * @file ATDDroneTower.h
 * @brief 반경 안에 적이 오면 자폭 벌레를 내보내는 타워입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "CoreUObject/TObjectRef.h"
#include "TowerDefense/Combat/ATDTower.h"
#include "ATDDroneTower.generated.h"

namespace TowerDefense {

    /**
     * @brief 자폭 벌레탑입니다. 단계 수치는 Balance::DroneTowerLevels를 씁니다.
     * @details Attack 컴포넌트는 수치 보관용입니다. Range = 적 감지 반경, Damage = 벌레 폭발 피해, Cooldown = 벌레 생산 간격.
     *          동시에 나가 있는 벌레는 Balance::DroneMaxActive마리까지입니다.
     */
    UCLASS()
    class ATDDroneTower : public TowerDefense::ATDTower {
        GENERATED_BODY()

    public:
        ATDDroneTower();
        ~ATDDroneTower() override;

        bool InitializeDefaultComponents() override;

    protected:
        const TowerDefense::Balance::FTowerLevelStats* FindLevelStats(Int32 Level) const override;
        const FTowerPieces* FindLevelPieces(Int32 Level) const override;
        const char* GetEnemyMeshPath() const override;
        float GetEnemyPieceScale(Int32 Level) const override;
        const char* GetPowerLabel() const override;
        void TickTower(float DeltaTime) override;

    private:
        bool LaunchDrone(Engine::AActor* Target);

        // 다음 벌레를 내보낼 수 있을 때까지 남은 시간입니다.
        float mLaunchCooldown{};
        // 이 타워가 내보낸 벌레입니다. 터지거나 사라진 것은 Tick마다 걸러 냅니다.
        Core::TArray<CoreUObject::TObjectRef<Engine::AActor>> mDrones{};
    };

}
