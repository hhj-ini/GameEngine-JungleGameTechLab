#pragma once

#include "Core/ReflectionMacros.h"
#include "Core/Types.h"
#include "Engine/Component/UPawnMovementComponent.h"
#include "Engine/EMovementMode.h"
#include "UCharacterMovementComponent.generated.h"

namespace Engine {

	// 지면 보행, 낙하, 점프, 비행을 처리하는 캐릭터 이동 컴포넌트
	UCLASS()
	class UCharacterMovementComponent : public Engine::UPawnMovementComponent {
		GENERATED_BODY()

	public:
		UCharacterMovementComponent();
		~UCharacterMovementComponent() override;

	public:
		void BeginPlay() override;
		void Tick(float DeltaTime) override;
		void EndPlay() override;
		void StopMovementImmediately() override;

		Engine::EMovementMode GetMovementMode() const;
		bool SetMovementMode(Engine::EMovementMode Mode);

		bool IsMovingOnGround() const;
		bool IsFalling() const;
		bool IsFlying() const;

		// 지면 상태에서 수직 점프 속도 적용
		bool DoJump();

		float GetMaxWalkSpeed() const;
		bool SetMaxWalkSpeed(float Speed);

		float GetMaxAcceleration() const;
		bool SetMaxAcceleration(float Acceleration);

		float GetBrakingDecelerationWalking() const;
		bool SetBrakingDecelerationWalking(float Deceleration);

		float GetJumpZVelocity() const;
		bool SetJumpZVelocity(float VelocityZ);

		float GetGravityScale() const;
		bool SetGravityScale(float Scale);

		float GetAirControl() const;
		bool SetAirControl(float Control);

		float GetWalkableFloorZ() const;
		bool SetWalkableFloorZ(float FloorZ);

		bool ShouldOrientRotationToMovement() const;
		bool SetOrientRotationToMovement(bool Orient);

		float GetRotationRateYaw() const;
		bool SetRotationRateYaw(float RateDegreesPerSecond);

	private:
		FQuat ComputeNextRotation(const FQuat& CurrentRotation, const FVector& HorizontalVelocity, float DeltaTime) const;
		FVector ComputeWalkingVelocity(float DeltaTime, const FVector& InputVector) const;
		void SimulateWalking(float DeltaTime, const FVector& InputVector);
		void SimulateNavWalking(float DeltaTime, const FVector& InputVector);
		void SimulateFalling(float DeltaTime, const FVector& InputVector);
		void SimulateFlying(float DeltaTime, const FVector& InputVector);

	private:
		UPROPERTY(Edit, Serialize, Category = "Character Movement", Getter = GetMovementMode, Setter = SetMovementMode)
		Engine::EMovementMode mMovementMode{Engine::EMovementMode::Walking};

		UPROPERTY(Edit, Serialize, Category = "Character Movement", Getter = GetMaxWalkSpeed, Setter = SetMaxWalkSpeed)
		float mMaxWalkSpeed{6.0f};

		UPROPERTY(Edit, Serialize, Category = "Character Movement", Getter = GetMaxAcceleration, Setter = SetMaxAcceleration)
		float mMaxAcceleration{20.0f};

		UPROPERTY(Edit, Serialize, Category = "Character Movement", Getter = GetBrakingDecelerationWalking, Setter = SetBrakingDecelerationWalking)
		float mBrakingDecelerationWalking{20.0f};

		UPROPERTY(Edit, Serialize, Category = "Character Movement", Getter = GetJumpZVelocity, Setter = SetJumpZVelocity)
		float mJumpZVelocity{5.5f};

		UPROPERTY(Edit, Serialize, Category = "Character Movement", Getter = GetGravityScale, Setter = SetGravityScale)
		float mGravityScale{1.0f};

		UPROPERTY(Edit, Serialize, Category = "Character Movement", Getter = GetAirControl, Setter = SetAirControl)
		float mAirControl{0.35f};

		UPROPERTY(Edit, Serialize, Category = "Character Movement", Getter = GetWalkableFloorZ, Setter = SetWalkableFloorZ)
		float mWalkableFloorZ{0.71f};

		UPROPERTY(Edit, Serialize, Category = "Character Movement", Getter = ShouldOrientRotationToMovement, Setter = SetOrientRotationToMovement)
		bool mOrientRotationToMovement{true};

		UPROPERTY(Edit, Serialize, Category = "Character Movement", Getter = GetRotationRateYaw, Setter = SetRotationRateYaw)
		float mRotationRateYaw{540.0f};

		FVector mWalkingFloorNormal{0.0f, 0.0f, 1.0f};

		/**
		 * @brief 마지막으로 바닥을 찾은 위치입니다. 그 뒤로 움직이지 않았으면 바닥 확인 스윕을 건너뜁니다.
		 */
		FVector mFloorProbeLocation{};

		/**
		 * @brief 마지막 바닥 확인 뒤 지난 시간이며, 일정 시간마다 제자리에서도 다시 확인하는 데 씁니다.
		 */
		float mFloorProbeAge{};

		/**
		 * @brief mFloorProbeLocation에서 걸을 수 있는 바닥을 찾았는지 여부입니다.
		 */
		bool mHasFloorProbe{};
	};

}
