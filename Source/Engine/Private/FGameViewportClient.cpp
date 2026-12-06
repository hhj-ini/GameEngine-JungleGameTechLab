/**
 * @file FGameViewportClient.cpp
 * @brief 실행 월드의 활성 카메라 선택과 입력·뷰포트 갱신에 대한 구현입니다.
 * @ingroup Engine
 */

#include "Engine/FGameViewportClient.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/AActor.h"
#include "Engine/AHUD.h"
#include "Engine/APlayerController.h"
#include "Engine/Component/UShapeComponent.h"
#include "Engine/Engine.h"
#include "Engine/FWorldContext.h"
#include "Engine/Subsystem/ULoadingScreenSubsystem.h"
#include "Engine/UGameInstance.h"
#include "Engine/ULevel.h"
#include "Engine/UWorld.h"
#include "Engine/UWorldSettings.h"
#include "Engine/Component/UCameraComponent.h"
#include "Engine/APlayerCameraManager.h"
#include "Engine/FSceneViewport.h"
#include "Core/Input.h"
#include "Core/Math/FRay.h"
#include "Engine/FSceneViewFamily.h"
#include "Engine/FPrimitiveDrawInterface.h"
#include "Engine/Navigation/UNavigationSystem.h"
#include "Engine/PhysicsBodyDrawing.h"
#include "RenderCore/IRendererModule.h"

#include <algorithm>

namespace Engine {

    /**
     * @brief 전달받은 설정과 의존성으로 FGameViewportClient의 초기 상태를 구성합니다.
     */
    Engine::FGameViewportClient::FGameViewportClient(Engine::UEngine* Engine)
		: mEngine{Engine} {
    }

    /**
     * @brief 엔진에서 월드 핸들을 검증하고 실행 뷰포트의 대상을 교체합니다.
     */
    bool Engine::FGameViewportClient::SetWorld(Engine::FWorldHandle World) {
		if (World.IsValid()) {
			const Engine::FWorldContext* Context{mEngine != nullptr ? mEngine->GetWorldContext(World) : nullptr};

			if (Context == nullptr) {
				return false;
			}

			const Engine::EWorldType TargetType{Context->GetWorldType()};

			if (TargetType != Engine::EWorldType::Game && TargetType != Engine::EWorldType::PIE) {
				return false;
			}
		}

        mWorld = World;
        mHasPresentedView = false;
        mHUDOwnsPress = false;
        mWorldDragButton = Core::EKey::None;

        return true;
    }

    /**
     * @brief 이 클라이언트가 그리는 월드의 핸들을 반환합니다.
     */
    Engine::FWorldHandle Engine::FGameViewportClient::GetWorldHandle() const {
        return mWorld;
    }

    /**
     * @brief 실행 월드의 활성 카메라로 뷰포트 크기에 맞는 장면 뷰를 계산합니다.
     */
    bool Engine::FGameViewportClient::CalcSceneView(const FVector2& Size, Engine::FSceneView& View) const {
        const Engine::UWorld* World{mEngine != nullptr ? mEngine->GetWorld(mWorld) : nullptr};
        const Engine::APlayerCameraManager* CameraManager{World != nullptr ? World->GetPlayerCameraManager() : nullptr};

        if (CameraManager != nullptr && CameraManager->HasCameraCache()) {
            return CameraManager->GetCameraCacheView().CalcSceneView(Size, View);
        }

        const Engine::UCameraComponent* Camera{World != nullptr ? World->GetActiveCamera() : nullptr};

        return Camera != nullptr && Camera->GetCameraView(Size, View);
    }

    void Engine::FGameViewportClient::SetDepthOfFieldShowFlag(bool Enabled) {
        mShowDepthOfField = Enabled;
    }

    void Engine::FGameViewportClient::SetMovementPathsShowFlag(bool Enabled, float LineThickness) {
        mMovementPathLineThickness = Enabled ? LineThickness : 0.0f;
    }

    void Engine::FGameViewportClient::SetPhysicsBodiesView(bool Enabled, float LineThickness) {
        mPhysicsBodyLineThickness = Enabled ? LineThickness : 0.0f;
    }

	void Engine::FGameViewportClient::SetWorldPartitionCellsView(bool Enabled) {
		mShowWorldPartitionCells = Enabled;
	}

    void Engine::FGameViewportClient::SetGameShapesView(bool Enabled) {
        mShowGameShapes = Enabled;
    }

