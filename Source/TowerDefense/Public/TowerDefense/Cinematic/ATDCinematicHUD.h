#pragma once

#include "Core/ReflectionMacros.h"
#include "CoreUObject/TObjectRef.h"
#include "Engine/AGameHUD.h"
#include "ATDCinematicHUD.generated.h"

namespace Engine {
    class UImage;
    class UPanelWidget;
    class UTextBlock;
    class UWidget;
}

namespace TowerDefense {

    /**
     * @brief 컷신 맵의 화면 위 글자·효과입니다. UI/Cinematic.masset 위젯을 띄우고 감독(ATDCinematicDirector)이 부르는 대로 바꿉니다.
     * @details 언리얼에서는 UMG 위젯 + 위젯 애니메이션으로 하는 일입니다. 여기서는 값 몇 개(페이드·레터박스·섬광)를 Tick마다 목표값으로 옮깁니다.
     *          타자기 효과: 0.04초마다 한 글자씩 보이고, 공백이 아닌 글자 2개마다 소리를 냅니다. 예: "수료 자격" 5글자 → 0.2초, 소리 2번.
     */
    UCLASS()
    class ATDCinematicHUD : public Engine::AGameHUD {
        GENERATED_BODY()

    public:
        void BeginPlay() override;

        void Tick(float DeltaTime) override;

        bool HandleMenuKeys(const Core::FInput& Input) override;

        void ShowCaption(const Core::FString& Text, const Core::FString& TypeSound);

        void ShowDialogue(const Core::FString& Speaker, const Core::FString& Text, const Core::FString& TypeSound);

        void ClearText();

        /** @brief 검은 화면 불투명도를 Target(0~1)으로 Duration초 동안 옮깁니다. */
        void SetFade(float Target, float Duration = 0.5f);

        void SetLetterbox(bool Enabled);

        void Flash(float Duration);

        void ShowStatic(float Duration);

        void ShowTitle(const Core::FString& Text, float Duration);

    private:
        /** @brief 맵의 감독(ATDCinematicDirector)에게 건너뛰기를 부탁합니다. 버튼 클릭과 ESC·스페이스·엔터가 함께 씁니다. */
        bool SkipCinematic();

        Engine::UWidget* FindWidget(const Core::FString& Name) const;

        void SetText(const Core::FString& Name, const Core::FString& Text);

        void SetOpacity(const Core::FString& Name, float Opacity);

        void UpdateTyping(float DeltaTime);

    private:
        CoreUObject::TObjectRef<Engine::UPanelWidget> mRootPanel{};

        // 타자기: 보여줄 전체 글(UTF-8)과 지금까지 보인 바이트 수
        Core::FString mTypeTarget{};
        Core::FString mTypeWidget{};
        Core::FString mTypeSound{};
        std::size_t mTypeShown{};
        float mTypeTimer{};
        Int32 mTypeCount{};

        float mFade{1.0f};
        float mFadeTarget{1.0f};
        float mFadeSpeed{2.0f};
        float mLetterbox{};
        float mLetterboxTarget{};
        float mFlash{};
        float mFlashSpeed{4.0f};
        float mStatic{};
        float mTitle{};
        float mTime{};

        static constexpr float TypeInterval{0.04f};
    };

}
