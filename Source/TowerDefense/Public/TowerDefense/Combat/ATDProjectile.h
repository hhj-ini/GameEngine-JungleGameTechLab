#pragma once

#include "CoreUObject/TObjectRef.h"
#include "Engine/AActor.h"
#include "TowerDefense/Core/TowerDefenseTypes.h"
#include "ATDProjectile.generated.h"

namespace Engine {
    class UStaticMeshComponent;
}

namespace TowerDefense {

    /**
     * @brief 발사체입니다. (소유: C)
     * @details 유도하지 않고 Launch 때 받은 조준점으로 곧게 날아갑니다.
     *          착탄 시 대상이 조준점 근처에 있으면 맞고, 아니면 빗나갑니다. 대상이 도중에 죽어도 조준점에서 터집니다.
     */
    UCLASS()
        class ATDProjectile : public Engine::AActor {
        GENERATED_BODY()

        public:
            ATDProjectile();
            ~ATDProjectile() override;

            bool InitializeDefaultComponents() override;
            void Tick(float DeltaTime) override;

            // 조준점을 향해 날려보냄
            virtual void Launch(Engine::AActor* Target, const FVector& AimPoint, const TowerDefense::FDamageInfo& Info, float SplashRadius, TowerDefense::ETeam HitTeam);

            float GetSpeed() const;
            Engine::UStaticMeshComponent* GetMeshComponent() const;

        protected:
            virtual void FinishImpact(bool Hit);

        private:
            void Impact();

         
            UPROPERTY(Edit, Serialize, Category = "Projectile")
            float mSpeed{ 12.0f };

            
            UPROPERTY(Edit, Serialize, Category = "Projectile")
            float mHitTolerance{ 0.3f };

            
            UPROPERTY(Edit, Serialize, Category = "Projectile")
            float mMaxLifetime{ 5.0f };

            CoreUObject::TObjectRef<Engine::AActor> mTarget{};
            FVector mAimPoint{};
            TowerDefense::FDamageInfo mInfo{};
            float mSplashRadius{};
            TowerDefense::ETeam mHitTeam{ TowerDefense::ETeam::Neutral };
            float mLifetime{};
            bool mLaunched{};
    };

}
