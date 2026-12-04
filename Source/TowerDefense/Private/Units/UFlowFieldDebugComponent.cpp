/**
 * @file UFlowFieldDebugComponent.cpp
 * @brief 흐름장 화살표 그리기 컴포넌트의 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Units/UFlowFieldDebugComponent.h"
#include "TowerDefense/Units/FFlowField.h"
#include "Core/Math/FBox.h"
#include "Engine/FPrimitiveDrawInterface.h"
#include "PhysicsRuntime/CollisionTypes.h"

namespace TowerDefense {

    TowerDefense::UFlowFieldDebugComponent::UFlowFieldDebugComponent() {
        SetCollisionPreset(PhysicsRuntime::ECollisionPreset::NoCollision);
        SetGenerateOverlapEvents(false);
        SetHiddenInGame(false); // 게임 화면에서도 보이게 합니다. UArrowComponent는 true(에디터에서만)입니다.
        SetDrawOnlyIfSelected(false);
        SetShapeColor({0.2f, 0.9f, 1.0f, 0.8f});
    }

    TowerDefense::UFlowFieldDebugComponent::~UFlowFieldDebugComponent() = default;

    void TowerDefense::UFlowFieldDebugComponent::SetFlowField(const TowerDefense::FFlowField* Field) {
        mField = Field;
    }

    void TowerDefense::UFlowFieldDebugComponent::SetShowArrows(bool Show) {
        mShowArrows = Show;
    }

    FBox TowerDefense::UFlowFieldDebugComponent::CalcLocalBounds() const {
        // 선은 월드 좌표로 바로 그리므로 범위는 쓰지 않습니다. 0 크기면 문제가 될 수 있어 작은 상자를 줍니다.
        return FBox{FVector{-0.5f, -0.5f, -0.5f}, FVector{0.5f, 0.5f, 0.5f}};
    }

    void TowerDefense::UFlowFieldDebugComponent::DrawShape(Engine::FPrimitiveDrawInterface& DrawInterface, const FVector& Color, float Opacity) const {
        if (mField == nullptr || !mShowArrows) {
            return;
        }

        // 예: 칸 1m → 화살표 길이 0.6m, 날개 0.2m. 바닥에 묻히지 않게 0.05m 띄웁니다.
        const float Length{mField->GetCellSize() * 0.6f};
        const float Wing{Length * 0.35f};
        const FVector Lift{0.0f, 0.0f, 0.05f};

        for (Int32 Index{}; Index < mField->GetCellCount(); ++Index) {
            FVector Center{};
            FVector Direction{};

            if (!mField->GetArrow(Index, Center, Direction)) {
                continue;
            }

            // 칸 중심을 가운데로 두고 앞뒤로 반씩. 날개는 끝에서 뒤로 45° 벌립니다.
            // 예: 방향 (1,0,0) → 옆 (0,1,0), 날개 방향 (-1,±1,0)/√2.
            const FVector Side{-Direction.y, Direction.x, 0.0f};
            const FVector Tail{Center + Lift - Direction * (Length * 0.5f)};
            const FVector Tip{Center + Lift + Direction * (Length * 0.5f)};
            const FVector WingBack{(Direction * -1.0f + Side).Normalized() * Wing};
            const FVector WingBack2{(Direction * -1.0f - Side).Normalized() * Wing};

            DrawInterface.DrawLine(Tail, Tip, Color, true, 1.5f, Opacity);
            DrawInterface.DrawLine(Tip, Tip + WingBack, Color, true, 1.5f, Opacity);
            DrawInterface.DrawLine(Tip, Tip + WingBack2, Color, true, 1.5f, Opacity);
        }

        // 목표는 노란 X로 표시합니다.
        const FVector Goal{mField->GetGoal() + FVector{0.0f, 0.0f, 0.05f}};
        const float Half{mField->GetCellSize() * 0.4f};
        const FVector Yellow{1.0f, 0.85f, 0.1f};
        DrawInterface.DrawLine(Goal + FVector{-Half, -Half, 0.0f}, Goal + FVector{Half, Half, 0.0f}, Yellow, true, 3.0f, 1.0f);
        DrawInterface.DrawLine(Goal + FVector{-Half, Half, 0.0f}, Goal + FVector{Half, -Half, 0.0f}, Yellow, true, 3.0f, 1.0f);
    }

    void TowerDefense::UFlowFieldDebugComponent::UpdateBodySetup(PhysicsRuntime::FKAggregateGeom& Geometry) const {
        (void)Geometry;
    }

}
