#pragma once

#include "TowerDefense/Combat/ATDProjectile.h"
#include "ATDLobProjectile.generated.h"

namespace TowerDefense {

    /**
     * @brief 포물선으로 던지는 발사체입니다. 예: 포도가 자기 포도알 하나를 던짐. (B)
     * @details 판정과 이동은 부모(ATDProjectile)처럼 땅 위 직선으로 하고, 보이는 높이만 포물선을 더합니다.
     *          높이 = 4 × Arc × t × (1 - t), t = 간 거리 / 전체 거리. 예: Arc 1.5m, 가운데(t 0.5) → 1.5m 위.
     *          모양(메시·재질·크기·높이)과 착탄 이펙트는 던진 유닛(Info.Instigator)의 값을 읽어 씁니다.
     */
    UCLASS()
    class ATDLobProjectile : public TowerDefense::ATDProjectile {
        GENERATED_BODY()

    public:
        void Launch(Engine::AActor* Target, const FVector& AimPoint, const TowerDefense::FDamageInfo& Info, float SplashRadius, TowerDefense::ETeam HitTeam) override;

        void Tick(float DeltaTime) override;

    protected:
        void FinishImpact(bool Hit) override;

    private:
        FVector mStart{};
        float mTotal{};
        float mArc{};
        FVector mGround{};          ///< 높이를 빼고 땅 위를 직선으로 가는 위치입니다. 부모 이동은 이 위치로 합니다.
        Core::FString mImpactEffect{};
        CoreUObject::TObjectRef<Engine::AActor> mSplash{};
        float mFadeRemaining{-1.0f};   ///< 착탄 뒤 즙 이펙트를 보여 주고 지울 때까지 남은 초. 음수면 아직 날아가는 중입니다.
    };

}
