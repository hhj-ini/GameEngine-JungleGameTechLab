#include "EnginePCH.h"
#include "GameFramework/MyPlayerController.h"
#include "GameFramework/Actor/MyCharacter.h"
#include "GameFramework/Actor/KurisuCharacter.h"
#include "GameFramework/SpringArmComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraModifier_Photo.h"
#include "UI/ViewfinderWidget.h"
#include "Render/LineBatcher.h"
#include "Engine/World.h"
#include "Engine/GameplayStatics.h"
#include "Components/PathFollowingComponent.h"
#include "Components/PawnMovementComponent.h"
#include "NavigationSystem/NavigationSystem.h"
#include <cmath>


namespace
{
	constexpr float PhotoZoomSpeedMm = 40.0f; // Z/X를 누르고 있을 때 초당 렌즈 길이 변화
	constexpr float WheelNotch = 120.0f;      // WM_MOUSEWHEEL 한 칸
}

AMyPlayerController::AMyPlayerController()
{
	PathFollowingComponent = CreateDefaultSubobject<UPathFollowingComponent>("PathFollowingComponent");
}

bool AMyPlayerController::MoveToLocation(const FVector& GoalLocation, float AcceptanceRadius)
{
	if (!PathFollowingComponent)
	{
		return false;
	}

	APawn* Pawn = GetPawn();
	UWorld* World = GetWorld();
	UNavigationSystemV1* NavSys = World ? World->GetNavigationSystem() : nullptr;
	if (!Pawn || !NavSys)
	{
		return false;
	}

	UPawnMovementComponent* MoveComp = Pawn->GetMovementComponent();
	const FVector StartLocation = MoveComp ? MoveComp->GetActorFeetLocation() : Pawn->GetActorLocation();

	FAIMoveRequest MoveRequest(GoalLocation);
	MoveRequest.SetAcceptanceRadius(AcceptanceRadius);

	const FPathFindingResult Result = NavSys->FindPathToLocationSynchronously(
		StartLocation,
		GoalLocation,
		MoveRequest.IsPathfindingAllowingPartial());

	if (!Result.IsSuccessful() || !Result.Path)
	{
		KRS_LOG(Warning, "[Navigation] Click-to-move pathfinding failed.");
		return false;
	}

	return PathFollowingComponent->RequestMove(MoveRequest, Result.Path).IsValid();
}

void AMyPlayerController::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!IsPhotoModeActive())
	{
		UpdateCursorModeCamera(DeltaTime);
		return;
	}
	const float Zoom = static_cast<float>(IsKeyDown(static_cast<int32>(EKeyCode::X))) -
		static_cast<float>(IsKeyDown(static_cast<int32>(EKeyCode::Z)));
	if (Zoom != 0.0f)
		GetPhotoModifier(false)->AdjustZoom(Zoom * PhotoZoomSpeedMm * DeltaTime);
}