    /**
     * @brief 게임 뷰포트가 커서를 표시하고 UI 입력을 받는지 확인합니다.
     */
    bool FGameViewportClient::UsesVisiblePointer() const {
        const UWorld* World{mEngine != nullptr ? mEngine->GetWorld(mWorld) : nullptr};
        const APlayerController* Controller{World != nullptr ? World->GetFirstPlayerController() : nullptr};

        return Controller != nullptr
            && Controller->ShouldShowMouseCursor()
            && Controller->GetInputMode() != EPlayerInputMode::GameOnly;
    }

    bool FGameViewportClient::UsesHUDCursor() const {
        const UWorld* World{mEngine != nullptr ? mEngine->GetWorld(mWorld) : nullptr};
        const AHUD* Hud{World != nullptr ? World->GetHUD() : nullptr};
        return Hud != nullptr && World->GetPlayState() == EWorldPlayState::Playing && Hud->DrawsMouseCursor() && UsesVisiblePointer();
    }

    /**
     * @brief 창의 포인터 위치를 기준으로 뷰포트에 입력을 전달합니다.
     */
    void FGameViewportClient::ProcessInput(const Core::FInput& Input, float DeltaTime, const FVector2& Size) {
        const FVector2 Pointer{Input.GetMousePosition()};
        const bool Inside{Pointer.x >= 0 && Pointer.y >= 0 && Pointer.x < Size.x && Pointer.y < Size.y};

        ProcessInput(Input, DeltaTime, Size, Pointer, Inside);
    }

