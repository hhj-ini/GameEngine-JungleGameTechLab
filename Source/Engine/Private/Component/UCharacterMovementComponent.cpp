#include "Engine/Component/UCharacterMovementComponent.h"
#include "Core/Literals/QuantityTypes.h"
#include "Core/Math/FQuat.h"
#include "Core/Math/FRotator.h"
#include "Engine/Collision/FHitResult.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/Component/UCapsuleComponent.h"
#include "Engine/Component/USceneComponent.h"
#include "Engine/Navigation/UNavigationSystem.h"
#include "Engine/UWorld.h"

#include <algorithm>
#include <cmath>

namespace Engine {

	namespace {
		constexpr float StandardGravityZ = 9.81f;
		constexpr float FloorProbeDistance = 0.08f;
		constexpr float FloorRecoveryLift{0.025f};
		constexpr float FloorRecheckInterval{0.25f}; ///< 제자리에 서 있어도 이 시간(초)마다 바닥을 다시 확인합니다.

		FVector MakeFloorMoveDelta(const FVector& HorizontalDelta, const FVector& FloorNormal) {
			if (FloorNormal.z <= 0.0001f) {
				return HorizontalDelta;
			}

			return {HorizontalDelta.x, HorizontalDelta.y, -HorizontalDelta.Dot(FloorNormal) / FloorNormal.z};
		}

		float NormalizeDeltaAngleDegrees(float DeltaDegrees) {
			float Wrapped{std::fmod(DeltaDegrees + 180.0f, 360.0f)};

			if (Wrapped < 0.0f) {
				Wrapped += 360.0f;
			}

			return Wrapped - 180.0f;
		}
	}

	UCharacterMovementComponent::UCharacterMovementComponent() = default;

	UCharacterMovementComponent::~UCharacterMovementComponent() = default;

	void UCharacterMovementComponent::BeginPlay() {
		Engine::UPawnMovementComponent::BeginPlay();

		if (mMovementMode == Engine::EMovementMode::None) {
			mMovementMode = Engine::EMovementMode::Walking;
		}
	}

	void UCharacterMovementComponent::Tick(float DeltaTime) {
		Engine::UWorld* World{GetWorld()};
		const Core::FTime FrameTime{Core::FTime::FromBase(DeltaTime)};

		if (World == nullptr || (World->GetWorldType() != Engine::EWorldType::Game && World->GetWorldType() != Engine::EWorldType::PIE) || !HasBegunPlay() || ShouldSkipUpdate(FrameTime)) {
			return;
		}

		const FVector InputVector{ConsumeInputVector()};
		Engine::UWorld::FDispatchScope Scope{World};

		switch (mMovementMode) {
			case Engine::EMovementMode::Walking:
				SimulateWalking(DeltaTime, InputVector);
				break;
			case Engine::EMovementMode::Falling:
				SimulateFalling(DeltaTime, InputVector);
				break;
			case Engine::EMovementMode::Flying:
				SimulateFlying(DeltaTime, InputVector);
				break;
			case Engine::EMovementMode::NavWalking:
				SimulateNavWalking(DeltaTime, InputVector);
				break;
			case Engine::EMovementMode::None:
			default:
				break;
		}
	}

	void UCharacterMovementComponent::EndPlay() {
		StopMovementImmediately();
		Engine::UPawnMovementComponent::EndPlay();
	}

	void UCharacterMovementComponent::StopMovementImmediately() {
		Engine::UPawnMovementComponent::StopMovementImmediately();
	}

	Engine::EMovementMode UCharacterMovementComponent::GetMovementMode() const {
		return mMovementMode;
	}

	bool UCharacterMovementComponent::SetMovementMode(Engine::EMovementMode Mode) {
		mMovementMode = Mode;
		mWalkingFloorNormal = {0.0f, 0.0f, 1.0f};
		mHasFloorProbe = false;

		if (Mode == Engine::EMovementMode::None) {
			StopMovementImmediately();
		}

		return true;
	}

