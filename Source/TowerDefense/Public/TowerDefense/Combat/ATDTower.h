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

    /**
     * @brief 사거리 안의 적을 자동으로 공격하는 타워입니다. (소유: C)
     * @details 새 타워 종류는 이 클래스를 파생하거나 Attack 수치만 바꿔서 만듭니다.
     */
    UCLASS()
        class ATDTower : public Engine::AActor {
        GENERATED_BODY()

        public:
            ATDTower();
            ~ATDTower() override;

            bool InitializeDefaultComponents() override;

            Engine::UStaticMeshComponent* GetMeshComponent() const;
            TowerDefense::UHealthComponent* GetHealthComponent() const;
            TowerDefense::UAttackComponent* GetAttackComponent() const;
    };

}