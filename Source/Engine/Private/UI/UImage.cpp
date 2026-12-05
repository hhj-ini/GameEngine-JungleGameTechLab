#include "Engine/UI/UImage.h"
#include "Engine/UI/WidgetImageSlices.h"
#include "Asset/UTexture2D.h"
#include "CoreUObject/Reflection/Cast.h"

namespace Engine {

	UImage::UImage() = default;

	UImage::~UImage() = default;

	const FVector4& UImage::GetColorAndOpacity() const {
		return mColorAndOpacity;
	}

	bool UImage::SetColorAndOpacity(const FVector4& Color) {
		if (!Color.IsFinite()) {
			return false;
		}

		mColorAndOpacity = Color;

		return true;
	}

	Asset::UTexture2D* UImage::GetTexture() const {
		return CoreUObject::Cast<Asset::UTexture2D>(mTexture.Get());
	}

	void UImage::SetTexture(Asset::UTexture2D* Texture) {
		mTexture = Texture;
	}

	const FVector4& UImage::GetUVRect() const {
		return mUVRect;
	}

	void UImage::SetUVRect(const FVector4& UVRect) {
		if (UVRect.IsFinite()) {
			mUVRect = UVRect;
		}
	}

	void UImage::CollectDrawCommands(const Engine::FWidgetRect& AllocatedRect, float EffectiveOpacity, Int32 BaseZOrder, Engine::FWidgetDrawList& OutDrawList) const {
		if (!IsRendered()) {
			return;
		}

		const float FinalAlpha{mColorAndOpacity.w * EffectiveOpacity * GetRenderOpacity()};

		if (FinalAlpha <= 0.0001f) {
			return;
		}

		const FVector4 FinalColor{mColorAndOpacity.x, mColorAndOpacity.y, mColorAndOpacity.z, FinalAlpha};
		const Int32 FinalZOrder{BaseZOrder + GetZOrder()};
		Asset::UTexture2D* Texture{GetTexture()};

		if (Texture != nullptr) {
			DrawWidgetImageSlices(AllocatedRect, mUVRect, static_cast<float>(Texture->GetSizeX()), static_cast<float>(Texture->GetSizeY()),
			                      mSliceMargin, 1.0f, [&](const FWidgetRect& Part, const FVector4& UV) {
				OutDrawList.AddTexturedRect(Part, Texture, UV, FinalColor, FinalZOrder);
			});
		} else {
			OutDrawList.AddSolidRect(AllocatedRect, FinalColor, FinalZOrder);
		}
	}

}