    /** @brief 뷰포트 좌표를 기준으로 HUD와 월드에 입력을 전달합니다. */
    void FGameViewportClient::ProcessInput(const Core::FInput& Input, float DeltaTime, const FVector2& Size, const FVector2& Pointer, bool PointerInside) {
        UWorld* World{mEngine != nullptr ? mEngine->GetWorld(mWorld) : nullptr};

        if (World == nullptr) {
            return;
        }

        AHUD* Hud{World->GetHUD()};
        APlayerController* Controller{World->GetFirstPlayerController()};
        const bool RouteUI{Hud != nullptr && (Controller == nullptr
            || Controller->ShouldShowMouseCursor()
            || Controller->GetInputMode() != EPlayerInputMode::GameOnly)};

        const bool Active{Input.IsGameInputEnabled() && !Input.LostFocusThisFrame()};
        const FVector2 Outside{-1.0e8f, -1.0e8f};
        const FVector2 HudPoint{Active && PointerInside ? Pointer : Outside};

        bool OverHUD{};
        bool BlockPointer{!Active || !PointerInside || mHUDOwnsPress};

        const bool MenuWasOpen{RouteUI && Hud->IsGameMenuOpen()};
        const bool HandledKey{RouteUI && Active && Hud->HandleMenuKeys(Input)};
        if (RouteUI) {
            OverHUD = Hud->HandlePointerMove(HudPoint, Size);

            if (Active && PointerInside && mWorldDragButton != Core::EKey::MouseMiddle && Input.WasPressed(Core::EKey::MouseLeft)) {
                mHUDOwnsPress = Hud->HandlePointerDown(Pointer, Size);
            }

            BlockPointer |= mHUDOwnsPress || OverHUD;

            if (mHUDOwnsPress && (!Active
                || Input.WasReleased(Core::EKey::MouseLeft)
                || !Input.IsDown(Core::EKey::MouseLeft))) {
                Hud->HandlePointerUp(Input.WasReleased(Core::EKey::MouseLeft) ? HudPoint : Outside, Size);
                mHUDOwnsPress = false;
            }
        }

        if (HandledKey || MenuWasOpen || (RouteUI && Hud->IsGameMenuOpen())) {
            Core::FInput empty;
            empty.SetGameInputEnabled(false);
            World->Input(empty, DeltaTime, nullptr, nullptr, Size);
            mWorldDragButton = Core::EKey::None;
            return;
        }

        if (!UsesVisiblePointer()) {
            mWorldDragButton = Core::EKey::None;
            World->Input(Input, DeltaTime, nullptr, nullptr, Size);
            return;
        }

        Core::FInput Routed{Input};
        Routed.SetMousePosition(Pointer, false);

        const bool WorldActive{Active && Controller->GetInputMode() != EPlayerInputMode::UIOnly && Size.x > 0 && Size.y > 0};
        constexpr auto Game{Core::EInputRoute::Game};
        const bool ContinueDrag{WorldActive && mWorldDragButton != Core::EKey::None
            && !Input.WasPressed(mWorldDragButton, Game)
            && (Input.IsDown(mWorldDragButton, Game) || Input.WasReleased(mWorldDragButton, Game))};
        if (!ContinueDrag) {
            mWorldDragButton = Core::EKey::None;
        }

        if (BlockPointer || !WorldActive || mWorldDragButton == Core::EKey::MouseMiddle) {
            Routed.SuppressGamePointer(mWorldDragButton);
        }
        if (!WorldActive || (BlockPointer && !ContinueDrag)) {
            // 포커스가 남아 있는 동안 창 밖이나 창 끝 픽셀에서는 스크롤 방향만 제공하고 클릭과 피킹은 막습니다.
            // 커서를 창 안에 가두면 창 밖으로 나갈 수 없으므로, HUD가 덮은 끝 픽셀에 닿은 것도 밖으로 민 것으로 봅니다.
            if (WorldActive && !mHUDOwnsPress && !Input.IsDown(Core::EKey::MouseLeft)
                && !Input.IsDown(Core::EKey::MouseMiddle) && !Input.WasReleased(Core::EKey::MouseLeft)
                && !Input.WasReleased(Core::EKey::MouseMiddle) && Pointer.x > -1.0e8f && Pointer.y > -1.0e8f) {
                const float X{Pointer.x < 1.0f ? -1.0f : (Pointer.x >= Size.x - 1.0f ? 1.0f : 0.0f)};
                const float Y{Pointer.y < 1.0f ? -1.0f : (Pointer.y >= Size.y - 1.0f ? 1.0f : 0.0f)};
                Routed.SetOutsideViewportDirection({X, Y});
            }
            World->Input(Routed, DeltaTime, nullptr, nullptr, Size);
            return;
        }

        // 전장에서 시작한 드래그는 HUD 위와 창 밖에서도 뷰포트 경계까지 이어집니다.
        const FVector2 Pixel{std::clamp(Pointer.x, 0.0f, Size.x), std::clamp(Pointer.y, 0.0f, Size.y)};
        Routed.SetMousePosition(Pixel, false);
        if (mHasPresentedView && (mPresentedView.mSize.x != Size.x || mPresentedView.mSize.y != Size.y)) {
            mHasPresentedView = CalcSceneView(Size, mPresentedView);
        }

        FRay Ray{};
        const bool CanUseRay{!BlockPointer || mWorldDragButton == Core::EKey::MouseMiddle};
        const bool HasRay{CanUseRay && mHasPresentedView && mPresentedView.Deproject(Pixel, Ray)};
        if (HasRay && !ContinueDrag) {
            if (Input.WasPressed(Core::EKey::MouseLeft, Game)) {
                mWorldDragButton = Core::EKey::MouseLeft;
            } else if (Input.WasPressed(Core::EKey::MouseMiddle, Game)) {
                mWorldDragButton = Core::EKey::MouseMiddle;
            }
        }
        if (!Input.IsDown(mWorldDragButton, Game)) {
            mWorldDragButton = Core::EKey::None;
        }

        const bool HasPointerView{HasRay || (ContinueDrag && mHasPresentedView)};
        World->Input(Routed, DeltaTime, HasRay ? &Ray : nullptr, HasPointerView ? &mPresentedView : nullptr, Size);
    }

