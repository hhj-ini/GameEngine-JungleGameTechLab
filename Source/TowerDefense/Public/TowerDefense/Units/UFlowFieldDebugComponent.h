/**
 * @file UFlowFieldDebugComponent.h
 * @brief 흐름장 화살표를 게임 화면 바닥에 선으로 그리는 컴포넌트입니다. M7 5단계입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "Engine/Component/UShapeComponent.h"
#include "UFlowFieldDebugComponent.generated.h"

namespace TowerDefense {

    class FFlowField;

    /**
     * @brief 흐름장 화살표 그리기 컴포넌트입니다. (소유: B)
     * @details 엔진 UArrowComponent와 같은 방식입니다. 모양 컴포넌트(UShapeComponent)는 게임 화면이 매 프레임 DrawShape를 불러 주므로,
     *          여기서 칸마다 화살표 선 3개(몸통 1 + 날개 2)를 넣습니다. 충돌은 없고 선만 그립니다.
     *          웨이브 러너가 흐름장을 만든 뒤 자기에게 붙입니다.
     */
    UCLASS()
    class UFlowFieldDebugComponent : public Engine::UShapeComponent {
        GENERATED_BODY()

    public:
        UFlowFieldDebugComponent();
        ~UFlowFieldDebugComponent() override;

        /**
         * @brief 그릴 흐름장을 정합니다. 흐름장은 이 컴포넌트보다 오래 살아야 합니다. nullptr이면 아무것도 그리지 않습니다.
         */
        void SetFlowField(const TowerDefense::FFlowField* Field);

        /**
         * @brief 화살표를 보일지 정합니다. Lua(FlowFieldDebug.lua)는 V 키로 ShowArrows 값을 바로 뒤집습니다.
         */
        void SetShowArrows(bool Show);

        FBox CalcLocalBounds() const override;

    protected:
        void DrawShape(Engine::FPrimitiveDrawInterface& DrawInterface, const FVector& Color, float Opacity) const override;
        void UpdateBodySetup(PhysicsRuntime::FKAggregateGeom& Geometry) const override;

    private:
        const TowerDefense::FFlowField* mField{};

        /**
         * @brief 화살표를 그릴지 여부입니다. 꺼도 흐름장과 적 이동은 그대로입니다.
         */
        UPROPERTY(Edit, Category = "Flow", Meta = (LuaReadable = "true", LuaWritable = "true"))
        bool mShowArrows{false}; // 기본 꺼짐: V 키로 켭니다.
    };

}
