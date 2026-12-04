/**
 * @file FNavMeshMovementProvider.cpp
 * @brief NavMesh 이동 방식의 구현입니다. 유닛의 UPathFollowingComponent에 요청을 그대로 넘깁니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Units/FNavMeshMovementProvider.h"
#include "TowerDefense/Units/ATDUnit.h"
#include "Core/Log/Log.h"
#include "Engine/Component/UCapsuleComponent.h"
#include "Engine/Navigation/NavigationPath.h"
#include "Engine/Navigation/UNavigationSystem.h"
#include "Engine/UWorld.h"

namespace TowerDefense {

    TowerDefense::FNavMeshMovementProvider& TowerDefense::FNavMeshMovementProvider::Get() {
        static TowerDefense::FNavMeshMovementProvider Instance{};
        return Instance;
    }

    namespace {

        const char* GetPathStatusName(Engine::ENavigationPathStatus Status) {
            switch (Status) {
                case Engine::ENavigationPathStatus::NotBuilt: return "NavMesh not built";
                case Engine::ENavigationPathStatus::StartOutsideNavMesh: return "start outside NavMesh";
                case Engine::ENavigationPathStatus::GoalOutsideNavMesh: return "goal outside NavMesh";
                case Engine::ENavigationPathStatus::Unreachable: return "unreachable";
                case Engine::ENavigationPathStatus::Partial: return "partial path";
                case Engine::ENavigationPathStatus::Complete: return "complete";
                case Engine::ENavigationPathStatus::QueryLimitExceeded: return "query limit exceeded (path too long)";
                default: return "failed";
            }
        }

    }

    bool TowerDefense::FNavMeshMovementProvider::RequestMove(TowerDefense::ATDUnit& Unit, const FVector& Goal) {
        Engine::UPathFollowingComponent* PathFollowing{Unit.GetPathFollowing()};

        // NavMesh가 없거나 목표에 닿는 길이 없으면 엔진이 false를 돌려줍니다.
        if (PathFollowing == nullptr || PathFollowing->RequestMove(Unit, Goal)) {
            return PathFollowing != nullptr;
        }

        // 실패 이유를 남깁니다. 엔진은 bool만 돌려주므로 같은 길을 한 번 더 물어 상태를 얻습니다(실패할 때만 하므로 비용은 작습니다).
        const Engine::UWorld* World{Unit.GetWorld()};
        const auto* Navigation{World != nullptr ? World->GetSubsystem<Engine::UNavigationSystem>() : nullptr};
        const Engine::UCapsuleComponent* Capsule{Unit.GetCapsuleComponent()};

        if (Navigation != nullptr && Capsule != nullptr) {
            const FVector Feet{Unit.GetActorLocation() - FVector{0.0f, 0.0f, Capsule->GetScaledCapsuleHalfHeight().GetBase()}};
            const Engine::FNavigationPath Path{Navigation->FindPath(Feet, Goal)};
            UE_LOG(LogTemp, Warning, "[Path] {}: no path to ({:.1f}, {:.1f}, {:.1f}), {:.0f}m away: {}", Unit.GetName(), Goal.x, Goal.y, Goal.z,
                (Goal - Feet).Length(), GetPathStatusName(Path.mStatus));
        }

        return false;
    }

    Engine::EPathFollowingStatus TowerDefense::FNavMeshMovementProvider::Advance(TowerDefense::ATDUnit& Unit, float DeltaTime) {
        Engine::UPathFollowingComponent* PathFollowing{Unit.GetPathFollowing()};
        return PathFollowing != nullptr ? PathFollowing->Advance(Unit, DeltaTime) : Engine::EPathFollowingStatus::Blocked;
    }

    void TowerDefense::FNavMeshMovementProvider::Stop(TowerDefense::ATDUnit& Unit) {
        if (Engine::UPathFollowingComponent* PathFollowing{Unit.GetPathFollowing()}) {
            PathFollowing->CancelMove();
        }
    }

}
