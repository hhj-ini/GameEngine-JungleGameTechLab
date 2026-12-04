#pragma once

#include "Engine/UI/FWidgetDrawList.h"

namespace Engine {

	// Margin is measured in source pixels. Only the center and the long side of each edge stretch.
	template<class Draw>
	void DrawWidgetImageSlices(const FWidgetRect& Rect, const FVector4& UV, float TextureWidth, float TextureHeight,
	                           float Margin, float Scale, Draw&& DrawSlice) {
		const float Width{TextureWidth * (UV.z - UV.x)};
		const float Height{TextureHeight * (UV.w - UV.y)};
		if (Margin <= 0 || Width <= 0 || Height <= 0) {
			DrawSlice(Rect, UV);
			return;
		}

		const float Cut{std::min({Margin, Width * 0.5f, Height * 0.5f})};
		const float Border{std::min({Cut * Scale, Rect.mWidth * 0.5f, Rect.mHeight * 0.5f})};
		const float X[]{0, Border, Rect.mWidth - Border, Rect.mWidth};
		const float Y[]{0, Border, Rect.mHeight - Border, Rect.mHeight};
		const float U[]{UV.x, UV.x + Cut / TextureWidth, UV.z - Cut / TextureWidth, UV.z};
		const float V[]{UV.y, UV.y + Cut / TextureHeight, UV.w - Cut / TextureHeight, UV.w};
		for (int Row = 0; Row < 3; ++Row) {
			for (int Col = 0; Col < 3; ++Col) {
				if (X[Col + 1] > X[Col] && Y[Row + 1] > Y[Row]) {
					DrawSlice(FWidgetRect{Rect.mX + X[Col], Rect.mY + Y[Row], X[Col + 1] - X[Col], Y[Row + 1] - Y[Row]},
					          FVector4{U[Col], V[Row], U[Col + 1], V[Row + 1]});
				}
			}
		}
	}
}
