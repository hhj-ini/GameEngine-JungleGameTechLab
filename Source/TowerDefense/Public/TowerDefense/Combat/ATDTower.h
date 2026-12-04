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

    UCLASS()
        class ATDTower : public Engine::AActor {
        GENERATED_BODY()

        public:
            ATDTower();
            ~ATDTower() override;

            bool InitializeDefaultComponents() override;

            void Tick(float DeltaTime) override;


            Engine::UStaticMeshComponent* GetMeshComponent() const;
            TowerDefense::UHealthComponent* GetHealthComponent() const;
            TowerDefense::UAttackComponent* GetAttackComponent() const;
    };

}