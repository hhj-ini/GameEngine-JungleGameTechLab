/**
 * @file AWaveRunner.h
 * @brief 웨이브 계획(언제, 몇 마리, 어느 스포너)을 시간에 맞춰 실행합니다. 지금은 C++에 적은 웨이브 1개(M4)입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "CoreUObject/TObjectRef.h"
#include "Engine/AActor.h"

#include <memory>

#include "AWaveRunner.generated.h"

namespace TowerDefense {

    class ATDUnit;
    class AWaveSpawner;
    class FFlowField;
    class FFlowFieldMovementProvider;
    class UFlowFieldDebugComponent;

    /**
     * @brief 웨이브 하나를 돌리는 러너입니다. (소유: B)
     * @details 흐름: StartDelay초 대기 → 웨이브 시작 알림 → Interval초마다 스포너에 1마리씩 Count마리 → 모두 죽으면 웨이브 종료 알림.
     *          웨이브가 끝나도 승리는 아닙니다. 승리는 적 본진 파괴입니다(ATDGameMode).
     *          M9에서 이 값들을 Lua 웨이브 파일에서 읽도록 바꿉니다.
     */
    UCLASS()
    class AWaveRunner : public Engine::AActor {
        GENERATED_BODY()

    public:
        AWaveRunner();
        ~AWaveRunner() override;

        void Tick(float DeltaTime) override;
        Int32 GetPendingWave() const { return mStarted || mFinished ? 0 : mWaveIndex; }
        float GetDelayRemaining() const { return (mWaveIndex == 1 ? mStartDelay : mWaveBreak) - mElapsed; }
        Core::TArray<Core::FString> GetPendingTemplates() const;

        /**
         * @brief 러너가 사라지면 흐름장도 사라지므로, 아직 살아 있는 적을 NavMesh 이동으로 돌려 둡니다.
         */
        void EndPlay() override;

        /**
         * @brief 타워가 서거나 부서져 NavMesh 타일을 다시 구운 뒤 부릅니다. 흐름장에서도 그 상자 안 칸만 다시 보고 거리·방향을 새로 냅니다.
         * @details 흐름장이 아직 없으면(첫 웨이브 전) 할 일이 없습니다. 첫 웨이브 때 지금 NavMesh로 전체를 만듭니다.
         */
        void RefreshFlowField(const FBox& Area);

    private:
        /**
         * @brief 이름이 SpawnerName인 스포너를 찾습니다.
         */
        TowerDefense::AWaveSpawner* FindSpawner() const;

        /**
         * @brief 이번 웨이브로 나온 적이 모두 죽거나 사라졌는지 확인합니다.
         */
        bool AreAllSpawnedDead() const;

        /** @brief 지금 웨이브에 나올 적 수입니다. 예: 3웨이브 = 5 + 2 × 2 = 9마리. */
        Int32 GetWaveCount() const;

        /**
         * @brief 웨이브 시작 때 흐름장(1~3단계)과 흐름장 이동 방식을 한 번 만듭니다. 실패하면 둘 다 비워 두고, 적은 NavMesh로 걷습니다.
         */
        void BuildFlowField();

        /**
         * @brief 게임 시작 후 첫 적이 나오기까지 기다리는 시간(초)입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Wave")
        float mStartDelay{3.0f};

        /**
         * @brief 1웨이브에 나올 적 수입니다. 다음 웨이브부터는 mCountIncrease씩 늘어납니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Wave")
        Int32 mCount{5};

        /**
         * @brief 웨이브마다 늘어나는 적 수입니다. 예: Count 5, 증가 2 → 5, 7, 9마리.
         */
        UPROPERTY(Edit, Serialize, Category = "Wave")
        Int32 mCountIncrease{2};

        /**
         * @brief 웨이브가 끝나고 다음 웨이브가 시작되기까지 쉬는 시간(초)입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Wave")
        float mWaveBreak{10.0f};

        /**
         * @brief 마지막 웨이브 번호입니다. 0이면 적 본진이 무너질 때까지 끝없이 이어집니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Wave")
        Int32 mMaxWaves{0};

        /**
         * @brief 적 사이 간격(초)입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Wave")
        float mInterval{1.0f};

        /**
         * @brief 적을 내보낼 스포너의 액터 이름입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Wave")
        Core::FString mSpawnerName{"Gate1"};

        /**
         * @brief 웨이브 시작 때 흐름장 화살표를 바로 보일지 정합니다(M7 5단계 확인·발표용). 게임 중에는 V 키로 켜고 끕니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Wave")
        bool mShowFlowField{false}; // 기본 꺼짐: V 키로 켭니다.

        /**
         * @brief 웨이브 번호입니다. UI(A)가 "Wave 1"처럼 표시합니다.
         */
        Int32 mWaveIndex{1};

        float mElapsed{};
        float mNextSpawnTime{};
        Int32 mSpawned{};
        bool mStarted{};
        bool mFinished{};
        Core::TArray<CoreUObject::TObjectRef<TowerDefense::ATDUnit>> mUnits{};

        /**
         * @brief 이번 웨이브 적이 같이 쓰는 흐름장과 이동 방식입니다. 이동 방식이 흐름장을 참조하므로 흐름장을 먼저 선언합니다(나중에 사라짐).
         */
        std::unique_ptr<TowerDefense::FFlowField> mFlowField{};
        std::unique_ptr<TowerDefense::FFlowFieldMovementProvider> mFlowProvider{};

        /**
         * @brief 화살표 그리기 컴포넌트입니다. 흐름장을 빌려 그리므로 흐름장보다 먼저 끊어 줍니다(EndPlay).
         */
        CoreUObject::TObjectRef<TowerDefense::UFlowFieldDebugComponent> mFlowDebug{};
    };

}
