#pragma once

#include "Core/Math/FVector2.h"
#include "Core/Math/FVector4.h"
#include "Core/Types.h"

#include <algorithm>

namespace Asset {
	class UTexture2D;
}

namespace Engine {

	// 위젯 드로우 커맨드 종류
	enum class EWidgetDrawCommandType : Uint8 {
		SolidRect,
		TexturedRect,
		Text,
		Line
	};

	// 텍스트 수평 정렬 방식
	enum class EWidgetHorizontalAlignment : Uint8 {
		Left,
		Center,
		Right
	};

	// 텍스트 수직 정렬 방식
	enum class EWidgetVerticalAlignment : Uint8 {
		Top,
		Center,
		Bottom
	};

	// 화면 픽셀 좌표 사각형
	struct FWidgetRect {
		float mX{};
		float mY{};
		float mWidth{};
		float mHeight{};

		bool Contains(float PointX, float PointY) const {
			return PointX >= mX && PointX <= mX + mWidth && PointY >= mY && PointY <= mY + mHeight;
		}
	};

	// 렌더러로 전달되는 단일 위젯 드로우 명령
	struct FWidgetDrawCommand {
		Engine::EWidgetDrawCommandType mType{Engine::EWidgetDrawCommandType::SolidRect};
		Int32 mZOrder{};
		Uint32 mSequence{};
		Engine::FWidgetRect mRect{};
		FVector4 mColor{1.0f, 1.0f, 1.0f, 1.0f};
		FVector4 mUVRect{0.0f, 0.0f, 1.0f, 1.0f};
		Asset::UTexture2D* mTexture{};
		Core::FString mText{};
		FVector4 mLineEndpoints{};
		float mLineWidth{};
		float mFontSize{24.0f};
		// 글꼴 이름. Content/Fonts/<이름>.json 아틀라스를 쓰고, 비어 있거나 찾지 못하면 기본 글꼴을 씁니다.
		Core::FString mFontName{};
		Engine::EWidgetHorizontalAlignment mHorizontalAlignment{Engine::EWidgetHorizontalAlignment::Left};
		Engine::EWidgetVerticalAlignment mVerticalAlignment{Engine::EWidgetVerticalAlignment::Center};
	};

	// 한 프레임의 게임 UI 위젯 드로우 명령 목록
	struct FWidgetDrawList {
		void Clear() {
			mCommands.clear();
			mNextSequence = 0u;
		}

		bool IsEmpty() const {
			return mCommands.empty();
		}

		const Core::TArray<Engine::FWidgetDrawCommand>& GetCommands() const {
			return mCommands;
		}

		void ScaleCommandsFrom(Index_t First, float Scale) {
			if (Scale == 1.0f) {
				return;
			}
			for (Index_t Index = First; Index < mCommands.size(); ++Index) {
				auto& Cmd{mCommands[Index]};
				Cmd.mRect.mX *= Scale;
				Cmd.mRect.mY *= Scale;
				Cmd.mRect.mWidth *= Scale;
				Cmd.mRect.mHeight *= Scale;
				Cmd.mFontSize *= Scale;
				Cmd.mLineEndpoints *= Scale;
				Cmd.mLineWidth *= Scale;
			}
		}

		void AddSolidRect(const Engine::FWidgetRect& Rect, const FVector4& Color, Int32 ZOrder) {
			if (Rect.mWidth <= 0.0f || Rect.mHeight <= 0.0f || Color.w <= 0.0001f) {
				return;
			}

			Engine::FWidgetDrawCommand Command{};
			Command.mType = Engine::EWidgetDrawCommandType::SolidRect;
			Command.mZOrder = ZOrder;
			Command.mSequence = mNextSequence++;
			Command.mRect = Rect;
			Command.mColor = Color;
			mCommands.push_back(std::move(Command));
		}

		// 선분을 덮는 영역 중 클립 사각형 안쪽만 그립니다.
		void AddLine(const FVector2& Start, const FVector2& End, float Width, const FWidgetRect& Clip, const FVector4& Color, Int32 ZOrder) {
			const float Margin{Width * 0.5f + 0.5f};
			const float Left{std::max(Clip.mX, std::min(Start.x, End.x) - Margin)};
			const float Top{std::max(Clip.mY, std::min(Start.y, End.y) - Margin)};
			const float Right{std::min(Clip.mX + Clip.mWidth, std::max(Start.x, End.x) + Margin)};
			const float Bottom{std::min(Clip.mY + Clip.mHeight, std::max(Start.y, End.y) + Margin)};
			if (Width <= 0 || Left >= Right || Top >= Bottom) {
				return;
			}

			FWidgetDrawCommand Command{};
			Command.mType = EWidgetDrawCommandType::Line;
			Command.mRect = {Left, Top, Right - Left, Bottom - Top};
			Command.mLineEndpoints = {Start.x, Start.y, End.x, End.y};
			Command.mLineWidth = Width;
			Command.mColor = Color;
			Command.mZOrder = ZOrder;
			Command.mSequence = mNextSequence++;
			mCommands.push_back(std::move(Command));
		}

		void AddTexturedRect(const Engine::FWidgetRect& Rect, Asset::UTexture2D* Texture, const FVector4& UVRect, const FVector4& Color, Int32 ZOrder) {
			if (Rect.mWidth <= 0.0f || Rect.mHeight <= 0.0f || Color.w <= 0.0001f) {
				return;
			}

			Engine::FWidgetDrawCommand Command{};
			Command.mType = Texture != nullptr ? Engine::EWidgetDrawCommandType::TexturedRect : Engine::EWidgetDrawCommandType::SolidRect;
			Command.mZOrder = ZOrder;
			Command.mSequence = mNextSequence++;
			Command.mRect = Rect;
			Command.mColor = Color;
			Command.mUVRect = UVRect;
			Command.mTexture = Texture;
			mCommands.push_back(std::move(Command));
		}

		void AddText(const Engine::FWidgetRect& Rect, const Core::FString& Text, float FontSize, const FVector4& Color, Engine::EWidgetHorizontalAlignment HorizontalAlignment, Engine::EWidgetVerticalAlignment VerticalAlignment, Int32 ZOrder, const Core::FString& FontName = {}) {
			if (Text.empty() || FontSize <= 0.0f || Color.w <= 0.0001f) {
				return;
			}

			Engine::FWidgetDrawCommand Command{};
			Command.mType = Engine::EWidgetDrawCommandType::Text;
			Command.mZOrder = ZOrder;
			Command.mSequence = mNextSequence++;
			Command.mRect = Rect;
			Command.mColor = Color;
			Command.mText = Text;
			Command.mFontSize = FontSize;
			Command.mFontName = FontName;
			Command.mHorizontalAlignment = HorizontalAlignment;
			Command.mVerticalAlignment = VerticalAlignment;
			mCommands.push_back(std::move(Command));
		}

		void SortByZOrder() {
			std::stable_sort(mCommands.begin(), mCommands.end(), [](const Engine::FWidgetDrawCommand& Left, const Engine::FWidgetDrawCommand& Right) {
				if (Left.mZOrder != Right.mZOrder) {
					return Left.mZOrder < Right.mZOrder;
				}

				return Left.mSequence < Right.mSequence;
			});
		}

	private:
		Core::TArray<Engine::FWidgetDrawCommand> mCommands{};
		Uint32 mNextSequence{};
	};

}
