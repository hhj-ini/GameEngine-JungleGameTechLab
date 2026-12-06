/**
 * @file ATDTower.h
 * @brief 설치형 타워 액터입니다. 메시 + 전투 대상(Health) + 공격(Attack)으로 이루어집니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "Core/Math/FBox.h"
#include "Core/Math/FQuat.h"
#include "Engine/AActor.h"
#include <array>
#include <cstddef>
#include "ATDTower.generated.h"


namespace Engine {
    class UStaticMeshComponent;
}

namespace TowerDefense::Balance {
    struct FTowerLevelStats;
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

            static constexpr std::size_t PieceCount{ 4 };
            // 단계별로 아래 칸부터 쌓을 메시 경로입니다. nullptr 칸은 숨깁니다.
            using FTowerPieces = std::array<const char*, PieceCount>;

            /** @brief 조각 한 칸의 모양입니다. MeshPath가 nullptr이면 안 쓰는 칸입니다. Height는 발밑에서 잰 높이(m)입니다. Yaw는 액터 기준으로 조각을 Z축으로 돌리는 각도(도)입니다. */
            struct FPieceLayout {
                const char* MeshPath{};
                float Height{};
                float Scale{};
                float Yaw{};
            };
            using FLevelLayout = std::array<FPieceLayout, PieceCount>;

            /** @brief Level 단계의 겉모습(칸마다 메시·높이·크기)입니다. 타워 자신과 설치 미리보기가 같은 값을 씁니다. */
            virtual bool GetLevelLayout(Int32 Level, FLevelLayout& Out) const;

            /**
             * @brief 맵에 없는 TowerClass의 Level 단계 겉모습을 구합니다. 설치 미리보기용입니다.
             * @details 월드에 넣지 않은 임시 인스턴스로 종류별 조각표를 읽고 바로 버립니다. 타워 클래스가 아니면 false입니다.
             */
            static bool FindClassLayout(const CoreUObject::UClass* TowerClass, Int32 Level, FLevelLayout& Out);

        protected:
            // 타워 종류마다 바꾸는 부분입니다. 기본은 적을 쏘는 경비탑입니다.
            virtual const TowerDefense::Balance::FTowerLevelStats* FindLevelStats(Int32 Level) const;
            virtual const FTowerPieces* FindLevelPieces(Int32 Level) const;
            /** @brief 단계별 조각 크기 배율입니다. 조각 높이 간격도 이 배율을 따릅니다. 기본은 옛 키트 1m 조각을 1.6배로 키웁니다. */
            virtual float GetPieceScale(Int32 Level) const;
            /**
             * @brief 적 팀 타워가 조각표 대신 쓰는 SF 메시 한 덩어리입니다. nullptr이면 아군과 같은 조각표를 씁니다.
             * @details 메시는 아군 메시와 같은 크기로 만들었으므로 크기는 GetEnemyPieceScale을 따릅니다.
             */
            virtual const char* GetEnemyMeshPath() const;
            /** @brief 적 팀 SF 메시의 단계별 크기 배율입니다. 기본은 GetPieceScale과 같습니다. */
            virtual float GetEnemyPieceScale(Int32 Level) const;
            /** @brief Health 컴포넌트의 팀이 적이면 true입니다. 컴포넌트가 없는 임시 인스턴스(설치 미리보기)는 false입니다. */
            bool IsEnemyTower() const;
            /** @brief HUD 강화 비교에서 Damage 값을 부를 이름입니다. */
            virtual const char* GetPowerLabel() const;
            /** @brief 살아 있고 게임이 끝나지 않았을 때 매 Tick 부릅니다. 기본은 가장 가까운 적을 공격합니다. */
            virtual void TickTower(float DeltaTime);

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
