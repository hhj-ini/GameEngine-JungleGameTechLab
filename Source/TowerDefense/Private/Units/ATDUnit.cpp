/**
 * @file ATDUnit.cpp
 * @brief 유닛 베이스의 스텁 구현입니다. 상태 저장만 채웠고 상태 머신·명령 구독은 B가 채웁니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Units/ATDUnit.h"
#include "TowerDefense/Units/FNavMeshMovementProvider.h"
#include "TowerDefense/Input/UCommandableComponent.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"

namespace TowerDefense {

    TowerDefense::ATDUnit::ATDUnit()
        : mMovementProvider{&TowerDefense::FNavMeshMovementProvider::Get()} {
    }

    TowerDefense::ATDUnit::~ATDUnit() = default;

    void TowerDefense::ATDUnit::BeginPlay() {
        Engine::ACharacter::BeginPlay();

        // 맵에 이미 배치된 유닛은 저장된 컴포넌트만 갖고 있어서, 경로 컴포넌트가 없으면 여기서 붙입니다.
        for (const auto& Component : GetComponents()) {
            if (auto* PathFollowing{CoreUObject::Cast<Engine::UPathFollowingComponent>(Component.get())}) {
                mPathFollowing = PathFollowing;
                break;
            }
        }

        if (mPathFollowing.Get() == nullptr) {
            auto PathFollowing{CoreUObject::NewObject<Engine::UPathFollowingComponent>()};
            PathFollowing->SetName("PathFollowing");
            Engine::UPathFollowingComponent* Added{PathFollowing.get()};

            if (AddComponent(std::move(PathFollowing))) {
                mPathFollowing = Added;
            }
        }

        // 명령 받는 귀(UCommandableComponent)가 붙어 있으면(아군) 명령이 올 때 HandleCommand가 불리게 합니다.
        for (const auto& Component : GetComponents()) {
            if (auto* Commandable{CoreUObject::Cast<TowerDefense::UCommandableComponent>(Component.get())}) {
                Commandable->GetOnCommand().AddDynamic(this, &TowerDefense::ATDUnit::HandleCommand);
                break;
            }
        }

        // 테스트용: 클릭 입력 대신 시작하자마자 Move 명령을 스스로 보냅니다.
        if (mDebugMoveOnBeginPlay) {
            TowerDefense::FUnitCommand Command{};
            Command.Type = TowerDefense::ECommandType::Move;
            Command.Location = mDebugMoveGoal;
            HandleCommand(Command);
        }

        // TODO(B, M2): UHealthComponent::GetOnDeath()에 Dead 전환 구독
        // TODO(B, M3): GetOnAnimNotify()에서 "AttackHit" → UAttackComponent::Fire
    }

    void TowerDefense::ATDUnit::Tick(float DeltaTime) {
        Engine::ACharacter::Tick(DeltaTime);

        if (mState == TowerDefense::EUnitState::Move && mMovementProvider != nullptr) {
            // 한 프레임 걸음을 넣고, 도착했거나 막혔으면 멈춰 섭니다.
            const Engine::EPathFollowingStatus Status{mMovementProvider->Advance(*this, DeltaTime)};

            if (Status != Engine::EPathFollowingStatus::Moving) {
                SetState(TowerDefense::EUnitState::Idle);
            }
        }

        // TODO(B, M2): 상태별 처리
        //   Idle   → Combat::FindClosestTarget로 적 찾으면 Chase
        //   Chase  → 사거리 안이면 Stop 후 Attack, 아니면 목표 쪽으로 이동
        //   Attack → 목표 사망 시 Idle(재탐색), 쿨다운 끝나면 BeginAttack
    }

    void TowerDefense::ATDUnit::EndPlay() {
        for (const auto& Component : GetComponents()) {
            if (auto* Commandable{CoreUObject::Cast<TowerDefense::UCommandableComponent>(Component.get())}) {
                Commandable->GetOnCommand().RemoveAll(this);
            }
        }

        Engine::ACharacter::EndPlay();
    }

    void TowerDefense::ATDUnit::HandleCommand(const TowerDefense::FUnitCommand& Command) {
        if (mState == TowerDefense::EUnitState::Dead) {
            return;
        }

        switch (Command.Type) {
            case TowerDefense::ECommandType::Move:
                mTarget = {};
                mMoveGoal = Command.Location;

                // 길이 없으면(NavMesh 밖, 막힌 곳) 움직이지 않고 그 자리에 섭니다.
                if (mMovementProvider != nullptr && mMovementProvider->RequestMove(*this, mMoveGoal)) {
                    SetState(TowerDefense::EUnitState::Move);
                } else {
                    SetState(TowerDefense::EUnitState::Idle);
                }
                break;

            case TowerDefense::ECommandType::Stop:
                if (mMovementProvider != nullptr) {
                    mMovementProvider->Stop(*this);
                }

                mTarget = {};
                SetState(TowerDefense::EUnitState::Idle);
                break;

            case TowerDefense::ECommandType::Attack:
                // TODO(B, M2): mTarget 저장 후 Chase
                break;
        }
    }

    TowerDefense::EUnitState TowerDefense::ATDUnit::GetState() const {
        return mState;
    }

    void TowerDefense::ATDUnit::SetMovementProvider(TowerDefense::IMovementProvider* Provider) {
        mMovementProvider = Provider;
    }

    Engine::UPathFollowingComponent* TowerDefense::ATDUnit::GetPathFollowing() const {
        return mPathFollowing.Get();
    }

    void TowerDefense::ATDUnit::SetState(TowerDefense::EUnitState State) {
        // TODO(B): 상태에 맞는 애니(Idle/Move/Attack/Hit/Death) 전환
        mState = State;
    }

}
