#pragma once

#include "Core/Math/FRotator.h"
#include "Core/ReflectionMacros.h"
#include "Core/Types.h"
#include "CoreUObject/TObjectRef.h"
#include "Engine/AActor.h"
#include "Engine/EPlayerInputMode.h"
#include "APlayerController.generated.h"

namespace Engine {

	class APawn;
	class ACharacter;
	class APlayerCameraManager;
	class AHUD;

	// 플레이어 입력, 시점 회전, 폰 빙의, 카메라 관리자와 HUD를 연결하는 컨트롤러 액터
	UCLASS()
	class APlayerController : public Engine::AActor {
		GENERATED_BODY()

	public:
		APlayerController();
		~APlayerController() override;

	public:
		void BeginPlay() override;
		void Input(const Core::FInput& Input, float DeltaTime) override;
		void EndPlay() override;

		// 진행 중인 조작을 Esc로 취소했으면 true를 반환합니다.
		virtual bool CancelPendingInput();

		// 대상 폰을 빙의하거나 해제
		bool Possess(Engine::APawn* InPawn);
		void UnPossess();

		Engine::APawn* GetPawn() const;
		Engine::ACharacter* GetCharacter() const;

		const FRotator& GetControlRotation() const;
		bool SetControlRotation(const FRotator& Rotation);
		void AddYawInput(float ValueDegrees);
		void AddPitchInput(float ValueDegrees);

		Engine::EPlayerInputMode GetInputMode() const;
		bool SetInputMode(Engine::EPlayerInputMode Mode);

		bool ShouldShowMouseCursor() const;
		bool SetShowMouseCursor(bool ShowCursor);

		bool ShouldUseMouseLook() const;
		bool SetUseMouseLook(bool UseMouseLook);

		float GetMouseLookSensitivity() const;
		bool SetMouseLookSensitivity(float Sensitivity);

		Engine::APlayerCameraManager* GetPlayerCameraManager() const;
		void SetPlayerCameraManager(Engine::APlayerCameraManager* CameraManager);

		Engine::AHUD* GetHUD() const;
		void SetHUD(Engine::AHUD* Hud);

		// 카메라 관리자의 뷰 타깃을 교체
		bool SetViewTarget(Engine::AActor* NewViewTarget);

	private:
		UPROPERTY(Edit, Serialize, Category = "Input", Getter = GetInputMode, Setter = SetInputMode)
		Engine::EPlayerInputMode mInputMode{Engine::EPlayerInputMode::GameOnly};

		UPROPERTY(Edit, Serialize, Category = "Input", Getter = ShouldShowMouseCursor, Setter = SetShowMouseCursor)
		bool mShowMouseCursor{};

		UPROPERTY(Edit, Serialize, Category = "Input", Getter = ShouldUseMouseLook, Setter = SetUseMouseLook)
		bool mUseMouseLook{};

		UPROPERTY(Edit, Serialize, Category = "Input", Getter = GetMouseLookSensitivity, Setter = SetMouseLookSensitivity)
		float mMouseLookSensitivity{0.15f};

		FRotator mControlRotation{};
		CoreUObject::TObjectRef<Engine::APawn> mPawn{};
		CoreUObject::TObjectRef<Engine::APlayerCameraManager> mPlayerCameraManager{};
		CoreUObject::TObjectRef<Engine::AHUD> mHUD{};
	};

}
