/**
 * @file ATDTower.h
 * @brief 설치형 타워 액터입니다. 메시 + 전투 대상(Health) + 공격(Attack)으로 이루어집니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "Core/Math/FBox.h"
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

            /**
             * @brief 타워 조각 메시들을 모두 감싸는 월드 박스입니다. NavMesh에서 "여기가 바뀌었다"고 알릴 범위로 씁니다.
             */
            FBox GetObstacleBounds() const;

            /**
             * @brief Area 근처 NavMesh 타일만 다시 굽습니다. 설치 직후(게임 모드)와 제거 직후(Tick)에 부릅니다.
             * @details 언리얼은 충돌 컴포넌트가 등록·해제될 때 엔진이 알아서 AddDirtyArea를 부르지만, 우리 엔진에는 그 자동 연결이 없어 직접 부릅니다.
             */
            void RebuildNavigationAround(const FBox& Area) const;


        private:
            void ApplyLevelStats();
            void ApplyLevelVisual();
            void RefreshUpgradeState();
            void HandleDeath(Engine::AActor* Killer);

            // 죽으면 켜고, 다음 Tick에 제거합니다.
            bool mPendingRemoval{};

            /**
             * @brief 현재 단계입니다. 맵에 2·3단계 타워를 바로 놓을 수 있게 저장합니다.
             */
            UPROPERTY(Edit, Serialize, Category = "Tower")
            Int32 mLevel{ 1 };
    };

}