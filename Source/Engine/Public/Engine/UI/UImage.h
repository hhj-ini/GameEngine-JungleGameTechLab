#pragma once

#include "Core/Math/FVector4.h"
#include "Core/ReflectionMacros.h"
#include "CoreUObject/TObjectRef.h"
#include "Engine/UI/UWidget.h"
#include "UImage.generated.h"

namespace Asset {
	class UTexture2D;
}

namespace Engine {

	// 단색 사각형 또는 텍스처를 그리는 이미지 위젯
	UCLASS()
	class UImage : public Engine::UWidget {
		GENERATED_BODY()

	public:
		UImage();
		~UImage() override;

	public:
		const FVector4& GetColorAndOpacity() const;
		bool SetColorAndOpacity(const FVector4& Color);

		Asset::UTexture2D* GetTexture() const;
		void SetTexture(Asset::UTexture2D* Texture);

		const FVector4& GetUVRect() const;
		void SetUVRect(const FVector4& UVRect);
		void SetSliceMargin(float Margin) { mSliceMargin = Margin; }

		void CollectDrawCommands(const Engine::FWidgetRect& AllocatedRect, float EffectiveOpacity, Int32 BaseZOrder, Engine::FWidgetDrawList& OutDrawList) const override;

	private:
		FVector4 mColorAndOpacity{1.0f, 1.0f, 1.0f, 1.0f};
		FVector4 mUVRect{0.0f, 0.0f, 1.0f, 1.0f};
		CoreUObject::TObjectRef<Asset::UTexture2D> mTexture{};
		float mSliceMargin{};
	};

}