	bool UCharacterMovementComponent::IsMovingOnGround() const {
		return mMovementMode == Engine::EMovementMode::Walking || mMovementMode == Engine::EMovementMode::NavWalking;
	}

	bool UCharacterMovementComponent::IsFalling() const {
		return mMovementMode == Engine::EMovementMode::Falling;
	}

	bool UCharacterMovementComponent::IsFlying() const {
		return mMovementMode == Engine::EMovementMode::Flying;
	}

	bool UCharacterMovementComponent::DoJump() {
		if (!IsMovingOnGround()) {
			return false;
		}

		FVector Velocity{GetVelocity()};
		Velocity.z = mJumpZVelocity;

		if (!SetVelocity(Velocity)) {
			return false;
		}

		mMovementMode = Engine::EMovementMode::Falling;

		return true;
	}

	float UCharacterMovementComponent::GetMaxWalkSpeed() const {
		return mMaxWalkSpeed;
	}

	bool UCharacterMovementComponent::SetMaxWalkSpeed(float Speed) {
		if (!std::isfinite(Speed) || Speed < 0.0f) {
			return false;
		}

		mMaxWalkSpeed = Speed;

		return true;
	}

	float UCharacterMovementComponent::GetMaxAcceleration() const {
		return mMaxAcceleration;
	}

	bool UCharacterMovementComponent::SetMaxAcceleration(float Acceleration) {
		if (!std::isfinite(Acceleration) || Acceleration < 0.0f) {
			return false;
		}

		mMaxAcceleration = Acceleration;

		return true;
	}

	float UCharacterMovementComponent::GetBrakingDecelerationWalking() const {
		return mBrakingDecelerationWalking;
	}

	bool UCharacterMovementComponent::SetBrakingDecelerationWalking(float Deceleration) {
		if (!std::isfinite(Deceleration) || Deceleration < 0.0f) {
			return false;
		}

		mBrakingDecelerationWalking = Deceleration;

		return true;
	}

	float UCharacterMovementComponent::GetJumpZVelocity() const {
		return mJumpZVelocity;
	}

	bool UCharacterMovementComponent::SetJumpZVelocity(float VelocityZ) {
		if (!std::isfinite(VelocityZ) || VelocityZ < 0.0f) {
			return false;
		}

		mJumpZVelocity = VelocityZ;

		return true;
	}

	float UCharacterMovementComponent::GetGravityScale() const {
		return mGravityScale;
	}

	bool UCharacterMovementComponent::SetGravityScale(float Scale) {
		if (!std::isfinite(Scale) || Scale < 0.0f) {
			return false;
		}

		mGravityScale = Scale;

		return true;
	}

	float UCharacterMovementComponent::GetAirControl() const {
		return mAirControl;
	}

	bool UCharacterMovementComponent::SetAirControl(float Control) {
		if (!std::isfinite(Control)) {
			return false;
		}

		mAirControl = std::clamp(Control, 0.0f, 1.0f);

		return true;
	}

	float UCharacterMovementComponent::GetWalkableFloorZ() const {
		return mWalkableFloorZ;
	}

	bool UCharacterMovementComponent::SetWalkableFloorZ(float FloorZ) {
		if (!std::isfinite(FloorZ)) {
			return false;
		}

		mWalkableFloorZ = std::clamp(FloorZ, 0.0f, 1.0f);

		return true;
	}

	bool UCharacterMovementComponent::ShouldOrientRotationToMovement() const {
		return mOrientRotationToMovement;
	}

	bool UCharacterMovementComponent::SetOrientRotationToMovement(bool Orient) {
		mOrientRotationToMovement = Orient;

		return true;
	}

	float UCharacterMovementComponent::GetRotationRateYaw() const {
		return mRotationRateYaw;
	}

	bool UCharacterMovementComponent::SetRotationRateYaw(float RateDegreesPerSecond) {
		if (!std::isfinite(RateDegreesPerSecond) || RateDegreesPerSecond < 0.0f) {
			return false;
		}

		mRotationRateYaw = RateDegreesPerSecond;

		return true;
	}

