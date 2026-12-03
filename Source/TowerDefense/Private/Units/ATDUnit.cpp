/**
 * @file ATDUnit.cpp
 * @brief 유닛 베이스의 구현입니다. 이동(M1)과 추적·공격 전환(M2)을 채웠고, 자동 탐색·공격 실행은 C의 전투 함수를 기다립니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Units/ATDUnit.h"
#include "TowerDefense/Units/FNavMeshMovementProvider.h"
#include "TowerDefense/Combat/CombatLibrary.h"
#include "TowerDefense/Combat/UAttackComponent.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Input/UCommandableComponent.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/Component/UBillboardTextComponent.h"
#include "Engine/ULevel.h"
#include "Core/Log/Log.h"
#include "Engine/UWorld.h"

namespace TowerDefense {

    namespace {
        /**
         * @brief Chase 중 목표가 마지막 요청 지점에서 이만큼(m) 멀어지면 경로를 다시 잡습니다.
         */
        constexpr float RepathDistance{0.5f};

        /**
         * @brief Attack 중 사거리보다 이만큼(m) 더 멀어져야 다시 Chase로 바꿉니다. 경계에서 상태가 떨리는 것을 막습니다.
         */
        constexpr float LeaveRangeMargin{0.3f};

        /**
         * @brief 상태 글자를 머리(캡슐 위끝)보다 이만큼(m) 위에 띄웁니다.
         */
        constexpr float StateTextGap{0.6f};

        const char* GetStateName(TowerDefense::EUnitState State) {
            switch (State) {
                case TowerDefense::EUnitState::Idle: return "Idle";
                case TowerDefense::EUnitState::Move: return "Move";
                case TowerDefense::EUnitState::Chase: return "Chase";
                case TowerDefense::EUnitState::Attack: return "Attack";
                case TowerDefense::EUnitState::Dead: return "Dead";
            }
            return "?";
        }

        /**
         * @brief 상태별 글자 색(RGBA)입니다. 멀리서도 상태가 한눈에 구분되게 합니다.
         */
        FVector4 GetStateColor(TowerDefense::EUnitState State) {
            switch (State) {
                case TowerDefense::EUnitState::Idle: return {0.8f, 0.8f, 0.8f, 1.0f};   // 회색
                case TowerDefense::EUnitState::Move: return {0.3f, 1.0f, 0.3f, 1.0f};   // 초록
                case TowerDefense::EUnitState::Chase: return {1.0f, 0.9f, 0.2f, 1.0f};  // 노랑
                case TowerDefense::EUnitState::Attack: return {1.0f, 0.3f, 0.2f, 1.0f}; // 빨강
                case TowerDefense::EUnitState::Dead: return {0.4f, 0.4f, 0.4f, 1.0f};   // 어두운 회색
            }
            return {1.0f, 1.0f, 1.0f, 1.0f};
        }

        /**
         * @brief 목표 액터의 발밑 지점입니다. 액터 위치는 캡슐 중심(바닥 위 0.95m)이라,
         *        NavMesh가 위아래 0.45m까지만 찾아 주는 경로 요청에는 발 높이를 넘겨야 합니다.
         */
        FVector GetFeetPoint(const Engine::AActor& Target, const Engine::ACharacter& Self) {
            FVector Point{Target.GetActorLocation()};
            const Engine::UCapsuleComponent* Capsule{Self.GetCapsuleComponent()};
            Point.z = Self.GetActorLocation().z - (Capsule != nullptr ? Capsule->GetScaledCapsuleHalfHeight().GetBase() : 0.0f);
            return Point;
        }
    }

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
            }

            if (auto* Attack{CoreUObject::Cast<TowerDefense::UAttackComponent>(Component.get())}) {
                mAttack = Attack;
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

        CreateStateText();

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

        // 테스트용: 이름이 같은 액터를 찾아 Attack 명령을 스스로 보냅니다.
        if (!mDebugAttackTargetName.empty() && GetWorld() != nullptr && GetWorld()->GetPersistentLevel() != nullptr) {
            for (const auto& Actor : GetWorld()->GetPersistentLevel()->GetActors()) {
                if (Actor != nullptr && Actor->GetName() == mDebugAttackTargetName) {
                    TowerDefense::FUnitCommand Command{};
                    Command.Type = TowerDefense::ECommandType::Attack;
                    Command.Target = Actor.get();
                    HandleCommand(Command);
                    break;
                }
            }
        }

        // TODO(B, M2): UHealthComponent::GetOnDeath()에 Dead 전환 구독
        // TODO(B, M3): GetOnAnimNotify()에서 "AttackHit" → UAttackComponent::Fire
    }

    void TowerDefense::ATDUnit::Tick(float DeltaTime) {
        Engine::ACharacter::Tick(DeltaTime);

        switch (mState) {
            case TowerDefense::EUnitState::Move:
                if (mMovementProvider != nullptr) {
                    // 한 프레임 걸음을 넣고, 도착했거나 막혔으면 멈춰 섭니다.
                    const Engine::EPathFollowingStatus Status{mMovementProvider->Advance(*this, DeltaTime)};

                    if (Status != Engine::EPathFollowingStatus::Moving) {
                        SetState(TowerDefense::EUnitState::Idle);
                    }
                }
                break;

            case TowerDefense::EUnitState::Chase:
                UpdateChase(DeltaTime);
                break;

            case TowerDefense::EUnitState::Attack:
                UpdateAttack(DeltaTime);
                break;

            case TowerDefense::EUnitState::Idle:
                // TODO(B, M2): Combat::FindClosestTarget로 적을 찾으면 Chase (C의 FindTargets 구현 후)
                break;

            case TowerDefense::EUnitState::Dead:
                break;
        }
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

            case TowerDefense::ECommandType::Attack: {
                Engine::AActor* Target{Command.Target.Get()};

                // 공격 능력이 없거나, 대상이 없거나, 자기 자신이면 무시합니다.
                if (mAttack.Get() == nullptr || Target == nullptr || Target == this) {
                    break;
                }

                // 목표 위치로 첫 경로를 요청합니다. 사거리 판정은 다음 Tick부터 UpdateChase가 합니다.
                mTarget = Command.Target;
                SetState(TowerDefense::EUnitState::Chase);
                mChaseGoal = GetFeetPoint(*Target, *this);
                if (mMovementProvider == nullptr || !mMovementProvider->RequestMove(*this, mChaseGoal)) {
                    mTarget = {};
                    SetState(TowerDefense::EUnitState::Idle);
                }
                break;
            }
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
        // TODO(B, M3): 상태에 맞는 애니(Idle/Move/Attack/Hit/Death) 전환
        if (mState != State) {
            // 화면 없이도 상태 흐름을 확인할 수 있게 로그에 한 줄 남깁니다.
            UE_LOG(LogTemp, Log, "[Unit] {}: {} -> {}", GetName(), GetStateName(mState), GetStateName(State));
        }

        mState = State;
        UpdateStateText();
    }

    void TowerDefense::ATDUnit::CreateStateText() {
        if (!mDebugShowState) {
            return;
        }

        auto Text{CoreUObject::NewObject<Engine::UBillboardTextComponent>()};
        Text->SetName("StateText");

        // 글자는 충돌이 필요 없습니다. 기본값(충돌 있음)이면 유닛 이동이 글자에 막힐 수 있습니다.
        Text->SetCollisionEnabled(PhysicsRuntime::ECollisionEnabled::NoCollision);

        // 벽 뒤에 있어도 보이게 깊이 비교를 끕니다.
        Text->SetDepthTest(false);
        Text->SetTextSize(1.0f);

        // 컴포넌트 위치는 월드 좌표입니다. 액터 위치(캡슐 중심)에서 캡슐 반 높이 + 여유만큼 위에 둡니다.
        // 부모를 지정하지 않으면 루트(캡슐)가 움직일 때 같이 따라갑니다.
        const Engine::UCapsuleComponent* Capsule{GetCapsuleComponent()};
        const float HalfHeight{Capsule != nullptr ? Capsule->GetScaledCapsuleHalfHeight().GetBase() : 0.0f};
        const FVector Location{GetActorLocation() + FVector{0.0f, 0.0f, HalfHeight + StateTextGap}};
        Text->SetTransform(FTransform{Location, FQuat{}, FVector{1.0f, 1.0f, 1.0f}});

        Engine::UBillboardTextComponent* Added{Text.get()};

        if (AddComponent(std::move(Text))) {
            mStateText = Added;
            UpdateStateText();
        }
    }

    void TowerDefense::ATDUnit::UpdateStateText() {
        Engine::UBillboardTextComponent* Text{mStateText.Get()};

        if (Text == nullptr) {
            return;
        }

        Text->SetText(GetStateName(mState));
        Text->SetTextColor(GetStateColor(mState));
    }

    void TowerDefense::ATDUnit::UpdateChase(float DeltaTime) {
        Engine::AActor* Target{GetValidTarget()};

        if (Target == nullptr || mMovementProvider == nullptr) {
            if (mMovementProvider != nullptr) {
                mMovementProvider->Stop(*this);
            }

            mTarget = {};
            SetState(TowerDefense::EUnitState::Idle);
            return;
        }

        // 사거리 안에 들어오면 이동을 멈추고 공격 상태로 바꿉니다. 이동 기능의 "도착"을 기다리지 않습니다.
        if (GetDistanceTo(*Target) <= GetAttackRange()) {
            mMovementProvider->Stop(*this);
            SetState(TowerDefense::EUnitState::Attack);
            return;
        }

        const Engine::EPathFollowingStatus Status{mMovementProvider->Advance(*this, DeltaTime)};

        // 경로는 요청한 순간의 "점"으로 가는 길입니다. 목표가 그 점에서 멀어졌거나 길이 끝났으면 다시 요청합니다.
        FVector Moved{Target->GetActorLocation() - mChaseGoal};
        Moved.z = 0.0f;

        if (Moved.Length() > RepathDistance || Status != Engine::EPathFollowingStatus::Moving) {
            mChaseGoal = GetFeetPoint(*Target, *this);

            if (!mMovementProvider->RequestMove(*this, mChaseGoal)) {
                mTarget = {};
                SetState(TowerDefense::EUnitState::Idle);
            }
        }
    }

    void TowerDefense::ATDUnit::UpdateAttack(float DeltaTime) {
        (void)DeltaTime;
        Engine::AActor* Target{GetValidTarget()};

        if (Target == nullptr) {
            // TODO(B, M2): 목표가 죽으면 Idle에서 다음 적을 다시 찾습니다 (C의 FindClosestTarget 구현 후)
            mTarget = {};
            SetState(TowerDefense::EUnitState::Idle);
            return;
        }

        // 목표가 사거리에서 확실히 벗어나면 다시 쫓아갑니다.
        if (GetDistanceTo(*Target) > GetAttackRange() + LeaveRangeMargin) {
            mChaseGoal = GetFeetPoint(*Target, *this);

            if (mMovementProvider != nullptr && mMovementProvider->RequestMove(*this, mChaseGoal)) {
                SetState(TowerDefense::EUnitState::Chase);
            } else {
                mTarget = {};
                SetState(TowerDefense::EUnitState::Idle);
            }
            return;
        }

        // TODO(B, M2): mAttack->CanAttack()이면 mAttack->BeginAttack(Target) (C의 UAttackComponent 구현 후)
    }

    Engine::AActor* TowerDefense::ATDUnit::GetValidTarget() const {
        Engine::AActor* Target{mTarget.Get()};

        if (Target == nullptr || Target->IsPendingDestroy()) {
            return nullptr;
        }

        // 체력 컴포넌트가 있고 이미 죽었으면 목표가 아닙니다.
        const TowerDefense::UHealthComponent* Health{TowerDefense::Combat::FindHealth(Target)};
        return Health != nullptr && Health->IsDead() ? nullptr : Target;
    }

    float TowerDefense::ATDUnit::GetDistanceTo(const Engine::AActor& Target) const {
        FVector Offset{Target.GetActorLocation() - GetActorLocation()};
        Offset.z = 0.0f;
        return Offset.Length();
    }

    float TowerDefense::ATDUnit::GetAttackRange() const {
        const TowerDefense::UAttackComponent* Attack{mAttack.Get()};
        return Attack != nullptr ? Attack->GetRange() : 0.0f;
    }

}
