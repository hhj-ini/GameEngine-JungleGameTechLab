/**
 * @file ATDDrone.h
 * @brief 벌레탑이 내보내는 자폭 벌레입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "CoreUObject/TObjectRef.h"
#include "Engine/AActor.h"
#include "TowerDefense/Core/TowerDefenseTypes.h"
#include "ATDDrone.generated.h"

namespace TowerDefense {

    /**
     * @brief 바닥을 기어 표적을 쫓다가 닿으면 터지는 벌레입니다. (소유: C)
     * @details 짧게 내달렸다 멈칫하기를 반복하며 좌우로 지그재그로 기어가고, 가는 방향으로 몸을 돌립니다.
     *          길찾기를 쓰지 않고 표적을 곧장 쫓으며, 높이는 표적 발밑 높이를 천천히 따라갑니다. 체력이 없어 적이 노릴 수 없습니다.
     *          표적이 도중에 죽으면 주변에서 가장 가까운 적으로 바꾸고, 수명 안에 못 찾으면 터지지 않고 사라집니다.
     */
    UCLASS()
    class ATDDrone : public Engine::AActor {
        GENERATED_BODY()

    public:
        ATDDrone();
        ~ATDDrone() override;

        bool InitializeDefaultComponents() override;
        void Tick(float DeltaTime) override;

        /**
         * @param[in] Target 처음 쫓을 대상입니다.
         * @param[in] Info 폭발 피해입니다. Instigator는 벌레탑입니다.
         * @param[in] SeekRadius 표적을 잃었을 때 새 표적을 찾는 반경입니다.
         */
        void Launch(Engine::AActor* Target, const TowerDefense::FDamageInfo& Info, float SplashRadius, float SeekRadius, TowerDefense::ETeam HitTeam);

        bool IsLaunched() const;

    private:
        void Explode(const FVector& Center);

        CoreUObject::TObjectRef<Engine::AActor> mTarget{};
        TowerDefense::FDamageInfo mInfo{};
        float mSplashRadius{};
        float mSeekRadius{};
        TowerDefense::ETeam mHitTeam{ TowerDefense::ETeam::Neutral };
        float mLifetime{};
        float mSeekCooldown{};
        // 걸음 주기 시간과, 여러 마리가 박자를 맞추지 않게 흩는 위상입니다.
        float mGaitTime{};
        float mGaitOffset{};
        // 지금 기어가는 바닥 높이입니다. 표적 발밑 높이를 천천히 따라갑니다.
        float mGroundZ{};
        bool mLaunched{};
    };

}
