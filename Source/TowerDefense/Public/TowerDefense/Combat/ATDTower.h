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

            /**
             * @brief 설치 직후 Seconds초 동안 건설을 진행합니다. 0 이하이면 바로 완성합니다.
             * @details 건설 중에는 공격·강화하지 않지만 실제 전투 대상이라 맞고 부서질 수 있습니다.
             *          체력은 최대치의 일부에서 시작해 진행도만큼 차오릅니다. 겉모습은 반투명 윤곽 위로 아래부터 실제 메시가 드러납니다.
             */
            void BeginConstruction(float Seconds);
            bool IsUnderConstruction() const;
            /** @brief 0~1 건설 진행도입니다. 건설하지 않는(맵에 놓인) 타워는 1입니다. */
            float GetConstructionProgress() const;
            /** @brief 이 종류의 기본 건설 시간(초)입니다. */
            virtual float GetConstructionSeconds() const;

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

            /**
             * @brief 땅에서 차지하는 정사각형 한 변(m)입니다. 최고 단계 외형이 이 안에 들어오게 정합니다.
             * @details 설치할 때 이 칸끼리 겹치지 않게 검사합니다. 기본은 건설 한 칸(2m)입니다.
             */
            virtual float GetFootprintSize() const;

            /** @brief 맵에 없는 TowerClass의 GetFootprintSize입니다. 종류마다 한 번만 재고 기억합니다. 타워 클래스가 아니면 0입니다. */
            static float FindClassFootprintSize(const CoreUObject::UClass* TowerClass);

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

            void TickConstruction(float DeltaTime);
            void FinishConstruction();
            /** @brief 진행도에 맞춰 실제 조각은 기준선 아래만, 반투명 윤곽은 위만 그립니다. Force면 값이 거의 같아도 다시 씁니다. */
            void ApplyConstructionVisual(bool Force);
            /** @brief 반투명 윤곽 칸을 실제 조각과 같은 메시·위치로 맞춥니다. 없으면 만듭니다. */
            void SyncConstructionGhosts();
            void SetConstructionGhostsVisible(bool Visible);

            // 죽으면 켜고, 다음 Tick에 제거합니다.
            bool mPendingRemoval{};

            bool mUnderConstruction{};
            float mConstructionSeconds{};
            float mConstructionElapsed{};
            // 건설 시작 때 잰 외형의 바닥·꼭대기 높이(월드 Z)입니다. 기준선은 이 사이를 진행도만큼 올라갑니다.
            float mConstructionBottom{};
            float mConstructionTop{};
            // 마지막으로 렌더러에 보낸 기준선입니다. 조금씩만 움직일 때 매 프레임 렌더 상태를 다시 만들지 않게 합니다.
            float mAppliedCutHeight{};
            // 건설 중에는 아직 안 드러난 부분이 그림자를 드리우지 않게 끄고, 끝나면 원래 값으로 돌립니다.
            std::array<bool, PieceCount> mPieceCastShadow{};
            std::array<bool, PieceCount> mPieceCastFarShadow{};

            // 맵에 정한 1단계 최대 체력입니다. 단계 배율은 이 값에 곱합니다. 0이면 아직 읽지 않았습니다.
            float mBaseMaxHP{};

            /**
             * @brief 현재 단계입니다. 맵에 2·3단계 타워를 바로 놓을 수 있게 저장합니다.
             */
            UPROPERTY(Edit, Serialize, Category = "Tower")
            Int32 mLevel{ 1 };
    };

}