void AMyPlayerController::ProcessPlayerInput(float DeltaTime)
{
	UCameraModifier_Photo* Photo = GetPhotoModifier(false);
	if (!Photo || !Photo->IsPhotoModeActive())
	{
		// 커서(Tab) 모드는 클릭으로만 움직인다. WASD는 무시하고 클릭 이동도 끊지 않는다
		bIgnoreMoveInput = bShowMouseCursor;

		if (!bShowMouseCursor && PathFollowingComponent && PathFollowingComponent->GetStatus() == EPathFollowingStatus::Moving)
		{
			const bool bManualMoveInput =
				IsKeyDown(static_cast<int32>(EKeyCode::W)) ||
				IsKeyDown(static_cast<int32>(EKeyCode::S)) ||
				IsKeyDown(static_cast<int32>(EKeyCode::A)) ||
				IsKeyDown(static_cast<int32>(EKeyCode::D));
			if (bManualMoveInput)
			{
				PathFollowingComponent->AbortMove(EPathFollowingResult::Aborted, FAIRequestID::CurrentRequest, false);
			}
		}

		// 커서 모드에서는 마우스 이동이 커서 이동이라 시점이 고정된다. 휠 버튼을 누른 채 끌면 캐릭터 주위를 돈다
		if (bShowMouseCursor && IsKeyDown(static_cast<int32>(EKeyCode::MButton)))
		{
			ControlRotation.Yaw += MouseAxisX * LookSensitivity;
		}

		Super::ProcessPlayerInput(DeltaTime);
		return;
	}

	const auto Axis = [this](EKeyCode Positive, EKeyCode Negative)
	{
		return static_cast<float>(IsKeyDown(static_cast<int32>(Positive))) -
			static_cast<float>(IsKeyDown(static_cast<int32>(Negative)));
	};
	// 캐릭터에는 이동 입력을 주지 않으므로 그 자리에 서 있고, ControlRotation도 그대로라 나오면 원래 시점으로 돌아간다
	const FVector Move(Axis(EKeyCode::W, EKeyCode::S), Axis(EKeyCode::D, EKeyCode::A), Axis(EKeyCode::E, EKeyCode::Q));
	Photo->AddFreeCameraInput(Move, MouseAxisX * LookSensitivity, MouseAxisY * LookSensitivity,
		IsKeyDown(static_cast<int32>(EKeyCode::Shift)));
	MouseAxisX = MouseAxisY = 0.0f;
}

void AMyPlayerController::InputAxis(EGameInputAxis Axis, float Delta)
{
	Super::InputAxis(Axis, Delta);

	if (Axis != EGameInputAxis::MouseWheel || Delta == 0.0f) return;

	if (IsPhotoModeActive())
	{
		GetPhotoModifier(false)->AdjustFocus(Delta / WheelNotch);
	}
	else if (bShowMouseCursor)
	{
		// 휠 위로 = 가까이
		TopDownArmLength = FMath::Clamp(TopDownArmLength - (Delta / WheelNotch) * TopDownZoomPerNotch,
			TopDownMinArmLength, TopDownMaxArmLength);
	}
}

void AMyPlayerController::UpdateCursorModeCamera(float DeltaTime)
{
	AMyCharacter* Character = Cast<AMyCharacter>(GetPawn());
	USpringArmComponent* Arm = Character ? Character->SpringArmComponent : nullptr;
	if (!Arm) return;

	if (bShowMouseCursor)
	{
		if (!bCursorCameraActive)
		{
			// 되돌리는 도중에 다시 켰으면 처음 저장한 3인칭 값을 그대로 둔다
			if (!bRestoringCamera)
			{
				SavedArmLength = Arm->TargetArmLength;
				SavedPitch = ControlRotation.Pitch;
			}
			bCursorCameraActive = true;
			bRestoringCamera = false;
		}
		Arm->TargetArmLength = FMath::FInterpTo(Arm->TargetArmLength, TopDownArmLength, DeltaTime, CameraBlendSpeed);
		ControlRotation.Pitch = FMath::FInterpTo(ControlRotation.Pitch, TopDownPitch, DeltaTime, CameraBlendSpeed);
		return;
	}

	if (bCursorCameraActive)
	{
		bCursorCameraActive = false;
		bRestoringCamera = true;
	}
	if (!bRestoringCamera) return;

	// 커서 모드를 끄면 들어가기 전의 팔 길이와 Pitch로 부드럽게 돌아간다
	Arm->TargetArmLength = FMath::FInterpTo(Arm->TargetArmLength, SavedArmLength, DeltaTime, CameraBlendSpeed);
	ControlRotation.Pitch = FMath::FInterpTo(ControlRotation.Pitch, SavedPitch, DeltaTime, CameraBlendSpeed);
	if (std::abs(Arm->TargetArmLength - SavedArmLength) < 0.01f && std::abs(ControlRotation.Pitch - SavedPitch) < 0.1f)
	{
		Arm->TargetArmLength = SavedArmLength;
		bRestoringCamera = false;
	}
}

