#pragma once

#include "Core/ReflectionMacros.h"
#include "CoreUObject/TObjectRef.h"
#include "Engine/APawn.h"
#include "Engine/Component/UCameraComponent.h"
#include "Engine/Component/UCapsuleComponent.h"
#include "Engine/Component/UCharacterMovementComponent.h"
#include "Engine/Component/USkeletalMeshComponent.h"
#include "Engine/Component/USpringArmComponent.h"
#include "ACharacter.generated.h"

namespace Engine {

	// 캡슐 충돌체, 스켈레탈 메시, 스프링 암, 카메라, 캐릭터 이동 컴포넌트를 갖춘 플레이어블 캐릭터 액터
	UCLASS()
	class ACharacter : public Engine::APawn {
		GENERATED_BODY()

	public:
		ACharacter();
		~ACharacter() override;

	public:
		bool InitializeDefaultComponents() override;
		void Input(const Core::FInput& Input, float DeltaTime) override;
		void EndPlay() override;

		Engine::UCapsuleComponent* GetCapsuleComponent() const;
		Engine::USkeletalMeshComponent* GetMesh() const;
		Engine::USpringArmComponent* GetCameraBoom() const;
		Engine::UCameraComponent* GetFollowCamera() const;
		Engine::UCharacterMovementComponent* GetCharacterMovement() const;

		// 이동 입력 및 점프 제어
		void MoveForward(float Value);
		void MoveRight(float Value);
		void Jump();
		void StopJumping();
		bool CanJump() const;
		bool IsJumping() const;

	private:
		UPROPERTY(ReadOnly, Serialize, Category = "Components")
		CoreUObject::TObjectRef<Engine::USkeletalMeshComponent> mCharacterMesh{};

		UPROPERTY(ReadOnly, Serialize, Category = "Components")
		CoreUObject::TObjectRef<Engine::USpringArmComponent> mCameraBoom{};

		UPROPERTY(ReadOnly, Serialize, Category = "Components")
		CoreUObject::TObjectRef<Engine::UCameraComponent> mFollowCamera{};

		UPROPERTY(ReadOnly, Serialize, Category = "Components")
		CoreUObject::TObjectRef<Engine::UCharacterMovementComponent> mCharacterMovement{};

		// GetCharacterMovement()가 마지막으로 찾은 결과와 그때의 컴포넌트 목록 번호
		mutable Engine::UCharacterMovementComponent* mCachedMovement{};
		mutable Uint32 mCachedMovementRevision{};

		bool mPressedJump{};
	};

}
