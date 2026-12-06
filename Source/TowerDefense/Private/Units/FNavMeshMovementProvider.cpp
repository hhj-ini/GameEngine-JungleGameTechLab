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

    bool TowerDefense::FNavMeshMovementProvider::TryUseRequestBudget(const TowerDefense::ATDUnit& Unit) {
        const Engine::UWorld* World{Unit.GetWorld()};
        const float Now{World != nullptr ? World->GetTimeSeconds() : 0.0f};

        // 같은 프레임의 유닛 Tick은 월드 시간이 같으므로, 시간이 바뀌면 새 프레임입니다.
        if (Now != mBudgetTime) {
            mBudgetTime = Now;
            mRequestsThisFrame = 0;
        }

        if (mRequestsThisFrame >= MaxRequestsPerFrame) {
            return false;
        }

        ++mRequestsThisFrame;

        return true;
    }

    bool TowerDefense::FNavMeshMovementProvider::RequestMove(TowerDefense::ATDUnit& Unit, const FVector& Goal) {
        Engine::UPathFollowingComponent* PathFollowing{Unit.GetPathFollowing()};

        if (PathFollowing == nullptr) {
            return false;
        }

        // 상한을 넘으면 이번 프레임은 성공한 것으로 답하고, 길은 이 유닛의 다음 Advance들에서 상한이 남을 때 구합니다.
        // 그동안 이미 길이 있던 유닛(쫓는 중 목표가 움직인 경우)은 옛 길을 계속 따라가고, 길이 없던 유닛은 제자리에 섭니다.
        if (!TryUseRequestBudget(Unit)) {
            mPending[&Unit] = Goal;

            return true;
        }

        if (!mPending.empty()) {
            mPending.erase(&Unit);
        }

        return RequestMoveNow(Unit, Goal);
    }

    bool TowerDefense::FNavMeshMovementProvider::RequestMoveNow(TowerDefense::ATDUnit& Unit, const FVector& Goal) {
        Engine::UPathFollowingComponent* PathFollowing{Unit.GetPathFollowing()};

        // NavMesh가 없거나 목표에 닿는 길이 없으면 엔진이 false를 돌려줍니다.
        if (PathFollowing == nullptr) {
            return false;
        }
        if (PathFollowing->RequestMove(Unit, Goal)) {
            mPartialMoves.erase(&Unit);
            return true;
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
            if (Path.mStatus == Engine::ENavigationPathStatus::Partial) {
                mPartialMoves.insert(&Unit);
            } else {
                mPartialMoves.erase(&Unit);
            }
            return true;
        }

        UE_LOG(LogTemp, Warning, "[Path] {}: no path to ({:.1f}, {:.1f}, {:.1f}), {:.0f}m away: {}", Unit.GetName(), Goal.x, Goal.y, Goal.z,
            (Goal - Feet).Length(), GetPathStatusName(Path.mStatus));

        return false;
    }

    Engine::EPathFollowingStatus TowerDefense::FNavMeshMovementProvider::Advance(TowerDefense::ATDUnit& Unit, float DeltaTime) {
        // 미뤄 둔 요청이 있으면 이번 프레임 상한이 남았을 때 길을 구합니다. 남지 않았으면 옛 길로 한 걸음 더 가면서 계속 기다립니다(이동 중으로 답합니다).
        if (!mPending.empty()) {
            const auto Found{mPending.find(&Unit)};

            if (Found != mPending.end()) {
                if (!TryUseRequestBudget(Unit)) {
                    if (Engine::UPathFollowingComponent* Waiting{Unit.GetPathFollowing()}) {
                        Waiting->Advance(Unit, DeltaTime);
                    }

                    return Engine::EPathFollowingStatus::Moving;
                }

                const FVector Goal{Found->second};
                mPending.erase(Found);

                if (!RequestMoveNow(Unit, Goal)) {
                    Stop(Unit);
                    return Engine::EPathFollowingStatus::Blocked;
                }
            }
        }

        Engine::UPathFollowingComponent* PathFollowing{Unit.GetPathFollowing()};
        const auto Status{PathFollowing != nullptr ? PathFollowing->Advance(Unit, DeltaTime) : Engine::EPathFollowingStatus::Blocked};
        if (Status != Engine::EPathFollowingStatus::Moving) {
            const bool Partial{mPartialMoves.erase(&Unit) > 0};
            if (Partial && Status == Engine::EPathFollowingStatus::Arrived) {
                return Engine::EPathFollowingStatus::PartialArrival;
            }
        }
        return Status;
    }

    void TowerDefense::FNavMeshMovementProvider::Stop(TowerDefense::ATDUnit& Unit) {
        mPartialMoves.erase(&Unit);
        if (!mPending.empty()) {
            mPending.erase(&Unit);
        }

        if (Engine::UPathFollowingComponent* PathFollowing{Unit.GetPathFollowing()}) {
            PathFollowing->CancelMove();
        }
    }

}