    /**
     * @brief 뷰포트 또는 패널의 현재 내용을 그립니다.
     */
    void Engine::FGameViewportClient::Draw(Engine::FSceneViewport* Viewport) {
		if (Viewport == nullptr || mEngine == nullptr) {
			return;
		}

		RenderCore::IRendererModule* Renderer{mEngine->GetRenderer()};
		Engine::FRenderTarget* Target{Viewport->GetRenderTarget()};
		const FVector2 ViewportSize{Viewport->GetSize()};

		if (Renderer == nullptr || Target == nullptr || ViewportSize.x <= 0.0f || ViewportSize.y <= 0.0f) {
			return;
		}

		Engine::FWorldContext* Context{mEngine->GetWorldContext(mWorld)};
		Engine::UWorld* World{Context != nullptr ? Context->GetWorld() : nullptr};
		Engine::FSceneView View{};
		const bool CanRenderScene{World != nullptr && World->GetScene() != nullptr && CalcSceneView(ViewportSize, View)};

		mHasPresentedView = CanRenderScene;

		if (CanRenderScene) {
			mPresentedView = View;
		}

		// 씬과 카메라가 모두 유효할 때만 월드 패스를 실행하고 아니면 배경을 초기화
		if (CanRenderScene) {
			Engine::FSceneViewFamily Family{World->GetScene(), Target, View, nullptr};
			Engine::FPrimitiveDrawInterface DrawInterface{};
			Family.mShowFlags.mDepthOfField = mShowDepthOfField;
			Family.mShowFlags.mMovementPaths = mMovementPathLineThickness > 0.0f;

			if (mPhysicsBodyLineThickness > 0.0f) {
				Engine::PhysicsBodyDrawing::DrawWorldBodies(DrawInterface, *World, mPhysicsBodyLineThickness);
				Family.mEditorElements = &DrawInterface;
				Family.mViewMode = Engine::EViewMode::PhysicsBodies;
			} else {
				if (mShowWorldPartitionCells) {
					Family.mViewMode = Engine::EViewMode::WorldPartitionCells;

					if (const Engine::UWorldSettings* WorldSettings{World->GetWorldSettings()}) {
						Family.mWorldPartitionGridOrigin = WorldSettings->GetWorldPartitionGridOrigin();
						Family.mWorldPartitionCellSize = WorldSettings->GetWorldPartitionCellSize();
					}
				}

				// 인게임 표시가 허용된 볼륨 셰이프의 와이어프레임 선을 수집합니다. 에디터 PIE에서만 켜며 게임 빌드는 건너뜁니다.
				bool HasVisibleGameShapes{};

				if (mShowGameShapes) {
					for (const Engine::ULevel* Level : World->GetActiveLevels()) {
						if (Level == nullptr) {
							continue;
						}

						for (const auto& Actor : Level->GetActors()) {
							if (Actor == nullptr || Actor->IsPendingDestroy() || !Actor->IsVisible()) {
								continue;
							}

							for (const auto& Component : Actor->GetComponents()) {
								if (const Engine::UShapeComponent* Shape{CoreUObject::Cast<Engine::UShapeComponent>(Component.get())}) {
									if (!Shape->IsHiddenInGame()) {
										Shape->DrawDebug(DrawInterface);
										HasVisibleGameShapes = true;
									}
								}
							}
						}
					}
				}

				if (HasVisibleGameShapes) {
					Family.mEditorElements = &DrawInterface;
					Family.mShowFlags.mLightIcons = false;
					Family.mShowFlags.mFogIcons = false;
				}
			}

			if (const auto* NavigationSystem{Family.mShowFlags.mMovementPaths ? World->GetSubsystem<Engine::UNavigationSystem>() : nullptr}; NavigationSystem != nullptr) {
				NavigationSystem->DrawMovementPaths(DrawInterface, mMovementPathLineThickness);
				if (Family.mEditorElements == nullptr && !DrawInterface.GetLines().empty()) {
					Family.mEditorElements = &DrawInterface;
					Family.mShowFlags.mLightIcons = false;
					Family.mShowFlags.mFogIcons = false;
				}
			}

			Renderer->BeginRenderingViewFamily(Family);
		} else {
			Renderer->ClearViewportRenderTarget(Target);
		}

		// 월드 유무와 무관하게 뷰포트 UI 드로우 명령을 수집해 출력
		mWidgetDrawList.Clear();

		if (World != nullptr) {
			if (const Engine::AHUD* Hud{World->GetHUD()}) {
				Hud->CollectHUDDrawCommands(mWidgetDrawList, ViewportSize, CanRenderScene ? &View : nullptr);
			}
		}

		const Engine::UGameInstance* GameInstance{Context != nullptr ? Context->GetGameInstance() : nullptr};
		const Engine::ULoadingScreenSubsystem* LoadingScreen{GameInstance != nullptr ? GameInstance->GetSubsystem<Engine::ULoadingScreenSubsystem>() : nullptr};

		if (LoadingScreen != nullptr) {
			LoadingScreen->CollectLoadingDrawCommands(mWidgetDrawList, ViewportSize);
		}

		if (!mWidgetDrawList.IsEmpty()) {
			mWidgetDrawList.SortByZOrder();
			Renderer->RenderViewportUI(Target, mWidgetDrawList, ViewportSize);
		}
    }

}
