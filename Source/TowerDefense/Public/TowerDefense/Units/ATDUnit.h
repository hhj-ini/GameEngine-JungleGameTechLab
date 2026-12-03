/**
 * @file ATDUnit.h
 * @brief 아군·적이 같이 쓰는 유닛 베이스입니다. 진영은 UHealthComponent의 Team으로 갈립니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "CoreUObject/Reflection/TNativeEnum.h"
#include "CoreUObject/TObjectRef.h"
#include "Engine/ACharacter.h"
#include "Engine/Component/UPathFollowingComponent.h"
#include "TowerDefense/Core/TowerDefenseTypes.h"
#include "ATDUnit.generated.h"

namespace Engine {
    class UBillboardTextComponent;
}

namespace TowerDefense {

    class IMovementProvider;
    class UAttackComponent;

    /**
     * @brief 유닛 상태입니다. 아군·적 모두 같은 이름과 전이를 씁니다.
     */
    UENUM()
    enum class EUnitState : Uint8 {
        /**
         * @brief 대기. 사거리 안의 적을 자동으로 찾습니다.
         */
        Idle,
        /**
         * @brief 명령 지점으로 이동 중. 이동 중에는 반격하지 않습니다.
         */
        Move,
        /**
         * @brief 목표가 사거리 밖이라 쫓아가는 중입니다.
         */
        Chase,
        /**
         * @brief 사거리 안에서 공격 중입니다. 목표가 죽으면 Idle로 돌아가 재탐색합니다.
         */
        Attack,
        /**
         * @brief 사망. 더 이상 명령을 받지 않습니다.
         */
        Dead
    };

    /**
     * @brief 이동·추적·교전·재탐색을 하는 유닛입니다. (소유: B)
     * @details 붙는 컴포넌트: UHealthComponent(C) + UAttackComponent(C) + UPathFollowingComponent(엔진)
     *          + UCommandableComponent(A, 아군만). 경로 이동이 ACharacter만 받으므로 ACharacter를 상속합니다.
     *          적은 같은 클래스에 Team = Enemy로 두고, 기본 행동만 "본진으로 이동 + 도중 교전"입니다.
     */
    UCLASS()
    class ATDUnit : public Engine::ACharacter {
        GENERATED_BODY()

    public:
        ATDUnit();
        ~ATDUnit() override;

        void BeginPlay() override;
        void Tick(float DeltaTime) override;
        void EndPlay() override;

        /**
         * @brief UCommandableComponent::OnCommand에서 불립니다. 명령에 맞게 상태를 바꿉니다.
         */
        void HandleCommand(const TowerDefense::FUnitCommand& Command);

        TowerDefense::EUnitState GetState() const;

        /**
         * @brief 이동 방식을 정합니다. 기본은 NavMesh, 적 웨이브는 플로우 필드로 바꿀 수 있습니다.
         */
        void SetMovementProvider(TowerDefense::IMovementProvider* Provider);

        /**
         * @brief NavMesh 경로를 들고 있는 엔진 컴포넌트입니다. BeginPlay에서 없으면 붙입니다.
         */
        Engine::UPathFollowingComponent* GetPathFollowing() const;

    protected:
        /**
         * @brief 상태를 바꿉니다. 상태별 애니(Idle/Move/Attack/Hit/Death) 전환도 여기서 합니다.
         */
        void SetState(TowerDefense::EUnitState State);

    private:
        /**
         * @brief Chase: 목표에게 걸어가다가 사거리 안에 들어오면 멈추고 Attack으로 바꿉니다.
         */
        void UpdateChase(float DeltaTime);

        /**
         * @brief Attack: 목표가 사라지면 Idle, 사거리 밖으로 벗어나면 다시 Chase로 바꿉니다.
         */
        void UpdateAttack(float DeltaTime);

        /**
         * @brief 목표가 아직 살아 있는(월드에 남아 있는) 액터인지 확인합니다.
         */
        Engine::AActor* GetValidTarget() const;

        /**
         * @brief 목표까지 수평 거리(m)입니다. 높이 차이는 무시합니다.
         */
        float GetDistanceTo(const Engine::AActor& Target) const;

        /**
         * @brief 공격 사거리(m)입니다. UAttackComponent가 없으면 0입니다.
         */
        float GetAttackRange() const;

        /**
         * @brief 머리 위 상태 글자를 붙입니다. mDebugShowState가 꺼져 있으면 붙이지 않습니다.
         */
        void CreateStateText();

        /**
         * @brief 머리 위 글자를 현재 상태 이름과 색으로 바꿉니다.
         */
        void UpdateStateText();

        TowerDefense::EUnitState mState{TowerDefense::EUnitState::Idle};
        TowerDefense::IMovementProvider* mMovementProvider{};
        CoreUObject::TObjectRef<Engine::UPathFollowingComponent> mPathFollowing{};
        CoreUObject::TObjectRef<TowerDefense::UAttackComponent> mAttack{};

        /**
         * @brief Chase 중 마지막으로 경로를 요청한 지점입니다. 목표가 여기서 멀어지면 경로를 다시 잡습니다.
         */
        FVector mChaseGoal{};

        /**
         * @brief 머리 위에 현재 상태(Idle/Move/Chase/Attack/Dead)를 띄우는 글자입니다. 디버깅용입니다.
         */
        CoreUObject::TObjectRef<Engine::UBillboardTextComponent> mStateText{};

        /**
         * @brief 켜면 머리 위에 현재 상태를 글자로 띄웁니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Debug")
        bool mDebugShowState{true};

        /**
         * @brief 켜면 시작할 때 mDebugMoveGoal로 Move 명령을 스스로 보냅니다. 클릭 입력(A)이 없을 때 이동 확인용입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Debug")
        bool mDebugMoveOnBeginPlay{};

        /**
         * @brief 시작할 때 걸어갈 테스트 목표 지점(월드 좌표, m)입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Debug")
        FVector mDebugMoveGoal{};

        /**
         * @brief 비어 있지 않으면 시작할 때 이 이름의 액터에게 Attack 명령을 스스로 보냅니다. 클릭 입력(A)이 없을 때 추적 확인용입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Debug")
        Core::FString mDebugAttackTargetName{};
        CoreUObject::TObjectRef<Engine::AActor> mTarget{};
        FVector mMoveGoal{};
    };

}
