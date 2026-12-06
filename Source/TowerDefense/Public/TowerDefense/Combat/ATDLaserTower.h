/**
 * @file ATDLaserTower.h
 * @brief 반경 안의 적에게 레이저를 붙여 따라가며 지지는 타워입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "CoreUObject/TObjectRef.h"
#include "TowerDefense/Combat/ATDTower.h"

#include <array>
#include <cstddef>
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
        bool GetLevelLayout(Int32 Level, FLevelLayout& Out) const override;

    protected:
        const TowerDefense::Balance::FTowerLevelStats* FindLevelStats(Int32 Level) const override;
        const FTowerPieces* FindLevelPieces(Int32 Level) const override;
        const char* GetEnemyMeshPath() const override;
        float GetPieceScale(Int32 Level) const override;
        const char* GetPowerLabel() const override;
        void TickTower(float DeltaTime) override;

    private:
        void ShowBeam(std::size_t Eye, const FVector& From, const FVector& To);
        // 판다 몸을 DesiredYaw(Z축 라디안) 쪽으로 TurnRate만큼 돌립니다.
        void TurnToward(float DesiredYaw, float DeltaTime);
        // 판다 몸의 월드 회전(액터 회전 x 고개 방향)입니다. 눈 위치도 이 회전을 따릅니다.
        FQuat GetFacing() const;
        void HideBeam();
        /** @brief 대상을 놓으면 열기와 피해 간격을 처음으로 되돌립니다. */
        void ReleaseTarget();

        CoreUObject::TObjectRef<Engine::AActor> mTarget{};
        // 판다 두 눈(왼쪽, 오른쪽)의 빔입니다. 별도 액터(ATDLaserBeam)라 처음 쏠 때 만들고 타워가 사라질 때 같이 지웁니다.
        std::array<CoreUObject::TObjectRef<Engine::AActor>, 2> mBeams{};
        // 판다가 지금 보는 방향(Z축 라디안)입니다. 처음엔 카메라 쪽(90도)입니다.
        float mYaw{ 1.5707963f };
        // 지금 대상을 지진 시간입니다. 피해 배율과 빔 굵기가 이 값을 따릅니다.
        float mLockSeconds{};
        // 다음 피해를 넣기까지 모인 시간입니다.
        float mDamageTimer{};
        // 빔이 일렁이는 효과에 쓰는 시간입니다.
        float mFlickerTime{};
    };

}
