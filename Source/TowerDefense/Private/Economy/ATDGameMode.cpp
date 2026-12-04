/**
 * @file ATDGameMode.cpp
 * @brief 게임 모드의 스텁 구현입니다. 골드·전투 대상 목록·본진 승패·이벤트 통로를 채웠고 타워 스폰은 C가 채웁니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/UWorld.h"
#include "TowerDefense/Combat/ATDTower.h"
#include "CoreUObject/Reflection/UClass.h"

#include <algorithm>

namespace TowerDefense {

    TowerDefense::ATDGameMode::ATDGameMode() = default;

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

    bool ATDGameMode::CanPlaceTowerAt(const FVector& Location) const
    {
        // TODO? : 타워 놓을 때 유닛이 지나가고 있으면 그땐 못놓게 해야하는거 아닌가?? -> 추후 보고 검증 필요시 로직 추가해야함.

        // 타워를 중심으로 한변의 길이가 mTowerSpacing인 정사각형안에는 타워를 놓을 수 없음.
        
        // 타워 간격 면적
        const float SpacingSquared{ mTowerSpacing * mTowerSpacing };

        for (const TowerDefense::UHealthComponent* Health : mCombatants) {
            const Engine::AActor* Owner{ Health != nullptr ? Health->GetOwner() : nullptr };

            // 전투 대상 중 타워일때만 검증
            if (CoreUObject::Cast<TowerDefense::ATDTower>(Owner) != nullptr && Owner->GetActorLocation().DistanceSquared(Location) < SpacingSquared) {
                return false;
            }
        }

        return true;
    }

    Engine::AActor* TowerDefense::ATDGameMode::TryPlaceTower(const CoreUObject::UClass* TowerClass, Int32 Cost, const FVector& Location) 
    {
        Engine::UWorld* World{ GetWorld() };

        if (mGameOver || World == nullptr || TowerClass == nullptr) 
        {
            return nullptr;
        }

        // 클래스가 타워클래스가 아니면 설치안하게
        if (!TowerClass->IsChildOf(TowerDefense::ATDTower::StaticClass())) 
        {
            return nullptr;
        }

        // 위치를 먼저 보고 골드는 나중에 빼기
        if (!CanPlaceTowerAt(Location) || !TrySpendGold(Cost)) {
            return nullptr;
        }

        Engine::AActor* Tower{ World->SpawnActor(TowerClass) };

        if (Tower == nullptr) {
            AddGold(Cost);
            // 설치 안됐으면 돈 원상복구
            return nullptr;
        }

        Tower->SetActorLocation(Location);

        return Tower;
    }

    void TowerDefense::ATDGameMode::NotifyWaveStarted(Int32 WaveIndex) {
        mOnWaveStarted.Broadcast(WaveIndex);
    }

    void TowerDefense::ATDGameMode::NotifyWaveEnded(Int32 WaveIndex) {
        mOnWaveEnded.Broadcast(WaveIndex);
    }

    void TowerDefense::ATDGameMode::EndGame(bool Victory) {
        if (mGameOver) {
            return;
        }

        mGameOver = true;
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
