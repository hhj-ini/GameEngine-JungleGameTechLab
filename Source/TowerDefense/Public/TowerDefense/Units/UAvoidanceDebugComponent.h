/**
 * @file UAvoidanceDebugComponent.h
 * @brief RVO 회피 방향을 유닛 발밑에 선으로 그리는 디버그 컴포넌트입니다. RVO 4단계 확인용입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "Engine/Component/UShapeComponent.h"
#include "UAvoidanceDebugComponent.generated.h"

namespace TowerDefense {

    /**
     * @brief RVO 회피 디버그 선입니다. (소유: B)
     * @details ATDUnit이 스스로 붙이고, 피하는 동안(0.2초 고정 포함) 매 프레임 두 방향을 넣습니다.
     *          검정 = 원래 가려던 방향(흐름장·NavMesh가 준 방향), 파랑 = RVO가 꺾어서 실제로 가는 방향, 자홍 = 부딪힐 뻔한 상대 쪽(끝에 X).
     *          피하지 않을 때는 아무것도 그리지 않습니다. 언리얼도 bShowDebug일 때 회피 속도를 빨강(새로 꺾음)·파랑(고정 중) 선으로 그립니다. 진형 디버그의 빨강·초록과 헷갈리지 않게 파랑 하나로 씁니다.
     *          그리기 방식은 UFormationDebugComponent와 같습니다(모양 컴포넌트의 DrawShape). 이동에는 영향이 없습니다.
     */
    UCLASS()
    class UAvoidanceDebugComponent : public Engine::UShapeComponent {
        GENERATED_BODY()

    public:
        UAvoidanceDebugComponent();
        ~UAvoidanceDebugComponent() override;

        /**
         * @brief 이번 프레임에 피하는 중이라고 알립니다.
         * @param[in] Desired 원래 방향(길이 1, 수평)입니다.
         * @param[in] Chosen 꺾은 방향(길이 1, 수평)입니다.
         * @param[in] HitLocation 부딪힐 뻔한 상대 위치입니다. HasHit이 false면 쓰지 않습니다(고정 중에는 다시 검사하지 않으므로 모를 수 있음).
         */
        void SetAvoiding(const FVector& Desired, const FVector& Chosen, const FVector& HitLocation, bool HasHit);

        /**
         * @brief 피하지 않는다고 알립니다. 선을 지웁니다.
         */
        void ClearAvoiding();

        FBox CalcLocalBounds() const override;

    protected:
        void DrawShape(Engine::FPrimitiveDrawInterface& DrawInterface, const FVector& Color, float Opacity) const override;
        void UpdateBodySetup(PhysicsRuntime::FKAggregateGeom& Geometry) const override;

    private:
        /**
         * @brief 선을 보일지 여부입니다. Lua는 R 키로 모든 유닛의 값을 뒤집습니다.
         */
        UPROPERTY(Edit, Category = "Avoidance", Meta = (LuaReadable = "true", LuaWritable = "true"))
        bool mShowLines{false}; // 기본 꺼짐: 게임 화면에는 안 보이고, 발표·디버깅 때 R 키로 켭니다.

        FVector mDesired{};
        FVector mChosen{};
        FVector mHitLocation{};
        bool mHasHit{};
        bool mAvoiding{};
    };

}
