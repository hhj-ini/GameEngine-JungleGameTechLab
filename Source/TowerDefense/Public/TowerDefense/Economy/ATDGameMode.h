/**
 * @file ATDGameMode.h
 * @brief 골드, 웨이브·승패 이벤트, 전투 대상 목록을 가진 TowerDefense 게임 모드입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "Core/Types.h"
#include "CoreUObject/TDelegate.h"
#include "Engine/AGameMode.h"
#include "ATDGameMode.generated.h"

namespace CoreUObject {
    class UClass;
}

namespace TowerDefense {

    class UHealthComponent;

    /**
     * @brief 한 판의 규칙을 가진 게임 모드입니다. (소유: C)
     * @details 월드에서 UWorld::GetAuthGameMode()로 얻어 Cast해서 씁니다.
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

        /**
         * @brief 월드의 게임 모드가 ATDGameMode면 돌려줍니다. 아니면 nullptr입니다.
         */
        static TowerDefense::ATDGameMode* Get(const Engine::AActor* WorldContext);

        Int32 GetGold() const;
        bool IsGameOver() const { return mGameOver; }

        /** @brief 미리보기와 설치 직전에 같은 위치의 설치 조건을 조회합니다. */
        virtual bool CanPlaceTower(const CoreUObject::UClass* TowerClass, Int32 Cost, const FVector& Location, Core::FString& Reason) const;

        /**
         * @brief 골드가 Cost 이상이면 차감하고 true를 돌려줍니다.
         */
        bool TrySpendGold(Int32 Cost);
        void AddGold(Int32 Amount);

        /**
         * @brief 비용을 확인하고 타워를 Location에 스폰합니다. 골드가 모자라면 nullptr입니다.
         */
        virtual Engine::AActor* TryPlaceTower(const CoreUObject::UClass* TowerClass, Int32 Cost, const FVector& Location);

        /** @brief 웨이브 시작·종료를 알립니다. 웨이브 러너(B)가 호출합니다. */
        void NotifyWaveStarted(Int32 WaveIndex);
        void NotifyWaveEnded(Int32 WaveIndex);

        /** @brief 본진이 파괴되면 승패를 확정합니다. */
        void EndGame(bool Victory);

        /** @brief 전투 대상 목록입니다. UHealthComponent가 BeginPlay/EndPlay에서 스스로 등록·해제합니다. */
        void RegisterCombatant(TowerDefense::UHealthComponent* Health);
        void UnregisterCombatant(TowerDefense::UHealthComponent* Health);
        const Core::TArray<TowerDefense::UHealthComponent*>& GetCombatants() const;

        FGoldChangedDelegate& GetOnGoldChanged();
        FWaveDelegate& GetOnWaveStarted();
        FWaveDelegate& GetOnWaveEnded();
        FGameOverDelegate& GetOnGameOver();

    private:
        /**
         * @brief 시작 골드입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Economy", Meta = (LuaReadable = "true"))
        Int32 mGold{200};

        Core::TArray<TowerDefense::UHealthComponent*> mCombatants{};
        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Int32 mCurrentWave{-1};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        bool mWaveActive{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        bool mGameOver{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        bool mVictory{};
        FGoldChangedDelegate mOnGoldChanged{};
        FWaveDelegate mOnWaveStarted{};
        FWaveDelegate mOnWaveEnded{};
        FGameOverDelegate mOnGameOver{};
    };

}