UCameraModifier_Photo* AMyPlayerController::GetPhotoModifier(bool bCreate)
{
	APlayerCameraManager* PCM = GetCameraManager();
	if (!PCM) return nullptr;

	auto* Modifier = static_cast<UCameraModifier_Photo*>(
		PCM->FindCameraModifierByClass(UCameraModifier_Photo::StaticClass()));
	if (!Modifier && bCreate)
	{
		Modifier = NewObject<UCameraModifier_Photo>(PCM);
		PCM->AddCameraModifier(Modifier);

		// 뷰파인더는 모디파이어 상태를 매 프레임 직접 읽으므로 여기서 포인터를 들고 있지 않는다.
		// PIE가 끝나면 뷰포트가 위젯을 지운다
		UViewfinderWidget* Viewfinder = NewObject<UViewfinderWidget>();
		Viewfinder->SetOwningWorld(GetWorld());
		Viewfinder->AddToViewport(100);
	}
	return Modifier;
}

bool AMyPlayerController::IsPhotoModeActive()
{
	UCameraModifier_Photo* Photo = GetPhotoModifier(false);
	return Photo && Photo->IsPhotoModeActive();
}

bool AMyPlayerController::HandlePhotoKey(int32 Key)
{
	if (Key == static_cast<int32>(EKeyCode::C))
	{
		if (UCameraModifier_Photo* Photo = GetPhotoModifier(true))
			Photo->TogglePhotoMode();
		return true;
	}

	if (!IsPhotoModeActive()) return false;
	UCameraModifier_Photo* Photo = GetPhotoModifier(false);

	// 위/아래: 조리개를 열고 조인다. 오른쪽/왼쪽: 셔터를 빠르게/느리게
	if (Key == static_cast<int32>(EKeyCode::Up))    { Photo->StepAperture(-1); return true; }
	if (Key == static_cast<int32>(EKeyCode::Down))  { Photo->StepAperture(+1); return true; }
	if (Key == static_cast<int32>(EKeyCode::Right)) { Photo->StepShutter(+1);  return true; }
	if (Key == static_cast<int32>(EKeyCode::Left))  { Photo->StepShutter(-1);  return true; }
	// F: AF를 다시 켜거나 끈다 (휠을 돌리면 MF로 넘어간다)
	if (Key == static_cast<int32>(EKeyCode::F))     { Photo->ToggleAutoFocus(); return true; }
	// G: 자동 노출(AE)과 수동 노출을 바꾼다
	if (Key == static_cast<int32>(EKeyCode::G))     { Photo->ToggleAutoExposure(); return true; }
	// H: 35mm 한 컷(3:2)과 하프 프레임(3:4 세로)을 바꾼다
	if (Key == static_cast<int32>(EKeyCode::H))     { Photo->ToggleHalfFrame(); return true; }

	if (Key == static_cast<int32>(EKeyCode::LButton))
	{
		Photo->TriggerShutter();
		return true;
	}
	// 카메라를 들고 있는 동안 우클릭 공격, 점프, E 슬라이드·R 구르기는 막는다 (Q/E는 카메라 위아래로 쓴다)
	if (Key == static_cast<int32>(EKeyCode::RButton) || Key == static_cast<int32>(EKeyCode::Space) ||
		Key == static_cast<int32>(EKeyCode::E) || Key == static_cast<int32>(EKeyCode::R))
		return true;
	return false;
}

