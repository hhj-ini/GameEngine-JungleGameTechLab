/**
 * @file FGameApplication.cpp
 * @brief 내보낸 프로젝트의 시작 장면을 에디터 없이 실행하는 게임 애플리케이션입니다.
 * @ingroup Game
 */

#include "FGameApplication.h"
#include "Core/Literals/UnitLiterals.h"
#include "GameReflection.h"
#include "PhysicsRuntimeReflection.h"
#include "TowerDefenseReflection.h"
#include "Core/Base/ErrorHandler.h"
#include "Core/FilePath.h"
#include "Core/Log/Log.h"
#include "Core/Stats.h"
#include "Engine/AHUD.h"
#include "Engine/FWorldContext.h"
#include "Engine/SceneSerializer.h"
#include "Engine/UWorld.h"
#include "Engine/WorldPartition/FCellSerializer.h"

#include <algorithm>

using namespace Core::Literals;

namespace Game {

    DEFINE_LOG_CATEGORY_STATIC(LogGame, Log, All);

    /**
     * @brief Game 모듈의 리플렉션 타입을 등록합니다.
     */
    Game::FGameApplication::FGameApplication() {
        PhysicsRuntime::ReflectionModules::RegisterPhysicsRuntimeTypes();
        TowerDefense::ReflectionModules::RegisterTowerDefenseTypes();
        Game::ReflectionModules::RegisterGameTypes();
    }

    /**
     * @brief 메시지 처리기, 뷰포트, 엔진, 렌더러와 창을 정리합니다.
     */
    Game::FGameApplication::~FGameApplication() {
        Shutdown();
    }

    /**
     * @brief 프로젝트를 초기화하고 창이 닫히거나 월드가 정지할 때까지 프레임 루프를 실행합니다.
     */
    int Game::FGameApplication::Run(const std::filesystem::path& ProjectFile) {
        Core::FString Error{};

        MACAW_LOG(LogGame, Log, "Opening game project '{}'.", Core::FilePath::ToGenericUtf8(ProjectFile));

        if (!Initialize(ProjectFile, Error)) {
            MACAW_LOG(LogGame, Error, "Cannot initialize game project '{}'. {}", Core::FilePath::ToGenericUtf8(ProjectFile), Error);

            return ReportFailure(Error);
        }

        mTimer.Tick();

        WINDOWPLACEMENT windowed{sizeof(WINDOWPLACEMENT)};
        LONG_PTR windowStyle{};
        bool borderless{};
        while (mPlatform.PumpMessages()) {
            const auto* world{mEngine.GetWorld()};
            const bool requested{world && world->GetHUD() && world->GetHUD()->WantsBorderlessWindow()};
            if (requested != borderless) {
                const auto window{mPlatform.GetWindowHandle()};
                if (requested) {
                    MONITORINFO monitor{sizeof(MONITORINFO)};
                    if (GetWindowPlacement(window, &windowed) && GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor)) {
                        windowStyle = GetWindowLongPtrW(window, GWL_STYLE);
                        SetWindowLongPtrW(window, GWL_STYLE, windowStyle & ~WS_OVERLAPPEDWINDOW);
                        const auto& r{monitor.rcMonitor};
                        SetWindowPos(window, nullptr, r.left, r.top, r.right-r.left, r.bottom-r.top, SWP_NOZORDER | SWP_FRAMECHANGED);
                        borderless = true;
                    }
                } else {
                    SetWindowLongPtrW(window, GWL_STYLE, windowStyle);
                    SetWindowPlacement(window, &windowed);
                    SetWindowPos(window, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
                    borderless = false;
                }
            }
            if (mPlatform.IsMinimized()) {
                mPlatform.SetCursorConfined(false);
                mPlatform.GetInput().SetGameInputEnabled(false);
                mTimer.Tick();
                MsgWaitForMultipleObjects(0, nullptr, false, 16, QS_ALLINPUT);

                continue;
            }

            const Core::FScopedStatFrame StatFrame{};
            const Core::FTime DeltaTime{mTimer.Tick()};

            mRenderer.BeginFrame(mPlatform.GetWidth(), mPlatform.GetHeight());

            if (!mViewport->Resize(mPlatform.GetWidth(), mPlatform.GetHeight())) {
                return ReportFailure("Cannot resize the game viewport");
            }

            mPlatform.GetInput().SetGameInputEnabled(true);

			Engine::UWorld* InputWorld{mEngine.GetWorld()};

            if (InputWorld != nullptr && InputWorld->GetPlayState() == Engine::EWorldPlayState::Playing) {
                mGameClient.ProcessInput(mPlatform.GetInput(), DeltaTime.GetBase(), mViewport->GetSize());
            }

            mEngine.Tick(DeltaTime, false);

            Engine::FWorldHandle Replacement{};
            Core::FString TransitionError{};
            const bool SceneChanged{mEngine.ProcessSceneTransition(mEngine.GetWorldHandle(), Replacement, TransitionError)};

            if (SceneChanged && !mGameClient.SetWorld(Replacement)) {
                return ReportFailure("Cannot connect the new game scene");
            }

            if (!TransitionError.empty()) {
                if (SceneChanged && mEngine.GetWorld() == nullptr) {
                    return ReportFailure(TransitionError);
                }

                Core::ErrorHandler::Report("Scene transition", TransitionError, Core::ErrorHandler::EErrorLevel::Warning);
            }

			const Engine::FWorldContext* ActiveContext{mEngine.GetWorldContext(mEngine.GetWorldHandle())};
			const bool LoadingScene{ActiveContext != nullptr && ActiveContext->IsLoadingScene()};
            Engine::UWorld* World{ActiveContext != nullptr ? ActiveContext->GetWorld() : nullptr};

			// 비동기 로딩 중에는 월드가 비어 있어도 로딩 UI 출력을 계속 진행
			if (!LoadingScene) {
				if (World == nullptr || World->GetActiveCamera() == nullptr) {
					return ReportFailure("The game world has no active camera");
				}

				if (World->GetPlayState() == Engine::EWorldPlayState::Stopped) {
					break;
				}
			}

            mEngine.SynchronizeWorld();
            mViewport->Draw();
            mPlatform.SetClientCursorHidden(!LoadingScene && mGameClient.UsesHUDCursor());
            // 게임 중에는 커서가 창 밖으로 나가지 않게 클라이언트 영역에 가둡니다.
            mPlatform.SetCursorConfined(true);

            if (!mRenderer.CopyToBackBuffer(mViewport->GetRenderTarget())) {
                return ReportFailure("Cannot display the game viewport");
            }

            mRenderer.Present();
        }

        Shutdown();

        return 0;
    }

