/**
 * @file UAvoidanceDebugComponent.cpp
 * @brief RVO 회피 디버그 선 컴포넌트의 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Units/UAvoidanceDebugComponent.h"
#include "Core/Math/FBox.h"
#include "Engine/AActor.h"
#include "Engine/FPrimitiveDrawInterface.h"
#include "PhysicsRuntime/CollisionTypes.h"

namespace TowerDefense {

    TowerDefense::UAvoidanceDebugComponent::UAvoidanceDebugComponent() {
        SetCollisionPreset(PhysicsRuntime::ECollisionPreset::NoCollision);
        SetGenerateOverlapEvents(false);
        SetHiddenInGame(false);
        SetDrawOnlyIfSelected(false);
    }

    TowerDefense::UAvoidanceDebugComponent::~UAvoidanceDebugComponent() = default;

    void TowerDefense::UAvoidanceDebugComponent::SetAvoiding(const FVector& Desired, const FVector& Chosen, const FVector& HitLocation, bool HasHit) {
        mDesired = Desired;
        mChosen = Chosen;
        mHitLocation = HitLocation;
        mHasHit = HasHit;
        mAvoiding = true;
    }

    void TowerDefense::UAvoidanceDebugComponent::ClearAvoiding() {
        mAvoiding = false;
    }

    FBox TowerDefense::UAvoidanceDebugComponent::CalcLocalBounds() const {
        return FBox{FVector{-2.0f, -2.0f, -1.0f}, FVector{2.0f, 2.0f, 1.0f}};
    }

    void TowerDefense::UAvoidanceDebugComponent::DrawShape(Engine::FPrimitiveDrawInterface& DrawInterface, const FVector& Color, float Opacity) const {
        (void)Color;
        (void)Opacity;

        if (!mAvoiding || !mShowLines || GetOwner() == nullptr) {
            return;
        }

        // 유닛 중심에서 그립니다. 바닥(발)에 그리면 메시에 가려서 허리 높이쯤인 중심이 잘 보입니다.
        const FVector Start{GetOwner()->GetActorLocation()};
        constexpr float Length{1.5f}; // 선 길이(m). 예: 걷는 속도 6m/s × 0.25초 정도.

        // 바닥이 연두색이고 유닛 몸이 노란색이라, 그 둘과 대비되는 검정·파랑·자홍을 씁니다.
        const FVector Black{0.05f, 0.05f, 0.05f};
        const FVector Blue{0.15f, 0.45f, 1.0f};
        const FVector Magenta{1.0f, 0.15f, 0.85f};

        DrawInterface.DrawLine(Start, Start + mDesired * Length, Black, false, 1.5f, 0.8f);
        DrawInterface.DrawLine(Start, Start + mChosen * Length, Blue, false, 2.0f, 1.0f);

        if (mHasHit) {
            FVector HitPoint{mHitLocation};
            HitPoint.z = Start.z;
            DrawInterface.DrawLine(Start, HitPoint, Magenta, false, 1.5f, 0.85f);

            // 상대 위치에 X 표시. 상대가 가까우면(0.7m) 선이 몸에 가려지므로 끝점을 따로 보여 줍니다.
            constexpr float Half{0.25f};
            DrawInterface.DrawLine(HitPoint + FVector{-Half, -Half, 0.0f}, HitPoint + FVector{Half, Half, 0.0f}, Magenta, false, 2.5f, 1.0f);
            DrawInterface.DrawLine(HitPoint + FVector{-Half, Half, 0.0f}, HitPoint + FVector{Half, -Half, 0.0f}, Magenta, false, 2.5f, 1.0f);
        }
    }

    void TowerDefense::UAvoidanceDebugComponent::UpdateBodySetup(PhysicsRuntime::FKAggregateGeom& Geometry) const {
        (void)Geometry;
    }

}
