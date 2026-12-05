/**
 * @file UFormationDebugComponent.h
 * @brief 진형 자리 배정의 교환 전·후 경로를 바닥에 선으로 그리는 디버그 컴포넌트입니다. M6 2단계 확인용입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "Engine/Component/UShapeComponent.h"
#include "UFormationDebugComponent.generated.h"

namespace TowerDefense {

    /**
     * @brief 진형 디버그 선입니다. (소유: B)
     * @details ATDUnit이 스스로 붙입니다. 진형 명령을 내릴 때 Lua(BattlefieldOrders.lua)가 이 유닛의
     *          교환 전 자리(BeforeSlot)와 교환 후 자리(AfterSlot)를 넣으면, 명령 순간의 유닛 위치에서 두 자리로 선을 그립니다.
     *          빨강 = 교환 전(선택 순서대로 준 자리), 초록 = 교환 후(실제로 가는 자리). 같으면 초록만 보입니다.
     *          그리기 방식은 UFlowFieldDebugComponent와 같습니다(모양 컴포넌트의 DrawShape). 이동에는 영향이 없습니다.
     */
    UCLASS()
    class UFormationDebugComponent : public Engine::UShapeComponent {
        GENERATED_BODY()

    public:
        UFormationDebugComponent();
        ~UFormationDebugComponent() override;

        /**
         * @brief 교환 전 자리를 넣습니다. 이때 유닛 위치를 선의 시작점으로 기억합니다. Lua가 AfterSlot보다 먼저 넣습니다.
         */
        bool SetBeforeSlot(const FVector& Slot);

        /**
         * @brief 교환 후 자리(실제 목적지)를 넣습니다.
         */
        bool SetAfterSlot(const FVector& Slot);

        /**
         * @brief 선을 지웁니다. 한 명만 옮기는 명령처럼 진형이 없을 때 씁니다.
         */
        bool SetClearLines(bool Clear);

        FBox CalcLocalBounds() const override;

    protected:
        void DrawShape(Engine::FPrimitiveDrawInterface& DrawInterface, const FVector& Color, float Opacity) const override;
        void UpdateBodySetup(PhysicsRuntime::FKAggregateGeom& Geometry) const override;

    private:
        UPROPERTY(Transient, Setter = SetBeforeSlot, Meta = (LuaWritable = "true"))
        FVector mBeforeSlot{};

        UPROPERTY(Transient, Setter = SetAfterSlot, Meta = (LuaWritable = "true"))
        FVector mAfterSlot{};

        UPROPERTY(Transient, Setter = SetClearLines, Meta = (LuaWritable = "true"))
        bool mClearLines{};

        /**
         * @brief 선을 보일지 여부입니다. Lua는 C 키로 모든 유닛의 값을 뒤집습니다.
         */
        UPROPERTY(Edit, Category = "Formation", Meta = (LuaReadable = "true", LuaWritable = "true"))
        bool mShowLines{false}; // 기본 꺼짐: C 키로 켭니다.

        FVector mStart{};  ///< 명령 순간의 유닛 발 위치입니다.
        bool mHasLines{};
    };

}
