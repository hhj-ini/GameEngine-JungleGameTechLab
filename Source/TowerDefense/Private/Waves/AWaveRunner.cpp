/**
 * @file AWaveRunner.cpp
 * @brief 웨이브 러너의 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Waves/AWaveRunner.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Units/ATDUnit.h"
#include "TowerDefense/Units/FFlowField.h"
#include "TowerDefense/Waves/AWaveSpawner.h"
#include "Core/Log/Log.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/ULevel.h"
#include "Engine/UWorld.h"

namespace TowerDefense {

    TowerDefense::AWaveRunner::AWaveRunner() = default;

    TowerDefense::AWaveRunner::~AWaveRunner() = default;

    void TowerDefense::AWaveRunner::Tick(float DeltaTime) {
        Engine::AActor::Tick(DeltaTime);

        if (mFinished) {
            return;
        }

        mElapsed += DeltaTime;

        // 1) 시작 대기: 예) StartDelay 3초 → 3초가 지나면 웨이브 시작 알림(A의 UI가 "Wave 1"을 띄움).
        if (!mStarted) {
            if (mElapsed < mStartDelay) {
                return;
            }

            mStarted = true;
            mNextSpawnTime = mElapsed;
            UE_LOG(LogTemp, Log, "[Wave] wave {} started", mWaveIndex);

            // M7 확인용: 흐름장 격자(1단계) → 거리장(2단계) → 방향장(3단계)을 만들고 화살표 그림을 로그로 남깁니다. (4단계에서 이 자리를 적 이동에 씁니다)
            const Engine::UWorld* World{GetWorld()};
            TowerDefense::AWaveSpawner* GoalSpawner{FindSpawner()};
            FVector Goal{};

            if (World != nullptr && GoalSpawner != nullptr && GoalSpawner->FindGoalLocation(Goal)) {
                TowerDefense::FFlowField Field;

                if (Field.BuildGrid(*World, 1.0f) && Field.BuildDistance(Goal) && Field.BuildDirection()) {
                    UE_LOG(LogTemp, Log, "[Flow] walkable {}/{} cells, goal ({:.1f}, {:.1f}){}", Field.CountWalkable(), Field.GetWidth() * Field.GetHeight(),
                        Goal.x, Goal.y, Field.DirectionToText());
                } else {
                    UE_LOG(LogTemp, Warning, "[Flow] build failed (no NavMesh bounds?)");
                }
            }

            if (TowerDefense::ATDGameMode* GameMode{TowerDefense::ATDGameMode::Get(this)}) {
                GameMode->NotifyWaveStarted(mWaveIndex);
            }
        }

        // 2) 내보내기: 예) Count 5, Interval 1초 → 3, 4, 5, 6, 7초에 한 마리씩.
        if (mSpawned < mCount && mElapsed >= mNextSpawnTime) {
            if (TowerDefense::AWaveSpawner* Spawner{FindSpawner()}) {
                if (TowerDefense::ATDUnit* Unit{Spawner->SpawnUnit()}) {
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
        if (mSpawned >= mCount && AreAllSpawnedDead()) {
            mFinished = true;
            UE_LOG(LogTemp, Log, "[Wave] wave {} ended", mWaveIndex);

            if (TowerDefense::ATDGameMode* GameMode{TowerDefense::ATDGameMode::Get(this)}) {
                GameMode->NotifyWaveEnded(mWaveIndex);
            }
        }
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

    bool TowerDefense::AWaveRunner::AreAllSpawnedDead() const {
        for (const CoreUObject::TObjectRef<TowerDefense::ATDUnit>& Handle : mUnits) {
            const TowerDefense::ATDUnit* Unit{Handle.Get()};

            if (Unit != nullptr && !Unit->IsPendingDestroy() && Unit->GetState() != TowerDefense::EUnitState::Dead) {
                return false;
            }
        }

        return true;
    }

}
