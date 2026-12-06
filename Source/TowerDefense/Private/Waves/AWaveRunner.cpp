/**
 * @file AWaveRunner.cpp
 * @brief 웨이브 러너의 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Waves/AWaveRunner.h"
#include "TowerDefense/Combat/CombatLibrary.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Units/ATDUnit.h"
#include "TowerDefense/Units/FFlowField.h"
#include "TowerDefense/Units/FFlowFieldMovementProvider.h"
#include "TowerDefense/Units/FNavMeshMovementProvider.h"
#include "TowerDefense/Units/UFlowFieldDebugComponent.h"
#include "TowerDefense/Waves/AWaveSpawner.h"
#include "Core/Log/Log.h"
#include "Engine/Component/ULuaScriptComponent.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/ULevel.h"
#include "Engine/UWorld.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>

namespace TowerDefense {

    TowerDefense::AWaveRunner::AWaveRunner() = default;

    TowerDefense::AWaveRunner::~AWaveRunner() = default;

    Core::TArray<Core::FString> AWaveRunner::GetPendingTemplates() const {
        // 강화 모드에서 병종 구성이 있으면 실제로 나올 구성을 그대로 미리 보여 줍니다.
        if (mEscalatingWaves && GetPendingWave()) {
            FWaveComposition Plan{BuildComposition(mWaveIndex, std::min(GetWaveCount(), GetWaveEnemyCap(mWaveIndex)))};

            if (!Plan.mNames.empty()) {
                return std::move(Plan.mNames);
            }
        }

        Core::TArray<Core::FString> names;
        if (const auto* spawner = FindSpawner(); spawner && GetPendingWave()) {
            const int count = GetWaveCount();
            for (int i = 0; i < count; ++i) names.push_back(spawner->GetUpcomingTemplate(i));
        }
        return names;
    }

    void TowerDefense::AWaveRunner::Tick(float DeltaTime) {
        Engine::AActor::Tick(DeltaTime);

        // 강화 모드는 웨이브가 겹칠 수 있어 아래의 한 웨이브 흐름과 따로 돕니다.
        if (mEscalatingWaves) {
            TickEscalating(DeltaTime);
            return;
        }

        if (mFinished) {
            return;
        }

        mElapsed += DeltaTime;

        // 1) 시작 대기: 예) 1웨이브는 StartDelay 3초, 2웨이브부터는 WaveBreak 10초를 쉰 뒤 시작 알림(A의 UI가 "Wave 2"를 띄움).
        if (!mStarted) {
            if (mElapsed < (mWaveIndex == 1 ? mStartDelay : mWaveBreak)) {
                return;
            }

            mStarted = true;
            mNextSpawnTime = mElapsed;
            UE_LOG(LogTemp, Log, "[Wave] wave {} started", mWaveIndex);

            // M7: 웨이브 적이 같이 쓸 흐름장을 게임에서 한 번만 만듭니다. 적이 5마리든 50마리든 길찾기는 이 한 번입니다.
            if (mFlowField == nullptr) {
                BuildFlowField();
            }

            if (TowerDefense::ATDGameMode* GameMode{TowerDefense::ATDGameMode::Get(this)}) {
                GameMode->NotifyWaveStarted(mWaveIndex);
            }
        }

        // 2) 내보내기: 예) Count 5, Interval 1초 → 3, 4, 5, 6, 7초에 한 마리씩.
        if (mSpawned < GetWaveCount() && mElapsed >= mNextSpawnTime) {
            if (TowerDefense::AWaveSpawner* Spawner{FindSpawner()}) {
                // 흐름장이 있으면 흐름장 이동으로, 없으면(nullptr) 유닛 기본값인 NavMesh 이동으로 진군합니다.
                if (TowerDefense::ATDUnit* Unit{Spawner->SpawnUnit(mFlowProvider.get())}) {
                    mUnits.push_back(CoreUObject::MakeObjectRef(Unit));
                }
            } else {
                UE_LOG(LogTemp, Warning, "[Wave] spawner '{}' not found", mSpawnerName);
            }

            // 실패해도 한 마리로 셉니다. 스포너가 없을 때 매 프레임 다시 시도하며 로그가 쏟아지지 않게 합니다.
            ++mSpawned;
            mNextSpawnTime += mInterval;
            return;
        }

        // 3) 다 내보낸 뒤 모두 죽으면 웨이브 종료 알림. 승패와는 무관합니다.
        if (mSpawned >= GetWaveCount() && GetRemainingEnemies() == 0) {
            UE_LOG(LogTemp, Log, "[Wave] wave {} ended", mWaveIndex);

            if (TowerDefense::ATDGameMode* GameMode{TowerDefense::ATDGameMode::Get(this)}) {
                GameMode->NotifyWaveEnded(mWaveIndex);
            }

            // 4) 마지막 웨이브였으면 멈추고, 아니면 다음 웨이브를 준비합니다(쉬는 시간은 1)에서 기다림).
            if (mMaxWaves > 0 && mWaveIndex >= mMaxWaves) {
                mFinished = true;
                return;
            }

            ++mWaveIndex;
            mStarted = false;
            mElapsed = 0.0f;
            mSpawned = 0;
            mUnits.clear();
        }
    }

    void TowerDefense::AWaveRunner::EndPlay() {
        for (const CoreUObject::TObjectRef<TowerDefense::ATDUnit>& Handle : mUnits) {
            if (TowerDefense::ATDUnit* Unit{Handle.Get()}) {
                Unit->SetMovementProvider(&TowerDefense::FNavMeshMovementProvider::Get());
            }
        }

        for (const FActiveWave& Wave : mActiveWaves) {
            for (const CoreUObject::TObjectRef<TowerDefense::ATDUnit>& Handle : Wave.mUnits) {
                if (TowerDefense::ATDUnit* Unit{Handle.Get()}) {
                    Unit->SetMovementProvider(&TowerDefense::FNavMeshMovementProvider::Get());
                }
            }
        }

        if (TowerDefense::UFlowFieldDebugComponent* Debug{mFlowDebug.Get()}) {
            Debug->SetFlowField(nullptr);
        }

        mFlowProvider.reset();
        mFlowField.reset();
        Engine::AActor::EndPlay();
    }

    void TowerDefense::AWaveRunner::RefreshFlowField(const FBox& Area) {
        const Engine::UWorld* World{GetWorld()};
        if (mFlowField == nullptr || World == nullptr) {
            return;
        }

        // 흐름장 이동을 쓰는 적들은 이 흐름장을 참조로 읽으므로, 다시 계산하면 다음 프레임부터 바로 새 방향을 따릅니다.
        const auto Start{std::chrono::steady_clock::now()};
        const Int32 Changed{mFlowField->RefreshArea(*World, Area)};
        const double Milliseconds{std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - Start).count()};
        UE_LOG(LogTemp, Log, "[Flow] {}: rebuilt around {:.1f}x{:.1f}m, {} cells changed, {:.2f}ms", GetName(), Area.mMaximum.x - Area.mMinimum.x,
            Area.mMaximum.y - Area.mMinimum.y, Changed, Milliseconds);
    }

    void TowerDefense::AWaveRunner::BuildFlowField() {
        const Engine::UWorld* World{GetWorld()};
        const TowerDefense::AWaveSpawner* Spawner{FindSpawner()};
        FVector Goal{};

        if (World == nullptr || Spawner == nullptr || !Spawner->FindGoalLocation(Goal)) {
            return;
        }

        auto Field{std::make_unique<TowerDefense::FFlowField>()};

        // 목표는 본진 둘레 칸 전체입니다. 본진 상자를 못 구하면 본진 앞 한 점(Goal)만 목표로 씁니다.
        FBox GoalArea{};
        const bool HasArea{Spawner->FindGoalArea(GoalArea)};

        if (!Field->BuildGrid(*World, 1.0f) || !Field->BuildDistance(Goal, HasArea ? &GoalArea : nullptr) || !Field->BuildDirection()) {
            UE_LOG(LogTemp, Warning, "[Flow] build failed (no NavMesh bounds?), enemies use NavMesh");
            return;
        }

        UE_LOG(LogTemp, Log, "[Flow] walkable {}/{} cells, goal ({:.1f}, {:.1f}){}", Field->CountWalkable(), Field->GetWidth() * Field->GetHeight(), Goal.x,
            Goal.y, Field->DirectionToText());

        mFlowField = std::move(Field);
        mFlowProvider = std::make_unique<TowerDefense::FFlowFieldMovementProvider>(*mFlowField);

        // 5단계: 화살표를 화면에 그리는 컴포넌트와, V 키로 그것을 켜고 끄는 Lua 스크립트를 러너에 붙입니다. 화살표는 기본으로 꺼져 있습니다.
        // 키 입력은 Lua 스크립트만 받으므로 스크립트가 필요합니다. 맵 파일을 고치지 않으려고 여기서 붙입니다.
        auto Debug{CoreUObject::NewObject<TowerDefense::UFlowFieldDebugComponent>()};
        Debug->SetName("FlowFieldDebug");
        Debug->SetFlowField(mFlowField.get());
        Debug->SetShowArrows(mShowFlowField);
        TowerDefense::UFlowFieldDebugComponent* Added{Debug.get()};

        if (AddComponent(std::move(Debug))) {
            mFlowDebug = CoreUObject::MakeObjectRef(Added);
        }

        auto Toggle{CoreUObject::NewObject<Engine::ULuaScriptComponent>()};
        Toggle->SetName("FlowFieldDebugToggle");
        Toggle->SetScriptPath("Scripts/FlowFieldDebug.lua");
        AddComponent(std::move(Toggle));
    }

    TowerDefense::AWaveSpawner* TowerDefense::AWaveRunner::FindSpawner() const {
        if (GetWorld() == nullptr || GetWorld()->GetPersistentLevel() == nullptr) {
            return nullptr;
        }

        for (const auto& Actor : GetWorld()->GetPersistentLevel()->GetActors()) {
            auto* Spawner{CoreUObject::Cast<TowerDefense::AWaveSpawner>(Actor.get())};

            if (Spawner != nullptr && Spawner->GetName() == mSpawnerName) {
                return Spawner;
            }
        }

        return nullptr;
    }

    Int32 TowerDefense::AWaveRunner::GetWaveEnemyCap(Int32 Wave) const {
        const Int32 BaseCap{std::max(mMaxEnemiesPerWave, 1)};
        return (mMaxWaves >= 10 && Wave >= 9) ? std::max(BaseCap, 100) : BaseCap;
    }

    Int32 TowerDefense::AWaveRunner::GetWaveCount() const {
        // 강화 모드는 마릿수를 이전 웨이브의 처치 보상으로 정해 mPlannedCount에 둡니다. 첫 웨이브는 Count입니다.
        if (mEscalatingWaves) {
            return mPlannedCount > 0 ? mPlannedCount : std::max(mCount, 1);
        }

        return std::max(mCount + mCountIncrease * (mWaveIndex - 1), 0);
    }

    Int32 TowerDefense::AWaveRunner::GetRemainingEnemies() const {
        // 강화 모드: 적은 나오는 즉시 모두 필드에 있으므로, 겹쳐 온 웨이브까지 합쳐 살아 있는 적만 셉니다.
        if (mEscalatingWaves) {
            Int32 Alive{};

            for (const FActiveWave& Wave : mActiveWaves) {
                for (const CoreUObject::TObjectRef<TowerDefense::ATDUnit>& Handle : Wave.mUnits) {
                    const TowerDefense::ATDUnit* Unit{Handle.Get()};

                    if (Unit != nullptr && !Unit->IsPendingDestroy() && Unit->GetState() != TowerDefense::EUnitState::Dead) {
                        ++Alive;
                    }
                }
            }

            return Alive;
        }

        if (!mStarted || mFinished) return 0;
        // 아직 나오지 않은 적을 포함하되 출격에 실패한 슬롯은 제외한다.
        Int32 remaining = std::max(0, GetWaveCount() - mSpawned);
        for (const CoreUObject::TObjectRef<TowerDefense::ATDUnit>& Handle : mUnits) {
            const TowerDefense::ATDUnit* Unit{Handle.Get()};

            if (Unit != nullptr && !Unit->IsPendingDestroy() && Unit->GetState() != TowerDefense::EUnitState::Dead) {
                ++remaining;
            }
        }

        return remaining;
    }

    namespace {
        /** @brief 웨이브 하나에서 아직 살아 있는 적 수입니다. */
        template <typename TUnits>
        Int32 CountAlive(const TUnits& Units) {
            Int32 Alive{};

            for (const auto& Handle : Units) {
                const TowerDefense::ATDUnit* Unit{Handle.Get()};

                if (Unit != nullptr && !Unit->IsPendingDestroy() && Unit->GetState() != TowerDefense::EUnitState::Dead) {
                    ++Alive;
                }
            }

            return Alive;
        }

        /** @brief 스폰 지점끼리 최소 이만큼(m) 떨어져야 합니다. 더 가까운 후보밖에 없으면 지점을 더 만들지 않습니다. */
        constexpr float MinGateSeparation{30.0f};

        /** @brief 스폰 후보 칸 둘레에서 걸을 수 있어야 하는 칸 수입니다. 2면 5×5칸이 트여 있어야 합니다. */
        constexpr Int32 GateClearance{2};
    }

    void TowerDefense::AWaveRunner::TickEscalating(float DeltaTime) {
        // 1) 다 잡힌 웨이브는 끝났다고 알리고 목록에서 뺍니다. 웨이브가 겹쳐 있어도 웨이브마다 따로 끝납니다.
        for (size_t Index{}; Index < mActiveWaves.size();) {
            if (CountAlive(mActiveWaves[Index].mUnits) == 0) {
                if (TowerDefense::ATDGameMode* GameMode{TowerDefense::ATDGameMode::Get(this)}) {
                    GameMode->NotifyWaveEnded(mActiveWaves[Index].mIndex);
                }

                UE_LOG(LogTemp, Log, "[Wave] wave {} cleared", mActiveWaves[Index].mIndex);
                mActiveWaves.erase(mActiveWaves.begin() + static_cast<std::ptrdiff_t>(Index));
            } else {
                ++Index;
            }
        }

        // 2) 마지막 웨이브까지 내보냈으면 더 이상 카운트다운이 없습니다. 남은 적이 모두 잡히면 끝입니다.
        if (mLaunchedLast) {
            mFinished = mActiveWaves.empty();
            return;
        }

        // 3) 처음에는 1웨이브 마릿수와 시작 대기 시간을 정합니다.
        if (mPlannedCount <= 0) {
            mPlannedCount = std::max(mCount, 1);
            mCountdownTarget = mStartDelay;
        }

        mElapsed += DeltaTime;

        // 4) 적을 모두 잡았으면 정해진 시간을 다 기다리지 않고 WaveBreak 뒤에 다음 웨이브가 옵니다(이미 그보다 늦게 잡았으면 바로).
        if (!mCountdownShortened && mWaveIndex > 1 && GetRemainingEnemies() == 0) {
            mCountdownShortened = true;
            mCountdownTarget = std::min(mCountdownTarget, mElapsed + mWaveBreak);
        }

        // 5) 시간이 되면 이전 웨이브를 다 못 잡았어도 다음 웨이브가 옵니다.
        if (mElapsed >= mCountdownTarget) {
            LaunchWave();
        }
    }

    void TowerDefense::AWaveRunner::LaunchWave() {
        TowerDefense::AWaveSpawner* Spawner{FindSpawner()};
        const Int32 Wave{mWaveIndex};
        const Int32 Count{std::min(GetWaveCount(), GetWaveEnemyCap(Wave))};

        if (Spawner == nullptr) {
            UE_LOG(LogTemp, Warning, "[Wave] spawner '{}' not found", mSpawnerName);
        }

        // 흐름장과 스폰 지점은 첫 웨이브에서 한 번 만듭니다(흐름장이 안 만들어졌으면 웨이브마다 다시 시도합니다).
        if (mFlowField == nullptr) {
            BuildFlowField();
        }

        if (mGates.empty()) {
            BuildGates();
        }

        if (TowerDefense::ATDGameMode* GameMode{TowerDefense::ATDGameMode::Get(this)}) {
            GameMode->NotifyWaveStarted(Wave);
        }

        // 이번 웨이브가 쓸 스폰 지점들에 마릿수를 나눕니다. 예: 10마리, 3곳 → 4, 3, 3마리.
        const Core::TArray<Int32> Gates{PickWaveGates(Wave)};
        const Int32 GateUsed{std::max(static_cast<Int32>(Gates.size()), 1)};
        const float HealthScale{std::min(mMaxHealthScale, 1.0f + mHealthGrowthPerWave * static_cast<float>(Wave - 1))};

        FActiveWave Active{};
        Active.mIndex = Wave;
        Int32 BountyPool{};

        // 병종 구성: 삼대장이 있으면 맨 앞에 오므로, 아래에서 입구에 한 마리씩 돌려 담으면 삼대장이 서로 다른 입구로 갈라집니다.
        const FWaveComposition Plan{BuildComposition(Wave, Count)};
        mWeakCursor += Plan.mWeakUsed;
        mMediumCursor += Plan.mMediumUsed;

        if (Spawner != nullptr) {
            // 입구마다 나선 자리 번호를 따로 셉니다.
            Core::TArray<Int32> Cursors(Gates.size(), 0);

            for (Int32 Index{}; Index < Count; ++Index) {
                // 마릿수를 입구에 돌려 담습니다. 예: 10마리, 3곳 → 4, 3, 3마리. 종류도 입구마다 고르게 섞입니다.
                const Int32 GateOrder{Index % GateUsed};
                const Int32 GateIndex{Gates[static_cast<size_t>(GateOrder)]};

                // 한 입구의 적들은 나선으로 벌려 세웁니다. 자리를 못 찾으면 스포너 자리에 서고 NavMesh/흐름장이 알아서 걷게 합니다.
                FVector Foot{};
                const FVector* FootPtr{nullptr};

                if (mFlowField != nullptr && GateIndex < static_cast<Int32>(mGates.size()) &&
                    mFlowField->FindSpawnSlot(mGates[static_cast<size_t>(GateIndex)], Cursors[static_cast<size_t>(GateOrder)], mSpawnSpacing, Foot)) {
                    FootPtr = &Foot;
                }

                const Core::FString* TemplateName{static_cast<size_t>(Index) < Plan.mNames.size() ? &Plan.mNames[static_cast<size_t>(Index)] : nullptr};
                TowerDefense::ATDUnit* Unit{Spawner->SpawnUnit(mFlowProvider.get(), FootPtr, TemplateName)};

                if (Unit == nullptr) {
                    continue;
                }

                if (TowerDefense::UHealthComponent* Health{TowerDefense::Combat::FindHealth(Unit)}) {
                    BountyPool += Health->GetBounty();

                    // 삼대장은 기획한 체력 그대로 나옵니다. 배율은 나머지 적에게만 겹칩니다.
                    if (HealthScale > 1.001f && Index >= Plan.mBosses) {
                        Health->SetMaxHP(Health->GetMaxHP() * HealthScale);
                        Health->SetHP(Health->GetMaxHP());
                    }
                }

                Active.mUnits.push_back(CoreUObject::MakeObjectRef(Unit));
            }
        }

        // 다음 웨이브는 이번 웨이브의 처치 보상으로 플레이어가 살 수 있는 유닛 수만큼 늘어납니다.
        const Int32 Growth{GetNextWaveGrowth(BountyPool)};
        const Int32 NextCount{std::min(Count + Growth, GetWaveEnemyCap(Wave + 1))};

        UE_LOG(LogTemp, Log, "[Wave] wave {} launched: {} enemies from {} gate(s), bounty pool {}, hp x{:.2f}; next wave {} enemies", Wave, Active.mUnits.size(),
            GateUsed, BountyPool, HealthScale, NextCount);

        mActiveWaves.push_back(std::move(Active));

        if (mMaxWaves > 0 && Wave >= mMaxWaves) {
            mLaunchedLast = true;
            return;
        }

        // 다음 웨이브를 준비합니다. 적이 남아 있어도 mForcedWaveInterval이 지나면 옵니다.
        ++mWaveIndex;
        mPlannedCount = NextCount;
        mElapsed = 0.0f;
        mCountdownTarget = mForcedWaveInterval;
        mCountdownShortened = false;
    }

    TowerDefense::AWaveRunner::FWaveComposition TowerDefense::AWaveRunner::BuildComposition(Int32 Wave, Int32 Count) const {
        FWaveComposition Plan{};

        // 약한 적 목록이 없으면 구성을 쓰지 않습니다. 스포너가 자기 목록을 차례로 돌립니다.
        if (mWeakTemplateNames.empty() || Count <= 0) {
            return Plan;
        }

        // 1) 삼대장: 마지막 3웨이브에만, 한 마리씩. 마지막−2 → 1명, 마지막−1 → 2명, 마지막 → 3명.
        if (mMaxWaves > 0 && !mBossTemplateNames.empty()) {
            const Int32 Bosses{std::clamp(Wave - (mMaxWaves - 3), 0, std::min(3, static_cast<Int32>(mBossTemplateNames.size())))};
            Plan.mBosses = std::min(Bosses, Count);

            for (Int32 Boss{}; Boss < Plan.mBosses; ++Boss) {
                Plan.mNames.push_back(mBossTemplateNames[static_cast<size_t>(Boss)]);
            }
        }

        // 2) 나머지 자리: 중급 비율만큼을 약한 적 사이에 고르게 끼웁니다.
        const Int32 Rest{Count - Plan.mBosses};
        float MediumShare{};

        if (!mMediumTemplateNames.empty() && Wave >= mMediumStartWave) {
            MediumShare = std::min(mMediumShareMax, mMediumShareStart + mMediumShareGrowth * static_cast<float>(Wave - mMediumStartWave));
        }

        const Int32 Medium{std::clamp(static_cast<Int32>(std::lround(static_cast<float>(Rest) * MediumShare)), 0, Rest)};
        constexpr Int32 MaxSolPerWave{5};
        Int32 SolCount{};
        size_t MediumSkip{};

        for (Int32 Index{}; Index < Rest; ++Index) {
            // (i+1)×중급/나머지의 정수 부분이 i×중급/나머지보다 커질 때마다 중급을 한 마리 넣습니다. 예: 10자리 중급 3 → 4, 7, 10번째가 중급.
            const bool PlaceMedium{((Index + 1) * Medium) / Rest > (Index * Medium) / Rest};

            if (PlaceMedium) {
                Core::FString Chosen{mMediumTemplateNames[static_cast<size_t>(mMediumCursor + Plan.mMediumUsed + MediumSkip) % mMediumTemplateNames.size()]};

                if (Chosen == "Enemy Sol" && SolCount >= MaxSolPerWave) {
                    for (size_t Attempt{1}; Attempt < mMediumTemplateNames.size(); ++Attempt) {
                        const Core::FString& Candidate{mMediumTemplateNames[static_cast<size_t>(mMediumCursor + Plan.mMediumUsed + MediumSkip + Attempt) % mMediumTemplateNames.size()]};
                        if (Candidate != "Enemy Sol") {
                            MediumSkip += Attempt;
                            Chosen = Candidate;
                            break;
                        }
                    }
                }

                if (Chosen == "Enemy Sol") {
                    ++SolCount;
                }

                Plan.mNames.push_back(std::move(Chosen));
                ++Plan.mMediumUsed;
            } else {
                Plan.mNames.push_back(mWeakTemplateNames[static_cast<size_t>(mWeakCursor + Plan.mWeakUsed) % mWeakTemplateNames.size()]);
                ++Plan.mWeakUsed;
            }
        }

        return Plan;
    }

    Int32 TowerDefense::AWaveRunner::GetNextWaveGrowth(Int32 PotentialBounty) const {
        const float Affordable{static_cast<float>(PotentialBounty) / std::max(mAssumedUnitPrice, 1.0f)};
        return std::max(1, static_cast<Int32>(std::ceil(Affordable * mBountyPressure)));
    }

    Core::TArray<Int32> TowerDefense::AWaveRunner::PickWaveGates(Int32 Wave) const {
        const Int32 Total{std::max(static_cast<Int32>(mGates.size()), 1)};
        const Int32 Step{(Wave - 1) % 6};
        const Int32 Cycle{(Wave - 1) / 6};

        // 6웨이브 한 바퀴: {쓰는 곳 수, 첫 번째 지점 번호}. 쓰는 곳 수가 1이면 한 곳에 몰아서 한방에, 여럿이면 여러 길로 흩어져서 옵니다.
        Int32 Used{1};
        Int32 First{0};

        switch (Step) {
            case 0: Used = 1; First = 0; break;      // 주 입구에서 한방에
            case 1: Used = 2; First = 0; break;      // 두 곳으로 나눠서
            case 2: Used = 1; First = 1; break;      // 측면 한 곳에서 한방에
            case 3: Used = 3; First = 0; break;      // 세 곳으로 흩어서
            case 4: Used = 1; First = 2; break;      // 반대편 한 곳에서 한방에
            default: Used = Total; First = 0; break; // 모든 곳에서 동시에
        }

        Used = std::min(Used, Total);

        Core::TArray<Int32> Gates{};

        for (Int32 Offset{}; Offset < Used; ++Offset) {
            Gates.push_back((First + Offset + Cycle) % Total);
        }

        return Gates;
    }

    void TowerDefense::AWaveRunner::BuildGates() {
        mGates.clear();

        const TowerDefense::AWaveSpawner* Spawner{FindSpawner()};

        if (Spawner == nullptr) {
            return;
        }

        // 0번은 스포너 자리입니다. 예전 웨이브가 나오던 바로 그 입구입니다.
        mGates.push_back(Spawner->GetActorLocation());

        if (mFlowField == nullptr || mGateCount <= 1) {
            return;
        }

        // 나머지는 본진까지 경로가 긴(= 본진에서 먼) 트인 칸 중에서, 이미 고른 지점들과 가장 먼 칸을 하나씩 더합니다(가장 먼 점 뽑기).
        // 결정적이라 같은 맵에서는 늘 같은 입구가 나옵니다.
        std::vector<FVector> Cells{};
        mFlowField->CollectOpenCells(static_cast<std::uint16_t>(mFlowField->GetMaxDistance() / 2), GateClearance, Cells);

        while (static_cast<Int32>(mGates.size()) < mGateCount && !Cells.empty()) {
            float BestSeparation{-1.0f};
            size_t BestIndex{};

            for (size_t Index{}; Index < Cells.size(); ++Index) {
                float Nearest{std::numeric_limits<float>::max()};

                for (const FVector& Gate : mGates) {
                    const float DeltaX{Cells[Index].x - Gate.x};
                    const float DeltaY{Cells[Index].y - Gate.y};
                    Nearest = std::min(Nearest, DeltaX * DeltaX + DeltaY * DeltaY);
                }

                if (Nearest > BestSeparation) {
                    BestSeparation = Nearest;
                    BestIndex = Index;
                }
            }

            if (BestSeparation < MinGateSeparation * MinGateSeparation) {
                break;
            }

            mGates.push_back(Cells[BestIndex]);
        }

        for (size_t Index{}; Index < mGates.size(); ++Index) {
            UE_LOG(LogTemp, Log, "[Wave] gate {}: ({:.1f}, {:.1f})", Index, mGates[Index].x, mGates[Index].y);
        }
    }

}
