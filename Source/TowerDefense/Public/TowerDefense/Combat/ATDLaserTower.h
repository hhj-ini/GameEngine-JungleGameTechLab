/**
 * @file ATDLaserTower.h
 * @brief 반경 안의 적에게 레이저를 붙여 따라가며 지지는 타워입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "CoreUObject/TObjectRef.h"
#include "TowerDefense/Combat/ATDTower.h"
#include "ATDLaserTower.generated.h"

namespace Engine {
    class UStaticMeshComponent;
}

namespace TowerDefense {

    /**
     * @brief 레이저탑입니다. 단계 수치는 Balance::LaserTowerLevels를 씁니다.
     * @details Attack 컴포넌트는 수치 보관용입니다. Range = 사거리, Damage = 초당 피해, Cooldown = 피해를 나눠 넣는 간격.
     *          발사체 없이 꼭대기에서 대상까지 빔 파티클(ATDLaserBeam 액터)을 매 프레임 이어 그립니다.
     *          빔을 타워 컴포넌트로 두지 않는 이유는 ATDLaserBeam.h에 적었습니다(적이 빔까지 타워로 봄).
     *          같은 대상을 오래 지질수록 피해가 Balance::LaserMaxRamp배까지 오르고, 대상을 바꾸면 처음부터입니다.
     */
    UCLASS()
    class ATDLaserTower : public TowerDefense::ATDTower {
        GENERATED_BODY()

    public:
        ATDLaserTower();
        ~ATDLaserTower() override;

        bool InitializeDefaultComponents() override;
        void Tick(float DeltaTime) override;
        void EndPlay() override;

    protected:
        const TowerDefense::Balance::FTowerLevelStats* FindLevelStats(Int32 Level) const override;
        const FTowerPieces* FindLevelPieces(Int32 Level) const override;
        const char* GetPowerLabel() const override;
        void TickTower(float DeltaTime) override;

    private:
        void ShowBeam(const FVector& From, const FVector& To);
        void HideBeam();
        /** @brief 대상을 놓으면 열기와 피해 간격을 처음으로 되돌립니다. */
        void ReleaseTarget();

        CoreUObject::TObjectRef<Engine::AActor> mTarget{};
        // 빔은 별도 액터(ATDLaserBeam)입니다. 처음 쏠 때 만들고 타워가 사라질 때 같이 지웁니다.
        CoreUObject::TObjectRef<Engine::AActor> mBeam{};
        // 지금 대상을 지진 시간입니다. 피해 배율과 빔 굵기가 이 값을 따릅니다.
        float mLockSeconds{};
        // 다음 피해를 넣기까지 모인 시간입니다.
        float mDamageTimer{};
        // 빔이 일렁이는 효과에 쓰는 시간입니다.
        float mFlickerTime{};
    };

}
