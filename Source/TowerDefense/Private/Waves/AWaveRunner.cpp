/**
 * @file AWaveRunner.cpp
 * @brief 웨이브 러너의 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Waves/AWaveRunner.h"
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

namespace TowerDefense {

    TowerDefense::AWaveRunner::AWaveRunner() = default;

    TowerDefense::AWaveRunner::~AWaveRunner() = default;

    Core::TArray<Core::FString> AWaveRunner::GetPendingTemplates() const {
        Core::TArray<Core::FString> names;
        if (const auto* spawner = FindSpawner(); spawner && GetPendingWave()) {
            const int count = GetWaveCount();
            for (int i = 0; i < count; ++i) names.push_back(spawner->GetUpcomingTemplate(i));
        }
        return names;
    }

    void TowerDefense::AWaveRunner::Tick(float DeltaTime) {
        Engine::AActor::Tick(DeltaTime);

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

    Int32 TowerDefense::AWaveRunner::GetWaveCount() const {
        return std::max(mCount + mCountIncrease * (mWaveIndex - 1), 0);
    }

    Int32 TowerDefense::AWaveRunner::GetRemainingEnemies() const {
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

}
