#include "Engine/UI/UTextBlock.h"

#include <algorithm>
#include <cmath>

namespace Engine {

	UTextBlock::UTextBlock() = default;

	UTextBlock::~UTextBlock() = default;

	const Core::FString& UTextBlock::GetText() const {
		return mText;
	}

	bool UTextBlock::SetText(const Core::FString& Text) {
		if (Text.find('\0') != Core::FString::npos) {
			return false;
		}

		mText = Text;

		return true;
	}

	float UTextBlock::GetFontSize() const {
		return mFontSize;
	}

	bool UTextBlock::SetFontSize(float FontSize) {
		if (!std::isfinite(FontSize) || FontSize <= 0.0f) {
			return false;
		}

		mFontSize = FontSize;

		return true;
	}

	const Core::FString& UTextBlock::GetFontName() const {
		return mFontName;
	}

	bool UTextBlock::SetFontName(const Core::FString& FontName) {
		// 글꼴 이름은 파일 이름으로 쓰므로 경로 문자를 받지 않습니다.
		const bool Valid{FontName.size() <= 64 && std::all_of(FontName.begin(), FontName.end(), [](char Character) {
			return (Character >= 'A' && Character <= 'Z') || (Character >= 'a' && Character <= 'z') || (Character >= '0' && Character <= '9') || Character == '-' || Character == '_';
		})};

		if (!Valid) {
			return false;
		}

		mFontName = FontName;

		return true;
	}

	const FVector4& UTextBlock::GetColorAndOpacity() const {
		return mColorAndOpacity;
	}

	bool UTextBlock::SetColorAndOpacity(const FVector4& Color) {
		if (!Color.IsFinite()) {
			return false;
		}

		mColorAndOpacity = Color;

		return true;
	}

	Engine::EWidgetHorizontalAlignment UTextBlock::GetHorizontalAlignment() const {
		return mHorizontalAlignment;
	}

	void UTextBlock::SetHorizontalAlignment(Engine::EWidgetHorizontalAlignment Alignment) {
		mHorizontalAlignment = Alignment;
	}

	Engine::EWidgetVerticalAlignment UTextBlock::GetVerticalAlignment() const {
		return mVerticalAlignment;
	}

	void UTextBlock::SetVerticalAlignment(Engine::EWidgetVerticalAlignment Alignment) {
		mVerticalAlignment = Alignment;
	}

	void UTextBlock::CollectDrawCommands(const Engine::FWidgetRect& AllocatedRect, float EffectiveOpacity, Int32 BaseZOrder, Engine::FWidgetDrawList& OutDrawList) const {
		if (!IsRendered() || mText.empty()) {
			return;
		}

		const float FinalAlpha{mColorAndOpacity.w * EffectiveOpacity * GetRenderOpacity()};

		if (FinalAlpha <= 0.0001f) {
			return;
		}

		const FVector4 FinalColor{mColorAndOpacity.x, mColorAndOpacity.y, mColorAndOpacity.z, FinalAlpha};
		OutDrawList.AddText(AllocatedRect, mText, mFontSize, FinalColor, mHorizontalAlignment, mVerticalAlignment, BaseZOrder + GetZOrder(), mFontName);
	}

}