void AMyPlayerController::InputKey(int32 Key, bool bDown)
{
	// Super가 bKeyDown을 갱신하므로, 눌림 순간 판정은 호출 전에 이전 상태를 잡아 둔다
	const bool bJustPressed = bDown && !IsKeyDown(Key);
	Super::InputKey(Key, bDown);

	if (!bJustPressed) return;
	if (HandlePhotoKey(Key)) return;

	// Tab: 커서 모드 토글
	if (Key == static_cast<int32>(EKeyCode::Tab))
	{
		bShowMouseCursor = !bShowMouseCursor;
		KRS_LOG(Info, "[Cursor] {}", bShowMouseCursor ? "On (click to move)" : "Off (mouse look)");
		return;
	}

	// F9: 디버그용 레벨 순환 (터레인 -> 터레인 -> 지형 없는 맵)
	if (Key == static_cast<int32>(EKeyCode::F9))
	{
		static const char* DebugLevels[] = { "TestValley", "SlopeHills", "Street" };
		static int32 DebugLevelIndex = 0;
		DebugLevelIndex = (DebugLevelIndex + 1) % static_cast<int32>(std::size(DebugLevels));
		KRS_LOG(Info, "[LevelDebug] OpenLevel -> {}", DebugLevels[DebugLevelIndex]);
		UGameplayStatics::OpenLevel(GetWorld(), DebugLevels[DebugLevelIndex]);
		return;
	}

	// 커서 모드 좌클릭: 커서 아래 지형 피킹 (공격으로 넘기지 않는다)
	if (Key == static_cast<int32>(EKeyCode::LButton) && bShowMouseCursor)
	{
		FGroundHit Hit;
		// 내 캐릭터 캡슐에 레이가 걸리지 않게 뺀다
		bHasGroundPick = PickGroundUnderCursor(GetWorld(), Hit, GetPawn());
		if (!bHasGroundPick)
		{
			KRS_LOG(Info, "[Pick] Miss");
			return;
		}
		LastGroundPick = Hit;
		KRS_LOG(Info, "[Pick] {} Pos ({:.1f}, {:.1f}) Height {:.1f} Normal ({:.2f}, {:.2f}, {:.2f}) Slope {:.1f}deg {}",
			Hit.Surface == EGroundSurface::Terrain ? "Terrain" : "Mesh",
			Hit.Location.X, Hit.Location.Y, Hit.Location.Z,
			Hit.Normal.X, Hit.Normal.Y, Hit.Normal.Z,
			Hit.SlopeDegrees, Hit.bWalkable ? "Walkable" : "TooSteep");

		OnDestinationPicked.Broadcast(Hit);
		MoveToLocation(Hit.Location);
		return;
	}

	if (Key == static_cast<int32>(EKeyCode::LButton))
	{
		// Kurisu는 좌클릭 잽, 다른 캐릭터는 기존 공격
		if (AKurisuCharacter* Kurisu = Cast<AKurisuCharacter>(GetPawn()))
		{
			Kurisu->Jab();
		}
		else if (AMyCharacter* MyCharacter = Cast<AMyCharacter>(GetPawn()))
		{
			MyCharacter->Attack();
		}
	}

	if (Key == static_cast<int32>(EKeyCode::RButton))
	{
		if (AKurisuCharacter* Kurisu = Cast<AKurisuCharacter>(GetPawn()))
		{
			Kurisu->Punch();
		}
	}

	if (Key == static_cast<int32>(EKeyCode::Space))
	{
		if (AMyCharacter* MyCharacter = Cast<AMyCharacter>(GetPawn()))
		{
			MyCharacter->Jump();
		}
	}

	// Kurisu 슬라이드: E / 구르기: R. Shift(Run)는 캐릭터 Tick이 키 상태를 읽는다
	if (Key == static_cast<int32>(EKeyCode::E))
	{
		if (AKurisuCharacter* Kurisu = Cast<AKurisuCharacter>(GetPawn()))
			Kurisu->Slide();
	}

	if (Key == static_cast<int32>(EKeyCode::R))
	{
		if (AKurisuCharacter* Kurisu = Cast<AKurisuCharacter>(GetPawn()))
			Kurisu->Roll();
	}
}