	FQuat UCharacterMovementComponent::ComputeNextRotation(const FQuat& CurrentRotation, const FVector& HorizontalVelocity, float DeltaTime) const {
		if (!mOrientRotationToMovement || HorizontalVelocity.LengthSquared() <= 0.0004f) {
			return CurrentRotation;
		}

		const FRotator CurrentRotator{CurrentRotation};
		const FRotator TargetRotator{HorizontalVelocity.Normalized().Rotation()};
		const float DeltaYaw{NormalizeDeltaAngleDegrees(TargetRotator.yaw - CurrentRotator.yaw)};
		const float MaxStep{mRotationRateYaw * DeltaTime};
		const float AppliedYaw{mRotationRateYaw > 0.0f ? std::clamp(DeltaYaw, -MaxStep, MaxStep) : DeltaYaw};

		return FQuat{FRotator{CurrentRotator.pitch, CurrentRotator.yaw + AppliedYaw, CurrentRotator.roll}};
	}

	// 입력 방향으로 가속하고, 입력이 없으면 감속한 수평 속도입니다(높이 속도는 0). 걷기와 NavMesh 걷기가 함께 씁니다.
	FVector UCharacterMovementComponent::ComputeWalkingVelocity(float DeltaTime, const FVector& InputVector) const {
		FVector HorizontalInput{InputVector.x, InputVector.y, 0.0f};
		const float InputLength{HorizontalInput.Length()};

		if (InputLength > 1.0f) {
			HorizontalInput = HorizontalInput / InputLength;
		}

		FVector Velocity{GetVelocity()};
		FVector HorizontalVelocity{Velocity.x, Velocity.y, 0.0f};

		if (HorizontalInput.LengthSquared() > 0.0001f) {
			const FVector DesiredVelocity{HorizontalInput * mMaxWalkSpeed};
			const FVector VelocityDelta{DesiredVelocity - HorizontalVelocity};
			const float MaxChange{mMaxAcceleration * DeltaTime};
			HorizontalVelocity += VelocityDelta.ClampedLength(MaxChange);
		} else {
			const float CurrentSpeed{HorizontalVelocity.Length()};
			const float NextSpeed{std::max(0.0f, CurrentSpeed - mBrakingDecelerationWalking * DeltaTime)};
			HorizontalVelocity = CurrentSpeed > 0.0001f ? HorizontalVelocity * (NextSpeed / CurrentSpeed) : FVector{};
		}

		HorizontalVelocity = HorizontalVelocity.ClampedLength(mMaxWalkSpeed);
		Velocity.x = HorizontalVelocity.x;
		Velocity.y = HorizontalVelocity.y;
		Velocity.z = 0.0f;

		return Velocity;
	}

