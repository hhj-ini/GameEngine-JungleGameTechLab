/**
 * @file AWaveSpawner.cpp
 * @brief 적 스폰 지점의 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Waves/AWaveSpawner.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Combat/CombatLibrary.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Units/ATDUnit.h"
#include "Core/Log/Log.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/Component/UCapsuleComponent.h"
#include "Engine/Component/USkeletalMeshComponent.h"
#include "Engine/ULevel.h"
#include "Engine/UWorld.h"

#include <algorithm>

namespace TowerDefense {

    TowerDefense::AWaveSpawner::AWaveSpawner() = default;

    TowerDefense::AWaveSpawner::~AWaveSpawner() = default;

    const Core::FString& AWaveSpawner::GetUpcomingTemplate(size_t Offset) const {
        const size_t initialCount{mAlternateTemplateName.empty() ? 1u : 2u};
        const size_t slot{(mSpawnedCount + Offset) % (initialCount + mFollowingTemplateNames.size())};
        return slot >= initialCount ? mFollowingTemplateNames[slot - initialCount]
            : (slot == 0 ? mTemplateName : mAlternateTemplateName);
    }

    TowerDefense::ATDUnit* TowerDefense::AWaveSpawner::SpawnUnit(TowerDefense::IMovementProvider* Provider, const FVector* FootLocation) {
        Engine::UWorld* World{GetWorld()};
        const auto& templateName = GetUpcomingTemplate(0);
        const TowerDefense::ATDUnit* Template{FindTemplate(templateName)};

        if (World == nullptr || Template == nullptr) {
            UE_LOG(LogTemp, Warning, "[Wave] {}: template '{}' not found", GetName(), templateName);
            return nullptr;
        }

        // 1) 빈 유닛을 만듭니다. 언리얼 SpawnActorDeferred처럼 BeginPlay는 FinishSpawning까지 미룹니다.
        auto* Unit{CoreUObject::Cast<TowerDefense::ATDUnit>(World->SpawnActorDeferred(Template->GetClass()))};

        if (Unit == nullptr) {
            return nullptr;
        }

        // 2) 스포너 위치에 세웁니다. 예: 간격 1m면 가운데 → 왼쪽 → 오른쪽 → 가운데... 순서로 x를 0, -1, +1만큼 비킵니다.
        constexpr float Slots[]{0.0f, -1.0f, 1.0f};
        FTransform Transform{Unit->GetActorTransform()};

        if (FootLocation != nullptr) {
            // 발 위치가 주어졌으면 캡슐 반높이만큼 올려 세웁니다. 템플릿과 같은 캡슐이라 바닥에 파묻히지 않습니다.
            const Engine::UCapsuleComponent* TemplateCapsule{Template->GetCapsuleComponent()};
            const float HalfHeight{TemplateCapsule != nullptr ? TemplateCapsule->GetScaledCapsuleHalfHeight().GetBase() : 0.9f};
            Transform.mLocation = *FootLocation + FVector{0.0f, 0.0f, HalfHeight + 0.05f};
        } else {
            Transform.mLocation = GetActorLocation() + FVector{Slots[mSpawnedCount % 3] * mSpawnSpread, 0.0f, 0.0f};
        }

        Transform.mRotation = GetActorTransform().mRotation;
        Unit->SetActorTransform(Transform);
        ++mSpawnedCount;

        // 3) 템플릿의 메시·애니·체력·공격 값을 본뜹니다.
        Unit->CopySpawnSettingsFrom(*Template);

        // 4) 값이 다 찼으니 스폰을 마칩니다. 여기서 유닛·체력·공격의 BeginPlay가 올바른 값으로 한 번만 돕니다.
        Unit->FinishSpawning();

        const auto* health = Combat::FindHealth(Unit);
        if (health && health->GetTeam() == ETeam::Enemy) {
            Core::FString name = templateName == mTemplateName ? mFighterDisplayName : templateName;
            if (name.empty()) name = templateName == "EnemyTemplate" ? "적 보병" : templateName;
            Unit->SetFighterName(name);
            if (auto* mode = ATDGameMode::Get(this)) {
                mode->GetOnEnemySummoned().Broadcast(templateName, name);
            }
        }

        // 5) 이동 방식을 정하고 아군 본진 앞으로 진군시킵니다. 명령보다 먼저 바꿔야 진군 요청이 그 방식으로 갑니다.
        if (Provider != nullptr) {
            Unit->SetMovementProvider(Provider);
        }

        // AttackMove로 진군합니다. 가는 길에 6m 안의 아군·타워·본진을 만나면 싸우고, 이기면 다시 본진 쪽으로 걷습니다.
        FVector Goal{};

        if (FindMarchGoal(*Unit, Goal)) {
            TowerDefense::FUnitCommand Command{};
            Command.Type = TowerDefense::ECommandType::AttackMove;
            Command.Location = Goal;
            Unit->HandleCommand(Command);
        } else {
            UE_LOG(LogTemp, Warning, "[Wave] {}: goal actor '{}' not found", GetName(), mGoalActorName);
        }

        UE_LOG(LogTemp, Log, "[Wave] {}: spawned {}", GetName(), Unit->GetName());
        return Unit;
    }

    TowerDefense::ATDUnit* TowerDefense::AWaveSpawner::FindTemplate(const Core::FString& Name) const {
        if (GetWorld() == nullptr || GetWorld()->GetPersistentLevel() == nullptr) {
            return nullptr;
        }

        for (const auto& Actor : GetWorld()->GetPersistentLevel()->GetActors()) {
            auto* Unit{CoreUObject::Cast<TowerDefense::ATDUnit>(Actor.get())};

            if (Unit != nullptr && Unit->IsSpawnTemplate() && Unit->GetName() == Name) {
                return Unit;
            }
        }

        return nullptr;
    }

    bool TowerDefense::AWaveSpawner::FindMarchGoal(const TowerDefense::ATDUnit& Unit, FVector& OutGoal) const {
        if (!FindGoalLocation(OutGoal)) {
            return false;
        }

        // NavMesh는 요청 지점 위아래 0.45m 안의 바닥만 찾으므로 목표를 발 높이로 내립니다.
        // 높이는 유닛이 아니라 이 스포너 자리 기준입니다. 다른 지대의 스폰 지점에서 나온 유닛의 높이로 내리면 본진 앞 바닥에서 벗어납니다.
        const Engine::UCapsuleComponent* Capsule{Unit.GetCapsuleComponent()};
        OutGoal.z = GetActorLocation().z - (Capsule != nullptr ? Capsule->GetScaledCapsuleHalfHeight().GetBase() : 0.0f);
        return true;
    }

    bool TowerDefense::AWaveSpawner::FindGoalLocation(FVector& OutGoal) const {
        if (GetWorld() == nullptr || GetWorld()->GetPersistentLevel() == nullptr) {
            return false;
        }

        for (const auto& Actor : GetWorld()->GetPersistentLevel()->GetActors()) {
            if (Actor == nullptr || Actor->GetName() != mGoalActorName) {
                continue;
            }

            // 예: 본진 (0,-15), 스포너 (0,13), 거리 3m → 방향 (0,+1) → 목표 (0,-12).
            FVector Direction{GetActorLocation() - Actor->GetActorLocation()};
            Direction.z = 0.0f;

            if (Direction.LengthSquared() < 0.0001f) {
                return false;
            }

            OutGoal = Actor->GetActorLocation() + Direction.Normalized() * mGoalStandOff;
            return true;
        }

        return false;
    }

    bool TowerDefense::AWaveSpawner::FindGoalArea(FBox& OutArea) const {
        if (GetWorld() == nullptr || GetWorld()->GetPersistentLevel() == nullptr) {
            return false;
        }

        for (const auto& Actor : GetWorld()->GetPersistentLevel()->GetActors()) {
            if (Actor == nullptr || Actor->GetName() != mGoalActorName) {
                continue;
            }

            bool Found{};

            for (const auto& Component : Actor->GetComponents()) {
                const auto* Primitive{CoreUObject::Cast<Engine::UPrimitiveComponent>(Component.get())};

                // 스켈레탈 메시는 애니메이션 범위라 실제 크기보다 커서 뺍니다(ATDUnit의 GetTargetRadius와 같은 규칙).
                if (Primitive == nullptr || CoreUObject::Cast<Engine::USkeletalMeshComponent>(Primitive) != nullptr) {
                    continue;
                }

                const FBox Bounds{Primitive->GetWorldBounds()};

                if (!Found) {
                    OutArea = Bounds;
                    Found = true;
                } else {
                    OutArea.mMinimum = FVector{std::min(OutArea.mMinimum.x, Bounds.mMinimum.x), std::min(OutArea.mMinimum.y, Bounds.mMinimum.y),
                        std::min(OutArea.mMinimum.z, Bounds.mMinimum.z)};
                    OutArea.mMaximum = FVector{std::max(OutArea.mMaximum.x, Bounds.mMaximum.x), std::max(OutArea.mMaximum.y, Bounds.mMaximum.y),
                        std::max(OutArea.mMaximum.z, Bounds.mMaximum.z)};
                }
            }

            return Found;
        }

        return false;
    }

}
