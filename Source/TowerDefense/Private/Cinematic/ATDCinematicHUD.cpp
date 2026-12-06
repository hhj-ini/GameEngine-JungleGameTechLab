#include "TowerDefense/Cinematic/ATDCinematicHUD.h"

#include "TowerDefense/Cinematic/ATDCinematicDirector.h"

#include "Core/Input.h"
#include "Core/Log/Log.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/Audio/FSoundPlayer.h"
#include "Engine/APlayerController.h"
#include "Engine/UI/UButton.h"
#include "Engine/UI/UImage.h"
#include "Engine/UI/UPanelWidget.h"
#include "Engine/UI/UTextBlock.h"
#include "Engine/UI/UUserWidget.h"
#include "Engine/ULevel.h"
#include "Engine/UWorld.h"

#include <algorithm>
#include <random>

namespace TowerDefense {

    DEFINE_LOG_CATEGORY_STATIC(LogCinematicHUD, Log, All);

    namespace {
        /** @brief UTF-8 글에서 Offset 다음 글자가 끝나는 바이트 위치입니다. 한글 한 글자는 3바이트라 1바이트씩 자르면 깨집니다. */
        std::size_t NextCharEnd(const Core::FString& Text, std::size_t Offset) {
            if (Offset >= Text.size()) {
                return Text.size();
            }
            const auto Lead{static_cast<unsigned char>(Text[Offset])};
            const std::size_t Length{Lead < 0x80 ? 1u : (Lead >> 5) == 0x6 ? 2u : (Lead >> 4) == 0xE ? 3u : 4u};
            return std::min(Text.size(), Offset + Length);
        }

        /** @brief Current를 Target 쪽으로 Step만큼 옮깁니다. */
        float MoveToward(float Current, float Target, float Step) {
            return Current < Target ? std::min(Target, Current + Step) : std::max(Target, Current - Step);
        }
    }

    void ATDCinematicHUD::BeginPlay() {
        Engine::AGameHUD::BeginPlay();

        Engine::UUserWidget* Widget{AddWidgetFromAsset("UI/Cinematic.masset")};
        auto* Panel{Widget != nullptr ? CoreUObject::Cast<Engine::UPanelWidget>(Widget->GetRootWidget()) : nullptr};

        if (Panel == nullptr) {
            MACAW_LOG(LogCinematicHUD, Warning, "Cannot load the UI/Cinematic.masset widget tree.");
            return;
        }

        mRootPanel = CoreUObject::MakeObjectRef(Panel);
        ClearText();
        SetText("Title", "");
        // 맵이 열리자마자 검은 화면에서 시작합니다. 감독이 0초에 Fade 0을 보내면 밝아집니다.
        SetOpacity("Fade", mFade);
        SetOpacity("Flash", 0.0f);
        SetOpacity("Static", 0.0f);

        // 건너뛰기 버튼: 언리얼 UButton::OnClicked에 함수를 묶는 것과 같습니다.
        if (auto* Skip{CoreUObject::Cast<Engine::UButton>(FindWidget("SkipButton"))}) {
            // 마우스를 올리면 금색 테두리 느낌으로 밝아집니다. (위젯 에셋에는 기본 색만 저장돼서 여기서 정함)
            Skip->SetHoveredColor({0.55f, 0.42f, 0.12f, 0.95f});
            Skip->SetPressedColor({0.35f, 0.27f, 0.08f, 1.0f});
            Skip->GetOnClicked().Add([this]() { SkipCinematic(); });
        }
        // 버튼을 누를 수 있게 마우스 커서를 보이게 합니다.
        if (Engine::UWorld* World{GetWorld()}) {
            if (Engine::APlayerController* Controller{World->GetFirstPlayerController()}) {
                Controller->SetShowMouseCursor(true);
            }
        }
    }

    void ATDCinematicHUD::Tick(float DeltaTime) {
        Engine::AGameHUD::Tick(DeltaTime);
        mTime += DeltaTime;

        UpdateTyping(DeltaTime);

        mFade = MoveToward(mFade, mFadeTarget, mFadeSpeed * DeltaTime);
        SetOpacity("Fade", mFade);

        // 레터박스: 위아래 띠가 화면 높이의 12%까지 0.5초 동안 들어옵니다.
        mLetterbox = MoveToward(mLetterbox, mLetterboxTarget, 2.0f * DeltaTime);
        const float Bar{0.12f * mLetterbox};
        if (auto* Top{FindWidget("LetterTop")}) {
            Top->SetAnchors({0.0f, 0.0f}, {1.0f, Bar});
        }
        if (auto* Bottom{FindWidget("LetterBottom")}) {
            Bottom->SetAnchors({0.0f, 1.0f - Bar}, {1.0f, 1.0f});
        }

        mFlash = MoveToward(mFlash, 0.0f, mFlashSpeed * DeltaTime);
        SetOpacity("Flash", mFlash);

        // TV 노이즈: 노이즈 그림의 절반 크기 창을 매 프레임 아무 데로나 옮겨 지지직거리게 보입니다.
        mStatic = std::max(0.0f, mStatic - DeltaTime);
        SetOpacity("Static", mStatic > 0.0f ? 0.85f : 0.0f);
        if (mStatic > 0.0f) {
            static std::mt19937 Random{7};
            std::uniform_real_distribution<float> Offset{0.0f, 0.5f};
            if (auto* Image{CoreUObject::Cast<Engine::UImage>(FindWidget("Static"))}) {
                const float U{Offset(Random)}, V{Offset(Random)};
                Image->SetUVRect({U, V, U + 0.5f, V + 0.5f});
            }
        }

        // 가운데 큰 글자: 시간이 다 되면 지웁니다. 처음 0.2초는 1.4배에서 1배로 줄어드는 대신 불투명도로 들어옵니다.
        if (mTitle > 0.0f) {
            mTitle = std::max(0.0f, mTitle - DeltaTime);
            SetOpacity("Title", std::min(1.0f, mTitle * 4.0f));
        }
    }

