/**
 * @file ATDUnit.cpp
 * @brief 유닛 베이스의 스텁 구현입니다. 상태 저장만 채웠고 상태 머신·명령 구독은 B가 채웁니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Units/ATDUnit.h"

namespace TowerDefense {

    TowerDefense::ATDUnit::ATDUnit() = default;

    TowerDefense::ATDUnit::~ATDUnit() = default;

    void TowerDefense::ATDUnit::BeginPlay() {
        Engine::ACharacter::BeginPlay();
        // TODO(B): UCommandableComponent가 있으면 GetOnCommand()에 HandleCommand 구독,
        //          UHealthComponent::GetOnDeath()에 Dead 전환 구독, GetOnAnimNotify()에서 "AttackHit" → UAttackComponent::Fire
    }

    void TowerDefense::ATDUnit::Tick(float DeltaTime) {
        Engine::ACharacter::Tick(DeltaTime);
        // TODO(B): 상태별 처리
        //   Idle   → Combat::FindClosestTarget로 적 찾으면 Chase
        //   Move   → mMovementProvider->Advance, 도착하면 Idle
        //   Chase  → 사거리 안이면 Attack, 아니면 목표 쪽으로 이동
        //   Attack → 목표 사망 시 Idle(재탐색), 쿨다운 끝나면 BeginAttack
    }

    void TowerDefense::ATDUnit::EndPlay() {
        // TODO(B): BeginPlay에서 구독한 이벤트 해제
        Engine::ACharacter::EndPlay();
    }

    void TowerDefense::ATDUnit::HandleCommand(const TowerDefense::FUnitCommand& Command) {
        // TODO(B): Move → mMoveGoal 저장 후 Move, Attack → mTarget 저장 후 Chase, Stop → Idle
        (void)Command;
    }

    TowerDefense::EUnitState TowerDefense::ATDUnit::GetState() const {
        return mState;
    }

    void TowerDefense::ATDUnit::SetMovementProvider(TowerDefense::IMovementProvider* Provider) {
        mMovementProvider = Provider;
    }

    void TowerDefense::ATDUnit::SetState(TowerDefense::EUnitState State) {
        // TODO(B): 상태에 맞는 애니(Idle/Move/Attack/Hit/Death) 전환
        mState = State;
    }

}
