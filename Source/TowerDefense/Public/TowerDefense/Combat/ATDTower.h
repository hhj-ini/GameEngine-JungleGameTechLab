/**
 * @file ATDTower.h
 * @brief 설치형 타워 액터입니다. 메시 + 전투 대상(Health) + 공격(Attack)으로 이루어집니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "Engine/AActor.h"
#include "ATDTower.generated.h"


namespace Engine {
    class UStaticMeshComponent;
}

namespace TowerDefense {

    class UAttackComponent;
    class UHealthComponent;
    class UTDBuildingComponent;

    UCLASS()
        class ATDTower : public Engine::AActor {
        GENERATED_BODY()

        public:
            ATDTower();
            ~ATDTower() override;

            bool InitializeDefaultComponents() override;
            void BeginPlay() override;
            void Tick(float DeltaTime) override;

            bool TryUpgrade(Core::FString& Reason);
            Int32 GetLevel() const;

            Engine::UStaticMeshComponent* GetMeshComponent() const;
            TowerDefense::UHealthComponent* GetHealthComponent() const;
            TowerDefense::UAttackComponent* GetAttackComponent() const;
            TowerDefense::UTDBuildingComponent* GetBuildingComponent() const;


        private:
            void ApplyLevelStats();
            void ApplyLevelVisual();
            void RefreshUpgradeState();
            void HandleDeath(Engine::AActor* Killer);

            // 죽으면 켜고, 다음 Tick에 제거합니다.
            bool mPendingRemoval{};

            // 맵에 정한 1단계 최대 체력입니다. 단계 배율은 이 값에 곱합니다. 0이면 아직 읽지 않았습니다.
            float mBaseMaxHP{};

            /**
             * @brief 현재 단계입니다. 맵에 2·3단계 타워를 바로 놓을 수 있게 저장합니다.
             */
            UPROPERTY(Edit, Serialize, Category = "Tower")
            Int32 mLevel{ 1 };
    };

}