    bool ATDCinematicHUD::HandleMenuKeys(const Core::FInput& Input) {
        using K = Core::EKey;
        // 마우스는 화면 아무 데나가 아니라 건너뛰기 버튼을 눌렀을 때만 건너뜁니다(실수로 클릭해도 컷신이 안 끊기게).
        if (!Input.WasPressed(K::Escape) && !Input.WasPressed(K::Space) && !Input.WasPressed(K::Enter)) {
            return false;
        }
        return SkipCinematic();
    }

    bool ATDCinematicHUD::SkipCinematic() {
        // 맵에 놓인 감독을 찾아 건너뛰기를 부탁합니다.
        if (Engine::UWorld* World{GetWorld()}) {
            for (const Engine::ULevel* Level : World->GetActiveLevels()) {
                if (Level == nullptr) {
                    continue;
                }
                for (const auto& Actor : Level->GetActors()) {
                    if (auto* Director{CoreUObject::Cast<TowerDefense::ATDCinematicDirector>(Actor.get())}) {
                        Director->RequestSkip();
                        return true;
                    }
                }
            }
        }
        return false;
    }

    void ATDCinematicHUD::ShowCaption(const Core::FString& Text, const Core::FString& TypeSound) {
        mTypeWidget = "Caption";
        mTypeTarget = Text;
        mTypeSound = TypeSound;
        mTypeShown = 0;
        mTypeTimer = 0.0f;
        mTypeCount = 0;
        SetText("Caption", "");
    }

    void ATDCinematicHUD::ShowDialogue(const Core::FString& Speaker, const Core::FString& Text, const Core::FString& TypeSound) {
        SetText("Speaker", Speaker);
        SetOpacity("DialogueBorder", 1.0f);
        SetOpacity("DialogueBox", 0.92f);
        mTypeWidget = "DialogueText";
        mTypeTarget = Text;
        mTypeSound = TypeSound;
        mTypeShown = 0;
        mTypeTimer = 0.0f;
        mTypeCount = 0;
        SetText("DialogueText", "");
    }

    void ATDCinematicHUD::ClearText() {
        mTypeTarget.clear();
        mTypeWidget.clear();
        SetText("Caption", "");
        SetText("Speaker", "");
        SetText("DialogueText", "");
        SetOpacity("DialogueBorder", 0.0f);
        SetOpacity("DialogueBox", 0.0f);
    }

    void ATDCinematicHUD::SetFade(float Target, float Duration) {
        mFadeTarget = std::clamp(Target, 0.0f, 1.0f);
        mFadeSpeed = Duration > 0.0f ? std::max(0.01f, std::abs(mFadeTarget - mFade)) / Duration : 1000.0f;
    }

    void ATDCinematicHUD::SetLetterbox(bool Enabled) {
        mLetterboxTarget = Enabled ? 1.0f : 0.0f;
    }

    void ATDCinematicHUD::Flash(float Duration) {
        mFlash = 1.0f;
        mFlashSpeed = 1.0f / std::max(0.05f, Duration);
    }

    void ATDCinematicHUD::ShowStatic(float Duration) {
        mStatic = Duration;
    }

    void ATDCinematicHUD::ShowTitle(const Core::FString& Text, float Duration) {
        SetText("Title", Text);
        mTitle = Duration;
        SetOpacity("Title", 1.0f);
    }

    Engine::UWidget* ATDCinematicHUD::FindWidget(const Core::FString& Name) const {
        if (const auto* Panel{mRootPanel.Get()}) {
            for (const auto& Child : Panel->GetChildren()) {
                if (Child->GetName() == Name) {
                    return Child.get();
                }
            }
        }
        return nullptr;
    }

    void ATDCinematicHUD::SetText(const Core::FString& Name, const Core::FString& Text) {
        if (auto* Label{CoreUObject::Cast<Engine::UTextBlock>(FindWidget(Name))}) {
            Label->SetText(Text);
        }
    }

    void ATDCinematicHUD::SetOpacity(const Core::FString& Name, float Opacity) {
        if (auto* Widget{FindWidget(Name)}) {
            Widget->SetRenderOpacity(Opacity);
        }
    }

    void ATDCinematicHUD::UpdateTyping(float DeltaTime) {
        if (mTypeWidget.empty() || mTypeShown >= mTypeTarget.size()) {
            return;
        }

        mTypeTimer += DeltaTime;
        while (mTypeTimer >= TypeInterval && mTypeShown < mTypeTarget.size()) {
            mTypeTimer -= TypeInterval;
            const std::size_t Start{mTypeShown};
            mTypeShown = NextCharEnd(mTypeTarget, mTypeShown);

            // 공백·줄바꿈이 아닌 글자 2개마다 한 번 타자 소리(0.08초)를 냅니다. 끊고 들어가는 종류(Reply)라 앞 소리가 남아 있어도 새 글자 소리가 납니다.
            const char Lead{mTypeTarget[Start]};
            if (Lead != ' ' && Lead != '\n' && (mTypeCount++ % 2) == 0 && !mTypeSound.empty()) {
                Engine::FSoundPlayer::PlaySound2D(GetWorld(), mTypeSound, 0.6f, Engine::ESoundKind::Reply);
            }
        }
        SetText(mTypeWidget, mTypeTarget.substr(0, mTypeShown));
    }

}