	// NavMesh 위 걷기: 언리얼 PhysNavWalking을 단순화했습니다.
	// 1) 걷기와 같은 수평 속도로 옮길 점을 정하고 2) 그 점을 가장 가까운 NavMesh 위로 옮겨 높이를 맞춘 뒤 3) 지형 충돌 검사 없이 옮깁니다.
	// 예: 발 (3, 4, 1.0)에서 앞으로 0.1m → (3.1, 4, 1.0) → NavMesh 위 (3.1, 4, 1.3): 0.3m 턱도 걸리지 않고 올라섭니다.
	// NavMesh 밖으로 나가려 하면 가장 가까운 가장자리 점으로 붙으므로 가장자리를 따라 미끄러집니다(언리얼 bSlideAlongNavMeshEdge).
	// 단순화: 언리얼은 다른 폰과는 계속 부딪히지만(쓸기 이동), 여기서는 아무것과도 부딪히지 않고 유닛끼리 겹침은 밀어내기가 맡습니다.
	void UCharacterMovementComponent::SimulateNavWalking(float DeltaTime, const FVector& InputVector) {
		Engine::USceneComponent* Updated{GetUpdatedComponent()};
		const Engine::UWorld* World{GetWorld()};

		if (Updated == nullptr || World == nullptr || DeltaTime <= 0.0f) {
			return;
		}

		FVector Velocity{ComputeWalkingVelocity(DeltaTime, InputVector)};
		const FVector HorizontalVelocity{Velocity.x, Velocity.y, 0.0f};
		const FQuat NextRotation{ComputeNextRotation(Updated->GetTransform().mRotation, HorizontalVelocity, DeltaTime)};
		const FVector Start{Updated->GetTransform().mLocation};
		FVector Destination{Start + HorizontalVelocity * DeltaTime};

		// 캡슐 가운데가 액터 위치라, 발은 반 높이만큼 아래입니다. 예: 가운데 z 1.0, 반 높이 0.9 → 발 0.1.
		const auto* Capsule{CoreUObject::Cast<Engine::UCapsuleComponent>(Updated)};
		const float HalfHeight{Capsule != nullptr ? Capsule->GetScaledCapsuleHalfHeight().GetBase() : 0.0f};

		if (const auto* Navigation{World->GetSubsystem<Engine::UNavigationSystem>()}) {
			// 가로 0.5m 안에서 먼저 찾고, 밀려서 더 멀리 나가 있으면 2m까지 넓혀 NavMesh로 돌아옵니다. 둘 다 없으면 높이는 그대로 수평으로만 옮깁니다.
			const FVector Feet{Destination - FVector{0.0f, 0.0f, HalfHeight}};
			const float VerticalExtent{std::max(1.5f, HalfHeight * 2.0f)};
			FVector OnNavMesh{};
			if (Navigation->ProjectPointToNavigation(Feet, 0.5f, VerticalExtent, OnNavMesh) || Navigation->ProjectPointToNavigation(Feet, 2.0f, VerticalExtent, OnNavMesh)) {
				Destination = OnNavMesh + FVector{0.0f, 0.0f, HalfHeight};
			}
		}

		Engine::FHitResult Hit{};
		SafeMoveUpdatedComponent(Destination - Start, NextRotation, false, Hit);

		// 실제로 움직인 수평 거리로 속도를 다시 적습니다. 가장자리에 막혀 덜 갔으면 그만큼 느린 속도가 되어 회피·애니가 실제 움직임을 봅니다.
		const FVector Moved{Updated->GetTransform().mLocation - Start};
		Velocity = FVector{Moved.x / DeltaTime, Moved.y / DeltaTime, 0.0f}.ClampedLength(mMaxWalkSpeed);
		SetVelocity(Velocity);
	}

