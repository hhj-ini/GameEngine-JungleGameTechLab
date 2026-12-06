/**
 * @file ATDGameMode.h
 * @brief 골드, 웨이브·승패 이벤트, 전투 대상 목록을 가진 TowerDefense 게임 모드입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "Core/Types.h"
#include "CoreUObject/TDelegate.h"
#include "Engine/AGameMode.h"
#include "TowerDefense/Core/TowerDefenseTypes.h"
#include "ATDGameMode.generated.h"

namespace CoreUObject {
    class UClass;
}

namespace TowerDefense {

    class UHealthComponent;
    class AFogOfWar;

    /**
     * @brief 한 판의 규칙을 가진 게임 모드입니다. (소유: C)
     * @details 월드에서 UWorld::GetAuthGameMode()로 얻어 Cast해서 씁니다.
     *          승패: 적 본진이 죽으면 승리, 아군 본진이 죽으면 패배입니다. 웨이브 종료는 승패와 무관합니다.
     */
    UCLASS()
    class ATDGameMode : public Engine::AGameMode {
        GENERATED_BODY()

    public:
        using FGoldChangedDelegate = CoreUObject::TDelegate<Int32>; ///< 바뀐 뒤 골드. A: UI
        using FWaveDelegate = CoreUObject::TDelegate<Int32>;        ///< 웨이브 번호. A: UI, B: 다음 웨이브
        using FGameOverDelegate = CoreUObject::TDelegate<bool>;     ///< true = 승리

        ATDGameMode();
        ~ATDGameMode() override;

        void BeginPlay() override;
        void Tick(float DeltaTime) override;

        /**
         * @brief 월드의 게임 모드가 ATDGameMode면 돌려줍니다. 아니면 nullptr입니다.
         */
        static TowerDefense::ATDGameMode* Get(const Engine::AActor* WorldContext);

        Int32 GetGold() const;
        struct FCombatRecord {
            Core::FString Name, Portrait;
            float Damage{};
            Int32 Kills{};
            bool Tower{};
        };
        void RecordDamage(const UHealthComponent& Target, const Engine::AActor* Source, float Damage);
        const Core::TArray<FCombatRecord>& GetCombatRecords() const { return mCombatRecords; }
        float GetLastBaseHitTime() const { return mLastBaseHitTime; }
        Int32 GetRecentBounty() const;

        Int32 GetKills() const { return mKills; }
        Int32 GetCurrentWave() const { return mCurrentWave; }
        Int32 GetCompletedWaves() const { return mCompletedWaves; }
        float GetScaledUnitBuildTime(float BaseBuildTime) const;
        bool IsVictory() const { return mVictory; }
        bool IsGameOver() const { return mGameOver; }

        /** @brief 미리보기와 설치 직전에 같은 위치의 설치 조건을 조회합니다. */
        virtual bool CanPlaceTower(const CoreUObject::UClass* TowerClass, Int32 Cost, const FVector& Location, Core::FString& Reason) const;

        /**
         * @brief 골드가 Cost 이상이면 차감하고 true를 돌려줍니다.
         */
        bool TrySpendGold(Int32 Cost);
        void AddGold(Int32 Amount);

        /** @brief 개발자 모드가 켜져 있고 게임이 끝나지 않았으면 골드를 더합니다. Lua의 DevGoldRequest로 호출됩니다. */
        bool AddDevGold(float Amount);

        /** @brief 개발자 모드를 켜거나 끕니다. Lua의 DevMode로 호출됩니다. */
        bool SetDevMode(bool Enabled);
        bool IsDevMode() const { return mDevMode; }
        /** @brief 이번 판에 개발자 모드를 한 번이라도 켰는지입니다. 켰던 판은 리더보드에 남기지 않습니다. */
        bool WasDevModeUsed() const { return mDevModeUsed; }

        /** @brief 개발자 모드에서 월드 진행 배속을 바꿉니다. 개발자 모드가 꺼져 있으면 1배속만 허용합니다. */
        bool SetDevSpeed(float Speed);

        /** @brief 개발자 모드에서 승리(true)·패배(false) 컷신으로 바로 넘어갑니다. 판 결과와 상관없이 컷신만 확인할 때 씁니다. */
        bool DevPlayEndingCinematic(bool Victory);

        /** @brief 전장의 안개를 켜거나 끕니다. Lua의 FogOfWarEnabled로 호출됩니다. */
        bool SetFogOfWarEnabled(bool Enabled);
        bool IsFogOfWarEnabled() const { return mFogOfWarEnabled; }

        void NotifyCombatantDied(const TowerDefense::UHealthComponent* Dead);

        /**
         * @brief 한 변 FootprintSize(m) 바닥을 차지하는 타워를 Location에 놓을 수 있는지 봅니다.
         * @details 살아 있는 다른 타워의 바닥(ATDTower::GetFootprintSize)과 겹치거나, 중심이 mTowerSpacing보다 가까우면 false입니다.
         */
        bool CanPlaceTowerAt(const FVector& Location, float FootprintSize) const;

        /**
         * @brief Team이 지금 갖고 있는(살아 있는) TowerClass 타워 수입니다. 파생 클래스는 세지 않습니다.
         * @details 테크 트리(TowerDefenseTech.h)의 선행 건물 조건에 씁니다. 부서지면 바로 빠집니다.
         */
        Int32 CountTowers(const CoreUObject::UClass* TowerClass, TowerDefense::ETeam Team) const;

        /** @brief 이번 판에 TryPlaceTower로 지은 타워 수입니다. 부서져도 줄지 않습니다. */
        Int32 GetTowersBuilt() const { return mTowersBuilt; }

        /**
         * @brief 비용을 확인하고 타워를 Location에 스폰합니다. 골드가 모자라면 nullptr입니다.
         */
        virtual Engine::AActor* TryPlaceTower(const CoreUObject::UClass* TowerClass, Int32 Cost, const FVector& Location);

        /** @brief 웨이브 시작·종료를 알립니다. 웨이브 러너(B)가 호출합니다. 승패와는 무관합니다. */
        void NotifyWaveStarted(Int32 WaveIndex);
        void NotifyWaveEnded(Int32 WaveIndex);

        /** @brief 승패를 확정합니다. 등록된 본진의 OnDeath에서 자동으로 호출됩니다. 두 번째 호출부터는 무시합니다. */
        void EndGame(bool Victory);
        bool HasEndingCinematic() const;
        bool PlayEndingCinematic();

        /**
         * @brief 본진을 등록합니다. 본진 액터가 BeginPlay에서 자기 UHealthComponent를 넘깁니다.
         * @details Team이 Ally면 아군 본진(사망 시 패배), Enemy면 적 본진(사망 시 승리)입니다.
         */
        void RegisterBase(TowerDefense::UHealthComponent* Base);

        /**
         * @brief 진영의 본진을 돌려줍니다. 없으면 nullptr입니다. B: 적 유닛의 진격 목표로 씁니다.
         */
        TowerDefense::UHealthComponent* GetBase(TowerDefense::ETeam Team) const;

        bool HasCoachAuraAt(const FVector& Position, const TowerDefense::UHealthComponent* Recipient) const;

        /**
         * @brief 이 판의 전장의 안개를 등록합니다. AFogOfWar가 BeginPlay/EndPlay에서 스스로 부릅니다.
         * @param[in] Fog 등록할 안개이며 nullptr이면 해제합니다. 소유권은 이전하지 않습니다.
         */
        void SetFogOfWar(TowerDefense::AFogOfWar* Fog);

        /** @brief 등록된 전장의 안개이며 없으면 nullptr입니다. 미니맵이 시야를 그릴 때 씁니다. */
        TowerDefense::AFogOfWar* GetFogOfWar() const { return mFogOfWar; }

        /** @brief 전투 대상 목록입니다. UHealthComponent가 BeginPlay/EndPlay에서 스스로 등록·해제합니다. */
        void RegisterCombatant(TowerDefense::UHealthComponent* Health);
        void UnregisterCombatant(TowerDefense::UHealthComponent* Health);
        const Core::TArray<TowerDefense::UHealthComponent*>& GetCombatants() const;

        FGoldChangedDelegate& GetOnGoldChanged();
        using FEnemySummonDelegate = CoreUObject::TDelegate<const Core::FString&, const Core::FString&>;
        FEnemySummonDelegate& GetOnEnemySummoned() { return mOnEnemySummoned; }
        FWaveDelegate& GetOnWaveStarted();
        FWaveDelegate& GetOnWaveEnded();
        FGameOverDelegate& GetOnGameOver();

    private:
        /** @brief 부대 선택을 유지한 채 생산 요청을 보낼 본진입니다. */
        CoreUObject::TObjectRef<Engine::AActor> GetProductionBase() const;
        UPROPERTY(Transient, ReadOnly, Getter = GetProductionBase, Meta = (LuaReadable = "true"))
        CoreUObject::TObjectRef<Engine::AActor> mProductionBase{};

        /**
         * @brief 시작 골드입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Economy", Meta = (LuaReadable = "true"))
        Int32 mGold{200};

        /**
         * @brief 이겼을 때 내는 효과음(Content 기준 wav)입니다. 비어 있으면 소리를 내지 않습니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Sound")
        Core::FString mVictorySound{"Audio/Win.wav"};

        /**
         * @brief 아군 본진이 맞을 때 내는 알림 소리(Alert 종류)입니다. 비어 있으면 내지 않습니다.
         * @details 계속 맞아도 mBaseAlertCooldown초에 한 번만 냅니다. 예: 0초 첫 피격 → 울림, 5초 → 조용, 20초 → 다시 울림.
         */
        UPROPERTY(Edit, Serialize, Category = "Sound")
        Core::FString mBaseAlertSound{"Audio/BaseAlert.wav"};

        UPROPERTY(Edit, Serialize, Category = "Sound")
        float mBaseAlertCooldown{20.0f};

        /**
         * @brief 승패가 나면 엔딩 컷신 맵으로 넘어갈지 정합니다. 끄면 지금처럼 결과 화면만 뜹니다.
         * @details 결과 화면에서 제목으로 돌아갈 때 재생합니다. 결과 화면이 없는 맵은 바로 재생합니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Cinematic")
        bool mPlayEndingCinematic{true};

        UPROPERTY(Edit, Serialize, Category = "Cinematic")
        Core::FString mVictoryCinematic{"Maps/Cine_Victory.masset"};

        UPROPERTY(Edit, Serialize, Category = "Cinematic")
        Core::FString mDefeatCinematic{"Maps/Cine_Defeat.masset"};

        /** @brief 마지막으로 본진 알림을 낸 월드 시간(초)입니다. 처음에는 바로 울리도록 아주 옛날로 둡니다. */
        float mLastBaseAlertTime{-1000.0f};

        // 타워끼리 떨어져야 하는 최소 거리
        UPROPERTY(Edit, Serialize, Category = "Economy")
        float mTowerSpacing{ 1.0f };    

        void HandleAllyBaseDeath(Engine::AActor* Killer);
        void HandleAllyBaseDamaged(const TowerDefense::FDamageInfo& Info);
        void HandleEnemyBaseDeath(Engine::AActor* Killer);

        // 전투 대상 배열
        Core::TArray<TowerDefense::UHealthComponent*> mCombatants{};
        Core::TArray<TowerDefense::UHealthComponent*> mCoaches{};

        TowerDefense::AFogOfWar* mFogOfWar{};

        TowerDefense::UHealthComponent* mAllyBase{};
        TowerDefense::UHealthComponent* mEnemyBase{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Int32 mCurrentWave{-1};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        bool mWaveActive{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        bool mGameOver{};
        Core::TArray<FCombatRecord> mCombatRecords{};
        float mLastBaseHitTime{-1000.f};
        Int32 mRecentBounty{};
        float mBountyUntil{};
        Int32 mKills{}, mCompletedWaves{};
        Core::TArray<Int32> mCompletedWaveIndices{};

        // 테크 트리의 건설 단계 조건(MinTowersBuilt)에 씁니다.
        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Int32 mTowersBuilt{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        bool mVictory{};
        FGoldChangedDelegate mOnGoldChanged{};
        FEnemySummonDelegate mOnEnemySummoned{};
        FWaveDelegate mOnWaveStarted{};
        FWaveDelegate mOnWaveEnded{};
        FGameOverDelegate mOnGameOver{};

        UPROPERTY(Edit, Serialize, Category = "Debug")
        bool mLogTargetQueryStats{ true };

        /** @brief 개발자 모드입니다. 게임 중 Ctrl+Shift+D로 켜고 끄며, 켜져 있으면 Ctrl+G로 골드를 1000씩 추가합니다. */
        UPROPERTY(Transient, Setter = SetDevMode, Meta = (LuaReadable = "true", LuaWritable = "true"))
        bool mDevMode{};
        bool mDevModeUsed{};

        /**
         * @brief 전장의 안개를 켜 둘지 정합니다. 개발자 모드에서 Ctrl+N으로 켜고 끕니다. 맵에 AFogOfWar가 없으면 값만 기억합니다.
         */
        UPROPERTY(Transient, Setter = SetFogOfWarEnabled, Meta = (LuaReadable = "true", LuaWritable = "true"))
        bool mFogOfWarEnabled{true};

        UPROPERTY(Transient, Setter = AddDevGold, Meta = (LuaWritable = "true"))
        float mDevGoldRequest{};

        /** @brief 개발자 모드 배속입니다. 월드 설정의 TimeDilation에 그대로 적용됩니다. */
        UPROPERTY(Transient, Setter = SetDevSpeed, Meta = (LuaReadable = "true", LuaWritable = "true"))
        float mDevSpeed{ 1.0f };
        // 단순 성능 측정용

        float mStatsTimer{};
    };

}
