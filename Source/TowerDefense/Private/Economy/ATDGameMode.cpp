/**
 * @file ATDGameMode.cpp
 * @brief 게임 모드 구현입니다. 골드·전투 대상 목록·타워 설치·본진 승패·탐색 비용 로그를 담습니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/UWorld.h"
#include "Engine/UWorldSettings.h"
#include "TowerDefense/Combat/ATDTower.h"
#include "CoreUObject/Reflection/UClass.h"
#include "Core/Log/Log.h"
#include "TowerDefense/Combat/CombatLibrary.h"
#include "TowerDefense/Economy/TowerDefenseTech.h"
#include "TowerDefense/Units/ATDUnit.h"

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

    void TowerDefense::ATDGameMode::Tick(float DeltaTime) {
        Engine::AGameMode::Tick(DeltaTime);

        if (!mLogTargetQueryStats) {
            return;
        }

        mStatsTimer += DeltaTime;

        if (mStatsTimer < 1.0f) {
            return;
        }

        const TowerDefense::Combat::FTargetQueryStats& Stats{ TowerDefense::Combat::GetTargetQueryStats() };
        const double AverageMicroseconds{ Stats.Calls > 0 ? Stats.Seconds * 1000000.0 / static_cast<double>(Stats.Calls) : 0.0 };

        UE_LOG(LogTemp, Log, "[Combat] combatants={} FindTargets calls={} candidates={} avg={:.2f}us",
            mCombatants.size(), Stats.Calls, Stats.Candidates, AverageMicroseconds);

        TowerDefense::Combat::ResetTargetQueryStats();
        mStatsTimer = 0.0f;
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

    bool TowerDefense::ATDGameMode::AddDevGold(float Amount) {
        if (!mDevMode || mGameOver || Amount <= 0.0f) {
            return false;
        }

        AddGold(static_cast<Int32>(Amount));
        UE_LOG(LogTemp, Log, "[Dev] 골드 +{} -> {}", static_cast<Int32>(Amount), mGold);

        return true;
    }

    bool TowerDefense::ATDGameMode::SetDevMode(bool Enabled) {
        mDevMode = Enabled;
        UE_LOG(LogTemp, Log, "[Dev] 개발자 모드 {}", Enabled ? "켜짐" : "꺼짐");

        // 개발자 모드를 끄면 배속도 원래대로 돌립니다.
        if (!Enabled) {
            SetDevSpeed(1.0f);
        }

        return true;
    }

    bool TowerDefense::ATDGameMode::SetDevSpeed(float Speed) {
        if (!mDevMode && Speed != 1.0f) {
            return false;
        }

        Engine::UWorld* World{GetWorld()};
        Engine::UWorldSettings* Settings{World != nullptr ? World->GetWorldSettings() : nullptr};
        if (Settings == nullptr || !Settings->SetTimeDilation(Speed)) {
            return false;
        }

        mDevSpeed = Settings->GetTimeDilation();
        UE_LOG(LogTemp, Log, "[Dev] 배속 {}x", mDevSpeed);

        return true;
    }

    void TowerDefense::ATDGameMode::NotifyCombatantDied(const TowerDefense::UHealthComponent* Dead) 
    {
        if (mGameOver || Dead == nullptr || Dead->GetTeam() != TowerDefense::ETeam::Enemy)
        {
            return;
        }

        const auto* Unit{CoreUObject::Cast<ATDUnit>(Dead->GetOwner())};
        if (Unit && !Unit->IsSpawnTemplate()) {
            ++mKills;
        }
        if (Dead->GetBounty() > 0) {
            AddGold(Dead->GetBounty());
        }
    }

    bool ATDGameMode::CanPlaceTower(const CoreUObject::UClass* TowerClass, Int32 Cost, const FVector& Location, Core::FString& Reason) const {
        Reason.clear();

        if (mGameOver || GetWorld() == nullptr || !Location.IsFinite()) {
            Reason = "BLOCKED";
        } else if (TowerClass == nullptr || Cost < 0 || !TowerClass->IsChildOf(TowerDefense::ATDTower::StaticClass())) {
            // 클래스가 타워클래스가 아니면 설치안하게
            Reason = "BLOCKED";
        } else if (!TowerDefense::Tech::GetMissingRequirement(*this, TowerClass->GetName(), TowerDefense::ETeam::Ally).empty()) {
            // 선행 건물이 없거나 부서졌으면 상위 타워를 지을 수 없습니다.
            Reason = "LOCKED";
        } else if (Cost > mGold) {
            Reason = "NO GOLD";
        } else if (!CanPlaceTowerAt(Location)) {
            Reason = "BLOCKED";
        }

        return Reason.empty();
    }

    bool ATDGameMode::CanPlaceTowerAt(const FVector& Location) const
    {
        const float SpacingSquared{ mTowerSpacing * mTowerSpacing };

        for (const TowerDefense::UHealthComponent* Health : mCombatants) {
            const Engine::AActor* Owner{ Health != nullptr ? Health->GetOwner() : nullptr };

            // 전투 대상 중 타워일때만 검증
            if (CoreUObject::Cast<TowerDefense::ATDTower>(Owner) != nullptr && !Health->IsDead()) {
                const FVector Delta{Owner->GetActorLocation() - Location};
                if (Delta.x * Delta.x + Delta.y * Delta.y < SpacingSquared) {
                    return false;
                }
            }
        }

        return true;
    }

    Engine::AActor* TowerDefense::ATDGameMode::TryPlaceTower(const CoreUObject::UClass* TowerClass, Int32 Cost, const FVector& Location) {
        // 1) 설치 가능 위치 검사: 미리보기(UpdatePlacement)와 같은 규칙을 씁니다.
        Core::FString Reason{};
        if (!CanPlaceTower(TowerClass, Cost, Location, Reason)) {
            return nullptr;
        }

        // 2) 위치를 먼저 보고 골드는 나중에 빼기
        if (!TrySpendGold(Cost)) {
            return nullptr;
        }

        // 3) 스폰 후 Location으로 이동
        Engine::AActor* Tower{ GetWorld()->SpawnActor(TowerClass) };

        if (Tower == nullptr) {
            // 설치 안됐으면 돈 원상복구
            AddGold(Cost);
            return nullptr;
        }

        Tower->SetActorLocation(Location);
        ++mTowersBuilt;

        return Tower;
    }

    Int32 ATDGameMode::CountTowers(const CoreUObject::UClass* TowerClass, TowerDefense::ETeam Team) const {
        if (TowerClass == nullptr) {
            return 0;
        }

        Int32 Count{};

        for (const TowerDefense::UHealthComponent* Health : mCombatants) {
            const Engine::AActor* Owner{ Health != nullptr ? Health->GetOwner() : nullptr };

            if (Owner != nullptr && Owner->GetClass() == TowerClass && Health->GetTeam() == Team && !Health->IsDead() && !Owner->IsPendingDestroy()) {
                ++Count;
            }
        }

        return Count;
    }

    void TowerDefense::ATDGameMode::NotifyWaveStarted(Int32 WaveIndex) {
        mCurrentWave = WaveIndex;
        mWaveActive = true;
        mOnWaveStarted.Broadcast(WaveIndex);
    }

    void TowerDefense::ATDGameMode::NotifyWaveEnded(Int32 WaveIndex) {
        if (!mGameOver && mWaveActive && mCurrentWave == WaveIndex) {
            ++mCompletedWaves;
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

    CoreUObject::TObjectRef<Engine::AActor> ATDGameMode::GetProductionBase() const {
        const auto* Health{GetBase(ETeam::Ally)};
        return CoreUObject::MakeObjectRef(Health && !Health->IsDead() ? Health->GetOwner() : nullptr);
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
