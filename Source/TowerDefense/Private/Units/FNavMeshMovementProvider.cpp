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

        if (Navigation == nullptr || Capsule == nullptr) {
            return false;
        }

        const float HalfHeight{Capsule->GetScaledCapsuleHalfHeight().GetBase()};
        FVector Feet{Unit.GetActorLocation() - FVector{0.0f, 0.0f, HalfHeight}};
        FVector AdjustedGoal{Goal};
        Engine::FNavigationPath Path{Navigation->FindPath(Feet, AdjustedGoal)};

        // 엔진 경로 탐색은 가로 0.7m 안의 NavMesh만 찾습니다. 그보다 멀면 더 넓게 찾아 가장 가까운 NavMesh 위 점으로 바꿉니다.
        // 언리얼도 이동 요청 전에 ProjectPointToNavigation으로 목표를 NavMesh 위로 옮깁니다.
        constexpr float FallbackHorizontal{5.0f};
        constexpr float FallbackVertical{3.0f};
        FVector Projected{};
        bool Adjusted{};

        // 유닛이 밀려서 NavMesh 밖(예: 충돌 없는 바위 속)에 있으면 경로를 못 찾고 멈춰 버립니다.
        // 단순화: 언리얼처럼 NavMesh로 걸어 돌아오지 않고, 가장 가까운 NavMesh 위 점(최대 5m)으로 옮긴 뒤 다시 찾습니다.
        if (Path.mStatus == Engine::ENavigationPathStatus::StartOutsideNavMesh && Navigation->ProjectPointToNavigation(Feet, FallbackHorizontal, FallbackVertical, Projected)) {
            UE_LOG(LogTemp, Verbose, "[Path] {}: start off NavMesh, moved {:.1f}m back onto it", Unit.GetName(), (Projected - Feet).Length());
            Unit.SetActorLocation(Projected + FVector{0.0f, 0.0f, HalfHeight});
            Feet = Projected;
            Path = Navigation->FindPath(Feet, AdjustedGoal);
            Adjusted = true;
        }

        // 우클릭한 곳이 NavMesh 밖이면 그 근처 NavMesh 위 점까지 갑니다.
        if (Path.mStatus == Engine::ENavigationPathStatus::GoalOutsideNavMesh && Navigation->ProjectPointToNavigation(Goal, FallbackHorizontal, FallbackVertical, Projected)) {
            AdjustedGoal = Projected;
            Adjusted = true;
            Path = Navigation->FindPath(Feet, AdjustedGoal);
        }

        // 목표까지 끝까지 이어지지 않는 길(부분 경로)이면 갈 수 있는 끝점까지 갑니다. 엔진 길 따라가기는 완전한 길만 받으므로 끝점을 새 목표로 줍니다.
        // 언리얼 AI MoveTo도 bAllowPartialPath가 기본 true라 같은 동작입니다. 예: 본진 박스 지붕 위로 잡힌 목표 -> 본진 앞까지 이동.
        if (Path.mStatus == Engine::ENavigationPathStatus::Partial && !Path.mPoints.empty()) {
            AdjustedGoal = Path.mPoints.back();
            Adjusted = true;
            UE_LOG(LogTemp, Verbose, "[Path] {}: partial path, going to its end ({:.1f}, {:.1f}), {:.1f}m short of the goal", Unit.GetName(), AdjustedGoal.x, AdjustedGoal.y,
                (Goal - AdjustedGoal).Length());
        }

        if (Adjusted && PathFollowing->RequestMove(Unit, AdjustedGoal)) {
            return true;
        }

        UE_LOG(LogTemp, Warning, "[Path] {}: no path to ({:.1f}, {:.1f}, {:.1f}), {:.0f}m away: {}", Unit.GetName(), Goal.x, Goal.y, Goal.z,
            (Goal - Feet).Length(), GetPathStatusName(Navigation->FindPath(Feet, AdjustedGoal).mStatus));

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