	void UCharacterMovementComponent::SimulateWalking(float DeltaTime, const FVector& InputVector) {
		Engine::USceneComponent* Updated{GetUpdatedComponent()};

		if (Updated == nullptr) {
			return;
		}

		FVector Velocity{ComputeWalkingVelocity(DeltaTime, InputVector)};
		const FVector HorizontalVelocity{Velocity.x, Velocity.y, 0.0f};

		const FQuat NextRotation{ComputeNextRotation(Updated->GetTransform().mRotation, HorizontalVelocity, DeltaTime)};
		const FVector HorizontalDelta{HorizontalVelocity * DeltaTime};
		const bool FollowFloor{mGravityScale > 0.0f && GetUpdatedPrimitive() != nullptr};
		const FVector MoveDelta{FollowFloor ? MakeFloorMoveDelta(HorizontalDelta, mWalkingFloorNormal) : HorizontalDelta};
		const FVector StartLocation{Updated->GetTransform().mLocation};
		Engine::FHitResult MoveHit{};

		if (!MoveDelta.IsNearlyZero(0.00001f) || NextRotation != Updated->GetTransform().mRotation) {
			SafeMoveUpdatedComponent(MoveDelta, NextRotation, true, MoveHit);

			if (MoveHit.mBlockingHit) {
				if (FollowFloor && !MoveHit.mStartPenetrating && MoveHit.mNormal.z >= mWalkableFloorZ) {
					const FVector RemainingDelta{HorizontalDelta * (1.0f - std::clamp(MoveHit.mTime, 0.0f, 1.0f))};
					const FVector RampDelta{MakeFloorMoveDelta(RemainingDelta, MoveHit.mNormal)};
					Engine::FHitResult RampHit{};
					SafeMoveUpdatedComponent(RampDelta, NextRotation, true, RampHit);
					SlideAlongSurface(RampDelta, RampHit);
				} else {
					SlideAlongSurface(MoveDelta, MoveHit);
				}
			}
		}

		const FVector Displacement{Updated->GetTransform().mLocation - StartLocation};
		const bool BlockedByFloor{MoveHit.mBlockingHit && (MoveHit.mNormal.z >= mWalkableFloorZ || (MoveHit.mStartPenetrating && MoveDelta.z > 0.0f))};
		if (FollowFloor && BlockedByFloor && !HorizontalDelta.IsNearlyZero() && Displacement.x * Displacement.x + Displacement.y * Displacement.y < 0.000001f) {
			const float HeightBeforeLift{Updated->GetTransform().mLocation.z};
			Engine::FHitResult LiftHit{};
			SafeMoveUpdatedComponent({0.0f, 0.0f, FloorRecoveryLift}, NextRotation, true, LiftHit);

			if (Updated->GetTransform().mLocation.z > HeightBeforeLift + 0.01f) {
				const FVector RetryDelta{MakeFloorMoveDelta(HorizontalDelta, mWalkingFloorNormal)};
				Engine::FHitResult RetryHit{};
				SafeMoveUpdatedComponent(RetryDelta, NextRotation, true, RetryHit);
				SlideAlongSurface(RetryDelta, RetryHit);
			}
		}

		// 보행 중 바닥 유지 여부를 하향 스윕으로 확인해 낭떠러지에서 낙하로 전환
		// 바닥을 찾은 자리에서 움직이지 않았으면 바닥도 그대로이므로 건너뜁니다. 발밑이 사라지는 경우를 위해 일정 시간마다는 다시 확인합니다.
		mFloorProbeAge += DeltaTime;
		const bool FloorStillValid{mHasFloorProbe && mFloorProbeAge < FloorRecheckInterval && Updated->GetTransform().mLocation == mFloorProbeLocation};

		if (FollowFloor && !FloorStillValid) {
			const float ProbeDistance{std::max(FloorProbeDistance, std::abs(MoveDelta.z) + 0.03f)};
			Engine::FHitResult FloorHit{};
			SafeMoveUpdatedComponent(FVector{0.0f, 0.0f, -ProbeDistance}, NextRotation, true, FloorHit);

			if (!FloorHit.mBlockingHit || FloorHit.mNormal.z < mWalkableFloorZ) {
				SetMovementMode(Engine::EMovementMode::Falling);
			} else {
				mWalkingFloorNormal = FloorHit.mNormal;
				mFloorProbeLocation = Updated->GetTransform().mLocation;
				mFloorProbeAge = 0.0f;
				mHasFloorProbe = true;
			}
		}

		SetVelocity(Velocity);
	}

