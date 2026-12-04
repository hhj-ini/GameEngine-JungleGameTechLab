/**
 * @file ATDBase.h
 * @brief 아군·적 본진 액터입니다. 이 액터가 파괴되면 승패가 정해집니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "Engine/AActor.h"
#include "TowerDefense/Core/TowerDefenseTypes.h"
#include "ATDBase.generated.h"

namespace Engine {
    class UStaticMeshComponent;
}

namespace TowerDefense {

    class UHealthComponent;
    class UProductionComponent;
    class UTDBuildingComponent;

    
    UCLASS()
        class ATDBase : public Engine::AActor {
        GENERATED_BODY()

        public:
            ATDBase();
            ~ATDBase() override;

            bool InitializeDefaultComponents() override;
            void BeginPlay() override;
            void Tick(float DeltaTime) override;

            TowerDefense::ETeam GetBaseTeam() const;

            Engine::UStaticMeshComponent* GetMeshComponent() const;
            TowerDefense::UHealthComponent* GetHealthComponent() const;
            TowerDefense::UProductionComponent* GetProductionComponent() const;
            TowerDefense::UTDBuildingComponent* GetBuildingComponent() const;

        private:
            //이 본진의 진영입니다. BeginPlay에서 Health의 Team을 이 값으로 덮어씁니다.
             
            UPROPERTY(Edit, Serialize, Category = "Base")
            TowerDefense::ETeam mBaseTeam{ TowerDefense::ETeam::Ally };

            bool TryProduceInfantry(Core::FString& Reason);

            /**
             * @brief 진영에 맞는 성 메시(아군 파랑, 적 빨강)로 조각을 바꿉니다.
             */
            void ApplyTeamVisual();
    };

}