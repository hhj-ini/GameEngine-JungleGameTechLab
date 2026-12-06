/**
 * @file AWaveRunner.h
 * @brief 웨이브 계획(언제, 몇 마리, 어느 스포너)을 시간에 맞춰 실행합니다. 지금은 C++에 적은 웨이브 1개(M4)입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "CoreUObject/TObjectRef.h"
#include "Core/Math/FVector.h"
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
        /**
         * @brief 곧 출발할 웨이브 번호입니다. 출발 대기 중이 아니면 0입니다.
         * @details 강화 모드(mEscalatingWaves)에서는 다음 웨이브까지 카운트다운이 늘 돌므로 끝나기 전까지 항상 다음 웨이브 번호입니다.
         */
        Int32 GetPendingWave() const {
            if (mEscalatingWaves) {
                return mFinished || mLaunchedLast ? 0 : mWaveIndex;
            }
            return mStarted || mFinished ? 0 : mWaveIndex;
        }
        float GetDelayRemaining() const {
            if (mEscalatingWaves) {
                return mCountdownTarget - mElapsed;
            }
            return (mWaveIndex == 1 ? mStartDelay : mWaveBreak) - mElapsed;
        }
        Core::TArray<Core::FString> GetPendingTemplates() const;
        Int32 GetRemainingEnemies() const;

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

        /** @brief 지금 웨이브에 나올 적 수입니다. 예: 3웨이브 = 5 + 2 × 2 = 9마리. */
        Int32 GetWaveCount() const;
        Int32 GetWaveEnemyCap(Int32 Wave) const;

        /**
         * @brief 웨이브 시작 때 흐름장(1~3단계)과 흐름장 이동 방식을 한 번 만듭니다. 실패하면 둘 다 비워 두고, 적은 NavMesh로 걷습니다.
         */
        void BuildFlowField();

        /**
         * @brief 강화 모드의 한 프레임입니다. 카운트다운이 끝나면 다음 웨이브를 한꺼번에 내보냅니다. 이전 웨이브가 남아 있어도 시간이 되면 옵니다.
         */
        void TickEscalating(float DeltaTime);

        /**
         * @brief 강화 모드에서 mWaveIndex번 웨이브를 한 번에 모두 내보내고, 다음 웨이브의 마릿수와 카운트다운을 정합니다.
         */
        void LaunchWave();

        /**
         * @brief 스폰 지점을 정합니다. 0번은 스포너 자리이고, 나머지는 흐름장에서 본진과 먼 트인 칸을 서로 최대한 멀리 떨어지게 고릅니다.
         */
        void BuildGates();

        /**
         * @brief 웨이브 번호의 스폰 방식입니다. 어느 스폰 지점을 쓰는지 돌려줍니다.
         * @details 6웨이브가 한 바퀴입니다: 한 곳에 몰아서(주 입구) → 두 곳으로 나눠서 → 한 곳에 몰아서(측면) → 세 곳으로 흩어서 →
         *          한 곳에 몰아서(반대편) → 모든 곳에서 동시에. 바퀴가 돌 때마다 쓰는 지점 번호가 한 칸씩 돌아 같은 웨이브가 같은 길로 오지 않습니다.
         * @param[in] Wave 웨이브 번호(1부터)입니다.
         * @return 쓸 스폰 지점 번호 목록입니다. 마릿수는 이 지점들에 나눠 넣습니다.
         */
        Core::TArray<Int32> PickWaveGates(Int32 Wave) const;

        /**
         * @brief 이번 웨이브가 지나가는 동안 새로 늘어날 적 수를 정합니다.
         * @details 이 웨이브를 다 잡았을 때 플레이어가 받는 골드(처치 보상 총합)로 살 수 있는 유닛 수 × mBountyPressure만큼 다음 웨이브가 늘어납니다.
         *          예: 보상 총합 105골드, 유닛 한 기 가격 80 → 1.3기 → 올림해서 2마리 늘어납니다.
         * @param[in] PotentialBounty 이 웨이브 적의 처치 보상 총합입니다.
         */
        Int32 GetNextWaveGrowth(Int32 PotentialBounty) const;

        /**
         * @brief 한 웨이브의 병종 구성입니다.
         */
        struct FWaveComposition {
            /** @brief 나올 순서대로의 템플릿 이름입니다. 비어 있으면 스포너의 순환 목록을 씁니다. */
            Core::TArray<Core::FString> mNames{};
            /** @brief 맨 앞 몇 마리가 삼대장인지입니다. 삼대장은 체력 배율을 받지 않습니다. */
            Int32 mBosses{};
            /** @brief 이 웨이브가 쓴 약한 적·중급 적 마릿수입니다. 나온 뒤 순환 번호에 더합니다. */
            Int32 mWeakUsed{};
            Int32 mMediumUsed{};
        };

        /**
         * @brief Wave번 웨이브 Count마리의 병종을 정합니다.
         * @details 삼대장은 마지막 3웨이브에 한 마리씩만 나옵니다: 마지막−2웨이브는 첫째, 마지막−1은 첫째·둘째, 마지막은 셋 모두입니다(mBossTemplateNames 순서).
         *          나머지 자리는 mMediumStartWave부터 중급이 섞이고, 중급 비율은 웨이브마다 늘어 상한까지 갑니다. 중급은 약한 적 사이에 고르게 끼웁니다.
         *          mMaxWaves가 0이면(끝없는 모드) 삼대장은 나오지 않습니다.
         */
        FWaveComposition BuildComposition(Int32 Wave, Int32 Count) const;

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
         * @brief 켜면 강화 웨이브를 씁니다. 적을 한 번에 모두 내보내고, 마릿수가 처치 보상에 맞춰 늘고, 이전 웨이브를 못 잡아도 시간이 되면 다음 웨이브가 오고,
         *        웨이브마다 여러 입구로 나뉘어 옵니다. 끄면 예전처럼 Interval 간격으로 한 마리씩 한 입구에서 내보냅니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Escalation")
        bool mEscalatingWaves{false};

        /**
         * @brief 한 웨이브가 나온 뒤 다음 웨이브가 반드시 오기까지의 시간(초)입니다. 적이 남아 있어도 이 시간이 되면 다음 웨이브가 겹쳐 옵니다.
         * @details 적을 다 잡으면 이보다 일찍 WaveBreak초 뒤에 옵니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Escalation")
        float mForcedWaveInterval{45.0f};

        /**
         * @brief 플레이어가 처치 보상으로 사는 유닛 한 기의 평균 가격(골드)으로 가정합니다. 초급 50, 중급 120, 상급 150~250의 사이값입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Escalation")
        float mAssumedUnitPrice{80.0f};

        /**
         * @brief 보상으로 살 수 있는 유닛 한 기당 다음 웨이브에 더하는 적 수입니다. 클수록 가혹합니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Escalation")
        float mBountyPressure{1.0f};

        /**
         * @brief 한 웨이브에 나오는 적 수의 상한입니다. 넘으면 체력 배율로만 강해집니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Escalation")
        Int32 mMaxEnemiesPerWave{70};

        /**
         * @brief 웨이브가 넘어갈 때마다 적 최대 체력에 더하는 비율입니다. 0.05면 2웨이브 105%, 3웨이브 110%.
         */
        UPROPERTY(Edit, Serialize, Category = "Escalation")
        float mHealthGrowthPerWave{0.05f};

        /**
         * @brief 적 체력 배율의 상한입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Escalation")
        float mMaxHealthScale{2.5f};

        /**
         * @brief 스폰 지점 수입니다. 0번은 스포너 자리이고, 나머지는 흐름장으로 맵에서 골라 줍니다. 1이면 한 곳만 씁니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Escalation")
        Int32 mGateCount{4};

        /**
         * @brief 한 입구에서 한꺼번에 나오는 적을 벌려 세우는 간격(m)입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Escalation")
        float mSpawnSpacing{1.2f};

        /**
         * @brief 약한 적 템플릿 이름들입니다. 모든 웨이브에서 차례로 돌아가며 나옵니다. 비어 있으면 병종 구성을 쓰지 않고 스포너의 목록을 따릅니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Composition")
        Core::TArray<Core::FString> mWeakTemplateNames{};

        /**
         * @brief 중급 적 템플릿 이름들입니다. mMediumStartWave부터 약한 적 사이에 섞여 차례로 돌아가며 나옵니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Composition")
        Core::TArray<Core::FString> mMediumTemplateNames{};

        /**
         * @brief 삼대장 템플릿 이름들입니다. 등장 순서대로 적습니다. 예: 네온, 오퍼스, 아스트라 → 마지막−2웨이브 네온, 마지막−1 네온·오퍼스, 마지막 셋 모두.
         */
        UPROPERTY(Edit, Serialize, Category = "Composition")
        Core::TArray<Core::FString> mBossTemplateNames{};

        /**
         * @brief 중급 적이 섞이기 시작하는 웨이브입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Composition")
        Int32 mMediumStartWave{3};

        /**
         * @brief 중급이 처음 섞이는 웨이브에서 삼대장을 뺀 적 중 중급 비율입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Composition")
        float mMediumShareStart{0.15f};

        /**
         * @brief 웨이브가 넘어갈 때마다 늘어나는 중급 비율입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Composition")
        float mMediumShareGrowth{0.07f};

        /**
         * @brief 중급 비율의 상한입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Composition")
        float mMediumShareMax{0.5f};

        /** @brief 지금까지 나온 약한 적·중급 적 수입니다. 템플릿 목록을 이어서 돌리는 데 씁니다. */
        Int32 mWeakCursor{};
        Int32 mMediumCursor{};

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
         * @brief 강화 모드에서 이미 나온 웨이브 하나입니다. 웨이브가 겹쳐 올 수 있어서 웨이브마다 적을 따로 들고 있습니다.
         */
        struct FActiveWave {
            Int32 mIndex{};
            Core::TArray<CoreUObject::TObjectRef<TowerDefense::ATDUnit>> mUnits{};
        };

        /** @brief 강화 모드에서 아직 다 잡히지 않은 웨이브들입니다. */
        Core::TArray<FActiveWave> mActiveWaves{};

        /** @brief 강화 모드에서 대기 중인 웨이브(mWaveIndex)의 마릿수입니다. 0이면 아직 정하지 않았습니다. */
        Int32 mPlannedCount{};

        /** @brief 강화 모드에서 mElapsed가 이 값에 닿으면 다음 웨이브가 나옵니다. */
        float mCountdownTarget{};

        /** @brief 이번 웨이브를 다 잡아서 카운트다운을 이미 줄였는지입니다. */
        bool mCountdownShortened{};

        /** @brief 강화 모드에서 마지막 웨이브(mMaxWaves)까지 다 내보냈는지입니다. */
        bool mLaunchedLast{};

        /** @brief 스폰 지점의 바닥 위치입니다. 0번은 스포너 자리, 나머지는 BuildGates가 고른 칸입니다. */
        Core::TArray<FVector> mGates{};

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
