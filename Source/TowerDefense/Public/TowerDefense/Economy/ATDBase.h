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
            Int32 GetUnitIndex() const { return mUnitIndex; }
            void SelectUnit(Int32 Index);

        private:
            //이 본진의 진영입니다. BeginPlay에서 Health의 Team을 이 값으로 덮어씁니다.
             
            UPROPERTY(Edit, Serialize, Category = "Base")
            TowerDefense::ETeam mBaseTeam{ TowerDefense::ETeam::Ally };

            /**
             * @brief 지금 고른 병종을 골드를 내고 대기열에 넣습니다.
             */
            bool TryProduceUnit(Core::FString& Reason);

            /**
             * @brief 다음 병종으로 넘기고 생산 버튼 표시를 바꿉니다. 끝이면 처음으로 돌아갑니다.
             */
            void SelectNextUnit();

            /**
             * @brief 고른 병종의 이름·비용·생산 시간을 생산 버튼에 반영합니다.
             */
            void ApplyProductionOption();

            // Balance::ProducibleUnits에서 지금 고른 병종 번호입니다.
            Int32 mUnitIndex{};
            Int32 mLastAppliedWave{-1};

            /**
             * @brief 진영에 맞는 성 메시(아군 파랑, 적 빨강)로 조각을 바꿉니다.
             */
            void ApplyTeamVisual();
    };

}
