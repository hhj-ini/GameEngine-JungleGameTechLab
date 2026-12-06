/**
 * @file ATDGameMode.cpp
 * @brief 게임 모드 구현입니다. 골드·전투 대상 목록·타워 설치·본진 승패·탐색 비용 로그를 담습니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Fog/AFogOfWar.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Input/ATDBattlefieldHUD.h"
#include "TowerDefense/Input/UCommandableComponent.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/UWorld.h"
#include "Engine/Audio/FSoundPlayer.h"
#include "Engine/Navigation/NavigationPath.h"
#include "Engine/Navigation/UNavigationSystem.h"
#include "Engine/UWorldSettings.h"
#include "TowerDefense/Combat/ATDTower.h"
#include "CoreUObject/Reflection/UClass.h"
#include "Core/Log/Log.h"
#include "TowerDefense/Combat/CombatLibrary.h"
#include "TowerDefense/Economy/TowerDefenseTech.h"
#include "TowerDefense/Units/ATDUnit.h"
#include "TowerDefense/Units/ATDAllStarUnits.h"
#include "TowerDefense/Economy/TowerDefenseBalance.h"

#include <algorithm>
#include <cmath>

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

    void TowerDefense::ATDGameMode::BeginPlay() {
        Engine::AGameMode::BeginPlay();

        // 맵 파일에 NavMesh가 저장돼 있지 않으면(예: 다시 시작해서 디스크의 맵을 새로 읽음) 우클릭 이동이 전부 실패합니다.
        // 그래서 게임 시작 때 한 번 굽습니다. 언리얼 RecastNavMesh의 Runtime Generation(Static이 아닌 모드)을 아주 단순하게 흉내 낸 것입니다.
        auto* Navigation{GetWorld() != nullptr ? GetWorld()->GetSubsystem<Engine::UNavigationSystem>() : nullptr};

        if (Navigation == nullptr || Navigation->IsNavigationBuilt()) {
            return;
        }

        Core::FString Error{};
        const bool Built{Navigation->BuildNavigation(Error)};

        if (Built) {
            UE_LOG(LogTemp, Log, "[Nav] NavMesh was not saved in the map, built it at game start.");
        } else {
            UE_LOG(LogTemp, Warning, "[Nav] NavMesh missing and build failed: {}", Error);
        }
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
        mDevModeUsed = mDevModeUsed || Enabled;
        UE_LOG(LogTemp, Log, "[Dev] 개발자 모드 {}", Enabled ? "켜짐" : "꺼짐");

        // 개발자 모드를 끄면 배속도 원래대로 돌립니다.
        if (!Enabled) {
            SetDevSpeed(1.0f);
        }

        return true;
    }

    void TowerDefense::ATDGameMode::SetFogOfWar(TowerDefense::AFogOfWar* Fog) {
        mFogOfWar = Fog;

        // 안개가 늦게 등록돼도 꺼 둔 상태를 따릅니다.
        if (mFogOfWar != nullptr) {
            mFogOfWar->SetSuspended(!mFogOfWarEnabled);
        }
    }

    bool TowerDefense::ATDGameMode::SetFogOfWarEnabled(bool Enabled) {
        mFogOfWarEnabled = Enabled;

        if (mFogOfWar != nullptr) {
            mFogOfWar->SetSuspended(!Enabled);
        }

        UE_LOG(LogTemp, Log, "[Dev] 전장의 안개 {}", Enabled ? "켜짐" : "꺼짐");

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

    void ATDGameMode::RecordDamage(const UHealthComponent& Target, const Engine::AActor* Source, float Damage) {
        if (mGameOver || Target.GetTeam() != ETeam::Enemy || !Source || Damage <= 0.f) return;
        const auto* attacker = Combat::FindHealth(Source);
        if (!attacker || attacker->GetTeam() != ETeam::Ally) return;
        const auto* victim = CoreUObject::Cast<ATDUnit>(Target.GetOwner());
        if (victim && victim->IsSpawnTemplate()) return;

        auto add = [&](const char* name, const char* portrait, bool tower) {
            auto it = std::find_if(mCombatRecords.begin(), mCombatRecords.end(), [&](const auto& row) { return row.Name == name; });
            if (it == mCombatRecords.end()) {
                mCombatRecords.push_back({name, portrait, 0.f, 0, tower});
                it = mCombatRecords.end() - 1;
            }
            it->Damage += Damage;
            if (victim && Target.IsDead()) ++it->Kills;
        };
        for (const auto& part : Source->GetComponents()) {
            const auto* cmd = CoreUObject::Cast<UCommandableComponent>(part.get());
            if (!cmd) continue;
            for (const auto& kind : Balance::ProducibleUnits) {
                if (cmd->GetUnitName() == kind.DisplayName) {
                    add(kind.DisplayName, kind.Portrait, false);
                    return;
                }
            }
        }
        for (const auto& kind : Balance::BuildableTowers) {
            if (Source->GetClass()->GetName() == kind.ClassName) {
                add(kind.DisplayName, kind.Icon, true);
                return;
            }
        }
    }

    Int32 ATDGameMode::GetRecentBounty() const {
        return GetWorld()->GetTimeSeconds() < mBountyUntil ? mRecentBounty : 0;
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
            const Int32 Reward{ std::max<Int32>(1, static_cast<Int32>(std::lround(static_cast<double>(Dead->GetBounty()) * TowerDefense::Balance::KillGoldMultiplier))) };
            mRecentBounty = GetRecentBounty() + Reward;
            mBountyUntil = GetWorld()->GetTimeSeconds() + 1.5f;
            AddGold(Reward);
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
        } else if (!CanPlaceTowerAt(Location, TowerDefense::ATDTower::FindClassFootprintSize(TowerClass))) {
            Reason = "BLOCKED";
        }

        return Reason.empty();
    }

    bool ATDGameMode::CanPlaceTowerAt(const FVector& Location, float FootprintSize) const
    {
        const float SpacingSquared{ mTowerSpacing * mTowerSpacing };

        for (const TowerDefense::UHealthComponent* Health : mCombatants) {
            const auto* Tower{ CoreUObject::Cast<TowerDefense::ATDTower>(Health != nullptr ? Health->GetOwner() : nullptr) };

            // 전투 대상 중 타워일때만 검증
            if (Tower == nullptr || Health->IsDead()) {
                continue;
            }

            const FVector Delta{ Tower->GetActorLocation() - Location };
            if (Delta.x * Delta.x + Delta.y * Delta.y < SpacingSquared) {
                return false;
            }

            // 두 타워의 바닥 정사각형이 겹치면 안 됩니다. 몸빵탑처럼 큰 타워가 옆 칸까지 덮는 것을 막습니다.
            // 맞닿기만 하는 것(건설 칸 두 개가 붙은 경우)은 허용합니다.
            const float Reach{ (FootprintSize + Tower->GetFootprintSize()) * 0.5f - 0.01f };
            if (std::abs(Delta.x) < Reach && std::abs(Delta.y) < Reach) {
                return false;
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

        // 4) 타워가 선 자리 근처 NavMesh 타일만 다시 구워, 유닛이 타워를 돌아가는 길을 찾게 합니다.
        //    건설 현장도 실제 장애물이자 전투 대상이라 설치 즉시 길을 막습니다.
        if (auto* Placed{CoreUObject::Cast<TowerDefense::ATDTower>(Tower)}) {
            Placed->RebuildNavigationAround(Placed->GetObstacleBounds());
            // 5) 바로 완성하지 않고 건설 시간 동안 아래부터 지어 올립니다.
            Placed->BeginConstruction(Placed->GetConstructionSeconds());
        }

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
                // 다 짓기 전의 타워는 선행 건물로 치지 않습니다.
                const auto* Tower{CoreUObject::Cast<TowerDefense::ATDTower>(Owner)};
                if (Tower != nullptr && Tower->IsUnderConstruction()) {
                    continue;
                }

                ++Count;
            }
        }

        return Count;
    }

    float TowerDefense::ATDGameMode::GetScaledUnitBuildTime(float BaseBuildTime) const {
        return TowerDefense::Balance::ScaleUnitBuildTime(BaseBuildTime, mCurrentWave);
    }

    void TowerDefense::ATDGameMode::NotifyWaveStarted(Int32 WaveIndex) {
        mCurrentWave = WaveIndex;
        mWaveActive = true;
        mOnWaveStarted.Broadcast(WaveIndex);
    }

    void TowerDefense::ATDGameMode::NotifyWaveEnded(Int32 WaveIndex) {
        if (!mGameOver && WaveIndex > 0 &&
            std::find(mCompletedWaveIndices.begin(), mCompletedWaveIndices.end(), WaveIndex) == mCompletedWaveIndices.end()) {
            mCompletedWaveIndices.push_back(WaveIndex);
            ++mCompletedWaves;
            if (mCurrentWave == WaveIndex) {
                mWaveActive = false;
            }
        }
        mOnWaveEnded.Broadcast(WaveIndex);
    }

    void TowerDefense::ATDGameMode::EndGame(bool Victory) {
        if (mGameOver) {
            return;
        }

        mGameOver = true;
        mVictory = Victory;
        std::stable_sort(mCombatRecords.begin(), mCombatRecords.end(), [](const auto& a, const auto& b) {
            return a.Damage != b.Damage ? a.Damage > b.Damage : a.Kills > b.Kills;
        });

        // 결과 화면이 있으면 승리음은 결과 화면이 냅니다(중복 방지). 없을 때만 알림 종류로 냅니다.
        const auto* Hud{GetWorld() ? CoreUObject::Cast<ATDBattlefieldHUD>(GetWorld()->GetHUD()) : nullptr};
        if (Victory && !(Hud && Hud->HasResultScreen())) {
            Engine::FSoundPlayer::PlaySound2D(GetWorld(), mVictorySound, 1.0f, Engine::ESoundKind::Alert);
        }

        mOnGameOver.Broadcast(Victory);

        if (!Hud || !Hud->HasResultScreen()) PlayEndingCinematic();
    }

    bool ATDGameMode::HasEndingCinematic() const {
        return mGameOver && mPlayEndingCinematic && !(mVictory ? mVictoryCinematic : mDefeatCinematic).empty();
    }

    bool ATDGameMode::DevPlayEndingCinematic(bool Victory) {
        const Core::FString& Path{Victory ? mVictoryCinematic : mDefeatCinematic};
        if (!mDevMode || Path.empty() || GetWorld() == nullptr) {
            return false;
        }
        UE_LOG(LogTemp, Log, "[Dev] {} 컷신으로 이동", Victory ? "승리" : "패배");
        return GetWorld()->RequestLevelTransition(Path);
    }

    bool ATDGameMode::PlayEndingCinematic() {
        return HasEndingCinematic() && GetWorld() && GetWorld()->RequestLevelTransition(mVictory ? mVictoryCinematic : mDefeatCinematic);
    }

    bool ATDGameMode::HasCoachAuraAt(const FVector& Position, const UHealthComponent* Recipient) const {
        for (const auto* Health : mCoaches) {
            if (Health == Recipient) continue;
            const auto* Coach{Health->GetOwner()};
            if (Health->IsDead() || Health->GetTeam() != ETeam::Ally || Coach->IsPendingDestroy()) continue;
            const FVector Offset{Coach->GetActorLocation() - Position};
            if (Offset.x * Offset.x + Offset.y * Offset.y <= Balance::CoachAuraRadius * Balance::CoachAuraRadius) return true;
        }
        return false;
    }

    void TowerDefense::ATDGameMode::RegisterCombatant(TowerDefense::UHealthComponent* Health) {
        if (Health != nullptr && std::find(mCombatants.begin(), mCombatants.end(), Health) == mCombatants.end()) {
            mCombatants.push_back(Health);
            const auto* Coach{CoreUObject::Cast<ATDCoach>(Health->GetOwner())};
            if (Coach && !Coach->IsSpawnTemplate()) mCoaches.push_back(Health);
        }
    }

    void TowerDefense::ATDGameMode::UnregisterCombatant(TowerDefense::UHealthComponent* Health) {
        std::erase(mCombatants, Health);
        std::erase(mCoaches, Health);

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
            Base->GetOnDamaged().AddDynamic(this, &TowerDefense::ATDGameMode::HandleAllyBaseDamaged);
        } else if (Base->GetTeam() == TowerDefense::ETeam::Enemy) {
            mEnemyBase = Base;
            Base->GetOnDeath().AddDynamic(this, &TowerDefense::ATDGameMode::HandleEnemyBaseDeath);
        }
    }

    void TowerDefense::ATDGameMode::HandleAllyBaseDamaged(const TowerDefense::FDamageInfo& Info) {
        (void)Info;
        const Engine::UWorld* World{GetWorld()};

        if (World && !IsGameOver()) mLastBaseHitTime = World->GetTimeSeconds();
        if (World == nullptr || IsGameOver() || mBaseAlertSound.empty()) {
            return;
        }

        // RTS의 "기지가 공격받고 있습니다": 계속 맞아도 쿨다운마다 한 번만 울려야 경고가 소음이 되지 않습니다.
        const float Now{World->GetTimeSeconds()};

        if (Now - mLastBaseAlertTime < mBaseAlertCooldown) {
            return;
        }

        mLastBaseAlertTime = Now;
        Engine::FSoundPlayer::PlaySound2D(World, mBaseAlertSound, 1.0f, Engine::ESoundKind::Alert);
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
