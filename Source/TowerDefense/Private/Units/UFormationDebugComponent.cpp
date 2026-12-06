/**
 * @file UFormationDebugComponent.cpp
 * @brief 진형 디버그 선 컴포넌트의 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Units/UFormationDebugComponent.h"
#include "Core/Math/FBox.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/AActor.h"
#include "Engine/Component/UCapsuleComponent.h"
#include "Engine/FPrimitiveDrawInterface.h"
#include "PhysicsRuntime/CollisionTypes.h"

namespace TowerDefense {

    TowerDefense::UFormationDebugComponent::UFormationDebugComponent() {
        SetCollisionPreset(PhysicsRuntime::ECollisionPreset::NoCollision);
        SetGenerateOverlapEvents(false);
        SetHiddenInGame(false);
        SetDrawOnlyIfSelected(false);
    }

    TowerDefense::UFormationDebugComponent::~UFormationDebugComponent() = default;

    bool TowerDefense::UFormationDebugComponent::SetBeforeSlot(const FVector& Slot) {
        mBeforeSlot = Slot;
        mAfterSlot = Slot;
        mStart = GetOwner() != nullptr ? GetOwner()->GetActorLocation() : Slot;
        if (const auto* Capsule{GetOwner() ? CoreUObject::Cast<Engine::UCapsuleComponent>(GetOwner()->GetRootComponent()) : nullptr}) {
            mStart.z -= Capsule->GetScaledCapsuleHalfHeight().GetBase();
        }
        mHasLines = true;
        return true;
    }

    bool TowerDefense::UFormationDebugComponent::SetAfterSlot(const FVector& Slot) {
        mAfterSlot = Slot;
        return true;
    }

    bool TowerDefense::UFormationDebugComponent::SetClearLines(bool Clear) {
        if (Clear) {
            mHasLines = false;
        }
        return true;
    }

    FBox TowerDefense::UFormationDebugComponent::CalcLocalBounds() const {
        return FBox{FVector{-0.5f, -0.5f, -0.5f}, FVector{0.5f, 0.5f, 0.5f}};
    }

    void TowerDefense::UFormationDebugComponent::DrawShape(Engine::FPrimitiveDrawInterface& DrawInterface, const FVector& Color, float Opacity) const {
        (void)Color;
        (void)Opacity;

        if (!mHasLines || !mShowLines) {
            return;
        }

        const FVector Lift{0.0f, 0.0f, 0.08f};
        const FVector Red{1.0f, 0.25f, 0.2f};
        const FVector Green{0.2f, 1.0f, 0.35f};

        // 자리 표시: 작은 X. 예: 반 길이 0.2m.
        auto DrawCross = [&DrawInterface, &Lift](const FVector& Point, const FVector& CrossColor) {
            constexpr float Half{0.2f};
            DrawInterface.DrawLine(Point + Lift + FVector{-Half, -Half, 0.0f}, Point + Lift + FVector{Half, Half, 0.0f}, CrossColor, true, 2.0f, 1.0f);
            DrawInterface.DrawLine(Point + Lift + FVector{-Half, Half, 0.0f}, Point + Lift + FVector{Half, -Half, 0.0f}, CrossColor, true, 2.0f, 1.0f);
        };

        FVector Moved{mAfterSlot - mBeforeSlot};
        Moved.z = 0.0f;

        // 교환으로 자리가 바뀐 유닛만 빨간 선(교환 전 경로)을 같이 그립니다.
        if (Moved.LengthSquared() > 0.0001f) {
            DrawInterface.DrawLine(mStart + Lift, mBeforeSlot + Lift, Red, true, 1.0f, 0.55f);
            DrawCross(mBeforeSlot, Red);
        }

        DrawInterface.DrawLine(mStart + Lift, mAfterSlot + Lift, Green, true, 1.5f, 0.9f);
        DrawCross(mAfterSlot, Green);
    }

    void TowerDefense::UFormationDebugComponent::UpdateBodySetup(PhysicsRuntime::FKAggregateGeom& Geometry) const {
        (void)Geometry;
    }

}