    /**
     * @brief 프로젝트를 열고 창, 렌더러, 엔진을 초기화한 뒤 시작 장면으로 게임 월드를 시작합니다.
     */
    bool Game::FGameApplication::Initialize(const std::filesystem::path& ProjectFile, Core::FString& Error) {
        if (!mProject.Open(ProjectFile, Error)) {
            return false;
        }

        const std::wstring Title{Core::FilePath::FromUtf8(mProject.GetName()).wstring()};

        if (!mPlatform.Create(Title.c_str(), 1280, 720)) {
            Error = "Cannot create the game window";

            return false;
        }

        mRenderer.SetProjectPaths(*mProject.GetAssets(), mProject.GetRootPath() / "Saved/ShaderCache", mProject.UsesForwardShading());
        mEngine.SetProject(&mProject);

        if (!mRenderer.Initialize(mPlatform.GetWindowHandle(), mPlatform.GetWidth(), mPlatform.GetHeight()) || !mEngine.Initialize(&mRenderer)) {
            Error = "Cannot initialize the game renderer or engine";

            return false;
        }

        const Core::FString& Startup{mProject.GetStartupScene()};

        MACAW_LOG(LogGame, Log, "Loading game startup scene '{}'.", Startup);

        const std::filesystem::path ScenePath{mProject.GetAssets()->ResolvePath(Core::FilePath::FromUtf8(Startup), Error)};
        std::unique_ptr<Engine::FWorldContext> Context{};

		if (!ScenePath.empty()) {
			bool HandledPartition{};

			if (!Engine::FCellSerializer::TryLoadPartitionedScene(ScenePath, mProject.GetAssets(), Engine::EWorldType::Game, false, Context, HandledPartition, Error)) {
				if (!HandledPartition) {
					Context = Engine::FSceneSerializer::Load(ScenePath, Error, mProject.GetAssets(), Engine::EWorldType::Game);
				}
			}
		}

        if (Context == nullptr) {
            return false;
        }

        Context->GetWorld()->SetScenePath(Startup);

        if (Context->GetWorld()->GetActiveCamera() == nullptr) {
            Error = "The startup scene requires an active world camera. Set one in the editor and save the scene.";

            return false;
        }


        if (!mEngine.ReplaceWorld(std::move(Context)) || !mGameClient.SetWorld(mEngine.GetWorldHandle()) || !mEngine.GetWorld()->BeginPlay()) {
            Error = "Cannot start the game world";

            return false;
        }

		if (Engine::FWorldContext* ActiveContext{mEngine.GetWorldContext(mEngine.GetWorldHandle())}) {
			ActiveContext->GetTransitionState().mCurrentScenePath = Startup;
		}

        mViewport = std::make_unique<Engine::FSceneViewport>(&mRenderer, &mGameClient);

        MACAW_LOG(LogGame, Log, "Game world started from '{}'.", Startup);

        return true;
    }

    /**
     * @brief 오류를 기록하고 오류 대화상자를 표시합니다.
     */
    int Game::FGameApplication::ReportFailure(const Core::FString& Error) const {
        Core::ErrorHandler::Report("Game", Error, Core::ErrorHandler::EErrorLevel::Error);

        MessageBoxW(mPlatform.GetWindowHandle(), Core::FilePath::FromUtf8(Error).c_str(), L"Cannot Run Game", MB_OK | MB_ICONERROR);

        return 1;
    }

    /**
     * @brief 메시지 처리기, 뷰포트, 엔진, 렌더러와 창을 역순으로 정리합니다.
     */
    void Game::FGameApplication::Shutdown() {
        mPlatform.GetInput().SetGameInputEnabled(false);
        mViewport.reset();
        mGameClient.SetWorld({});
        mEngine.Shutdown();
        mEngine.SetProject(nullptr);
        mRenderer.Shutdown();
        mPlatform.Shutdown();
    }

}
