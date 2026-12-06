/**
 * @file FFlyingMovementProvider.cpp
 * @brief 공중 유닛 이동 방식의 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Units/FFlyingMovementProvider.h"
#include "TowerDefense/Units/ATDUnit.h"
#include "Core/Math/FQuat.h"
#include "Core/Math/FRotator.h"
#include "Engine/Component/UCharacterMovementComponent.h"

#include <algorithm>
#include <cmath>

namespace TowerDefense {

    TowerDefense::FFlyingMovementProvider& TowerDefense::FFlyingMovementProvider::Get() {
        static TowerDefense::FFlyingMovementProvider Instance{};
        return Instance;
    }

    bool TowerDefense::FFlyingMovementProvider::RequestMove(TowerDefense::ATDUnit& Unit, const FVector& Goal) {
        // 날 때는 갈 수 없는 곳이 없으므로 요청은 늘 성공입니다.
        mGoals[&Unit] = Goal;

        return true;
    }

    Engine::EPathFollowingStatus TowerDefense::FFlyingMovementProvider::Advance(TowerDefense::ATDUnit& Unit, float DeltaTime) {
        const auto Found{mGoals.find(&Unit)};

        if (Found == mGoals.end()) {
            return Engine::EPathFollowingStatus::Arrived;
        }

        const Engine::UCharacterMovementComponent* Movement{Unit.GetCharacterMovement()};
        const FVector Location{Unit.GetActorLocation()};
        FVector ToGoal{Found->second - Location};
        ToGoal.z = 0.0f;
        const float Distance{ToGoal.Length()};

        if (Distance <= ArriveDistance || Movement == nullptr) {
            mGoals.erase(Found);

            return Engine::EPathFollowingStatus::Arrived;
        }

        const FVector Direction{ToGoal / Distance};

        // 목표 쪽으로 최대 회전 속도로 돕니다. 돌기 전에도 곧장 가면 옆걸음처럼 보이므로 방향이 크게 다르면 속도를 줄입니다.
        FTransform Transform{Unit.GetActorTransform()};
        const float CurrentYaw{Transform.mRotation.Rotator().yaw};
        const float DeltaYaw{std::fmod(Direction.Rotation().yaw - CurrentYaw + 540.0f, 360.0f) - 180.0f};
        const float RotationRate{Movement->GetRotationRateYaw()};
        const float MaxTurn{RotationRate > 0.0f ? RotationRate * DeltaTime : 360.0f};
        const float Turn{std::clamp(DeltaYaw, -MaxTurn, MaxTurn)};
        Transform.mRotation = FQuat{FRotator{0.0f, CurrentYaw + Turn, 0.0f}};

        const float Facing{std::max(0.0f, std::cos((DeltaYaw - Turn) * 3.14159265f / 180.0f))};
        const float Step{std::min(Movement->GetMaxWalkSpeed() * DeltaTime * std::max(Facing, 0.25f), Distance)};
        Transform.mLocation = Location + Direction * Step;
        Unit.SetActorTransform(Transform);

        return Engine::EPathFollowingStatus::Moving;
    }

    void TowerDefense::FFlyingMovementProvider::Stop(TowerDefense::ATDUnit& Unit) {
        mGoals.erase(&Unit);
    }

}