	void UCharacterMovementComponent::SimulateFalling(float DeltaTime, const FVector& InputVector) {
		Engine::USceneComponent* Updated{GetUpdatedComponent()};

		if (Updated == nullptr) {
			return;
		}

		FVector HorizontalInput{InputVector.x, InputVector.y, 0.0f};
		const float InputLength{HorizontalInput.Length()};

		if (InputLength > 1.0f) {
			HorizontalInput = HorizontalInput / InputLength;
		}

		FVector Velocity{GetVelocity()};
		FVector HorizontalVelocity{Velocity.x, Velocity.y, 0.0f};

		if (HorizontalInput.LengthSquared() > 0.0001f && mAirControl > 0.0f) {
			const FVector DesiredVelocity{HorizontalInput * mMaxWalkSpeed};
			const FVector VelocityDelta{DesiredVelocity - HorizontalVelocity};
			const float MaxChange{mMaxAcceleration * mAirControl * DeltaTime};
			HorizontalVelocity += VelocityDelta.ClampedLength(MaxChange);
			HorizontalVelocity = HorizontalVelocity.ClampedLength(mMaxWalkSpeed);
		}

		const float WorldGravityZ{GetWorld() != nullptr ? GetWorld()->GetGravityZ() : -StandardGravityZ};
		Velocity.x = HorizontalVelocity.x;
		Velocity.y = HorizontalVelocity.y;
		Velocity.z += WorldGravityZ * mGravityScale * DeltaTime;

		const FQuat NextRotation{ComputeNextRotation(Updated->GetTransform().mRotation, HorizontalVelocity, DeltaTime)};
		const FVector MoveDelta{Velocity * DeltaTime};
		Engine::FHitResult Hit{};
		SafeMoveUpdatedComponent(MoveDelta, NextRotation, true, Hit);

		if (Hit.mBlockingHit) {
			if (Hit.mNormal.z >= mWalkableFloorZ && Velocity.z <= 0.0f) {
				Velocity.z = 0.0f;
				mMovementMode = Engine::EMovementMode::Walking;
				mWalkingFloorNormal = Hit.mNormal;
			} else {
				if (Hit.mNormal.z < -0.5f && Velocity.z > 0.0f) {
					Velocity.z = 0.0f;
				}

				Engine::FHitResult SlideHit{};
				SlideAlongSurface(MoveDelta, Hit, &SlideHit);

				if (SlideHit.mBlockingHit && SlideHit.mNormal.z >= mWalkableFloorZ && Velocity.z <= 0.0f) {
					Velocity.z = 0.0f;
					mMovementMode = Engine::EMovementMode::Walking;
					mWalkingFloorNormal = SlideHit.mNormal;
				}
			}
		}

		SetVelocity(Velocity);
	}

	void UCharacterMovementComponent::SimulateFlying(float DeltaTime, const FVector& InputVector) {
		Engine::USceneComponent* Updated{GetUpdatedComponent()};

		if (Updated == nullptr) {
			return;
		}

		FVector ClampedInput{InputVector};
		const float InputLength{ClampedInput.Length()};

		if (InputLength > 1.0f) {
			ClampedInput = ClampedInput / InputLength;
		}

		FVector Velocity{GetVelocity()};

		if (ClampedInput.LengthSquared() > 0.0001f) {
			const FVector DesiredVelocity{ClampedInput * mMaxWalkSpeed};
			Velocity += (DesiredVelocity - Velocity).ClampedLength(mMaxAcceleration * DeltaTime);
		} else {
			const float CurrentSpeed{Velocity.Length()};
			const float NextSpeed{std::max(0.0f, CurrentSpeed - mBrakingDecelerationWalking * DeltaTime)};
			Velocity = CurrentSpeed > 0.0001f ? Velocity * (NextSpeed / CurrentSpeed) : FVector{};
		}

		Velocity = Velocity.ClampedLength(mMaxWalkSpeed);

		const FVector HorizontalVelocity{Velocity.x, Velocity.y, 0.0f};
		const FQuat NextRotation{ComputeNextRotation(Updated->GetTransform().mRotation, HorizontalVelocity, DeltaTime)};
		const FVector MoveDelta{Velocity * DeltaTime};
		Engine::FHitResult Hit{};

		if (!MoveDelta.IsNearlyZero(0.00001f) || NextRotation != Updated->GetTransform().mRotation) {
			SafeMoveUpdatedComponent(MoveDelta, NextRotation, true, Hit);

			if (Hit.mBlockingHit) {
				SlideAlongSurface(MoveDelta, Hit);
			}
		}

		SetVelocity(Velocity);
	}

}
