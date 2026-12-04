/**
 * @file ATDGameMode.cpp
 * @brief 게임 모드의 스텁 구현입니다. 골드·전투 대상 목록·본진 승패·이벤트 통로를 채웠고 타워 스폰은 C가 채웁니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/UWorld.h"

#include <algorithm>

namespace TowerDefense {

    TowerDefense::ATDGameMode::ATDGameMode() {
        // RTS라서 플레이어가 조종할 몸(폰)이 없습니다. 비워 두면 폰이 스폰되지 않고, 맵에 배치한 카메라가 화면이 됩니다.
        SetDefaultPawnClassName("");
        SetPlayerControllerClassName("ATDPlayerController");
    }

    TowerDefense::ATDGameMode::~ATDGameMode() = default;

    TowerDefense::ATDGameMode* TowerDefense::ATDGameMode::Get(const Engine::AActor* WorldContext) {
        const Engine::UWorld* World{WorldContext != nullptr ? WorldContext->GetWorld() : nullptr};

        return World != nullptr ? CoreUObject::Cast<TowerDefense::ATDGameMode>(World->GetAuthGameMode()) : nullptr;
    }

    Int32 TowerDefense::ATDGameMode::GetGold() const {
        return mGold;
    }

    bool TowerDefense::ATDGameMode::TrySpendGold(Int32 Cost) {
        if (Cost < 0 || mGold < Cost) {
            return false;
        }

        mGold -= Cost;
        mOnGoldChanged.Broadcast(mGold);

        return true;
    }

    void TowerDefense::ATDGameMode::AddGold(Int32 Amount) {
        mGold += Amount;
        mOnGoldChanged.Broadcast(mGold);
    }

    bool ATDGameMode::CanPlaceTower(const CoreUObject::UClass* TowerClass, Int32 Cost, const FVector& Location, Core::FString& Reason) const {
        Reason.clear();
        if (mGameOver || !Location.IsFinite()) {
            Reason = "설치 불가";
        } else if (TowerClass == nullptr || Cost < 0) {
            Reason = "타워 정보 대기";
        } else if (Cost > mGold) {
            Reason = "골드 부족";
        } else {
            // C가 제공하는 설치 규칙과 실제 스폰을 함께 연결합니다.
            Reason = "설치 시스템 대기";
        }
        return false;
    }

    Engine::AActor* TowerDefense::ATDGameMode::TryPlaceTower(const CoreUObject::UClass* TowerClass, Int32 Cost, const FVector& Location) {
        // TODO(C): 설치 가능 위치 검사 → TrySpendGold(Cost) → GetWorld()->SpawnActor(TowerClass) 후 Location으로 이동
        (void)TowerClass;
        (void)Cost;
        (void)Location;
        return nullptr;
    }

    void TowerDefense::ATDGameMode::NotifyWaveStarted(Int32 WaveIndex) {
        mCurrentWave = WaveIndex;
        mWaveActive = true;
        mOnWaveStarted.Broadcast(WaveIndex);
    }

    void TowerDefense::ATDGameMode::NotifyWaveEnded(Int32 WaveIndex) {
        if (mCurrentWave == WaveIndex) {
            mWaveActive = false;
        }
        mOnWaveEnded.Broadcast(WaveIndex);
    }

    void TowerDefense::ATDGameMode::EndGame(bool Victory) {
        if (mGameOver) {
            return;
        }

        mGameOver = true;
        mVictory = Victory;
        mOnGameOver.Broadcast(Victory);
    }

    void TowerDefense::ATDGameMode::RegisterCombatant(TowerDefense::UHealthComponent* Health) {
        if (Health != nullptr && std::find(mCombatants.begin(), mCombatants.end(), Health) == mCombatants.end()) {
            mCombatants.push_back(Health);
        }
    }

    void TowerDefense::ATDGameMode::UnregisterCombatant(TowerDefense::UHealthComponent* Health) {
        std::erase(mCombatants, Health);

        if (Health == mAllyBase) {
            mAllyBase = nullptr;
        }

        if (Health == mEnemyBase) {
            mEnemyBase = nullptr;
        }
    }

    void TowerDefense::ATDGameMode::RegisterBase(TowerDefense::UHealthComponent* Base) {
        if (Base == nullptr) {
            return;
        }

        if (Base->GetTeam() == TowerDefense::ETeam::Ally) {
            mAllyBase = Base;
            Base->GetOnDeath().AddDynamic(this, &TowerDefense::ATDGameMode::HandleAllyBaseDeath);
        } else if (Base->GetTeam() == TowerDefense::ETeam::Enemy) {
            mEnemyBase = Base;
            Base->GetOnDeath().AddDynamic(this, &TowerDefense::ATDGameMode::HandleEnemyBaseDeath);
        }
    }

    TowerDefense::UHealthComponent* TowerDefense::ATDGameMode::GetBase(TowerDefense::ETeam Team) const {
        if (Team == TowerDefense::ETeam::Ally) {
            return mAllyBase;
        }

        return Team == TowerDefense::ETeam::Enemy ? mEnemyBase : nullptr;
    }

    void TowerDefense::ATDGameMode::HandleAllyBaseDeath(Engine::AActor* Killer) {
        (void)Killer;
        EndGame(false);
    }

    void TowerDefense::ATDGameMode::HandleEnemyBaseDeath(Engine::AActor* Killer) {
        (void)Killer;
        EndGame(true);
    }

    const Core::TArray<TowerDefense::UHealthComponent*>& TowerDefense::ATDGameMode::GetCombatants() const {
        return mCombatants;
    }

    TowerDefense::ATDGameMode::FGoldChangedDelegate& TowerDefense::ATDGameMode::GetOnGoldChanged() {
        return mOnGoldChanged;
    }

    TowerDefense::ATDGameMode::FWaveDelegate& TowerDefense::ATDGameMode::GetOnWaveStarted() {
        return mOnWaveStarted;
    }

    TowerDefense::ATDGameMode::FWaveDelegate& TowerDefense::ATDGameMode::GetOnWaveEnded() {
        return mOnWaveEnded;
    }

    TowerDefense::ATDGameMode::FGameOverDelegate& TowerDefense::ATDGameMode::GetOnGameOver() {
        return mOnGameOver;
    }

}
