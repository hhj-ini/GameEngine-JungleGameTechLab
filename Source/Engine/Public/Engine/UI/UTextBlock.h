#pragma once

#include "Core/Math/FVector4.h"
#include "Core/ReflectionMacros.h"
#include "Core/Types.h"
#include "Engine/UI/UWidget.h"
#include "UTextBlock.generated.h"

namespace Engine {

	// 화면에 문자열을 출력하는 텍스트 위젯
	UCLASS()
	class UTextBlock : public Engine::UWidget {
		GENERATED_BODY()

	public:
		UTextBlock();
		~UTextBlock() override;

	public:
		const Core::FString& GetText() const;
		bool SetText(const Core::FString& Text);

		float GetFontSize() const;
		bool SetFontSize(float FontSize);

		// Content/Fonts/<이름>.json 아틀라스의 이름입니다. 비우면 기본 글꼴을 씁니다.
		const Core::FString& GetFontName() const;
		bool SetFontName(const Core::FString& FontName);

		const FVector4& GetColorAndOpacity() const;
		bool SetColorAndOpacity(const FVector4& Color);

		Engine::EWidgetHorizontalAlignment GetHorizontalAlignment() const;
		void SetHorizontalAlignment(Engine::EWidgetHorizontalAlignment Alignment);

		Engine::EWidgetVerticalAlignment GetVerticalAlignment() const;
		void SetVerticalAlignment(Engine::EWidgetVerticalAlignment Alignment);

		void CollectDrawCommands(const Engine::FWidgetRect& AllocatedRect, float EffectiveOpacity, Int32 BaseZOrder, Engine::FWidgetDrawList& OutDrawList) const override;

	private:
		UPROPERTY(Edit, Serialize, Category = "Content", Getter = GetText, Setter = SetText)
		Core::FString mText{};

		UPROPERTY(Edit, Serialize, Category = "Appearance", Getter = GetFontSize, Setter = SetFontSize)
		float mFontSize{24.0f};

		UPROPERTY(Edit, Serialize, Category = "Appearance", Getter = GetFontName, Setter = SetFontName)
		Core::FString mFontName{};

		FVector4 mColorAndOpacity{1.0f, 1.0f, 1.0f, 1.0f};
		Engine::EWidgetHorizontalAlignment mHorizontalAlignment{Engine::EWidgetHorizontalAlignment::Left};
		Engine::EWidgetVerticalAlignment mVerticalAlignment{Engine::EWidgetVerticalAlignment::Center};
	};

}
