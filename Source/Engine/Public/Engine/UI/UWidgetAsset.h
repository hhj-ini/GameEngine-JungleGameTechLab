#pragma once

#include "Core/Math/FVector2.h"
#include "Core/Math/FVector4.h"
#include "Core/ReflectionMacros.h"
#include "Core/Types.h"
#include "CoreUObject/UObject.h"
#include "Engine/UI/EProgressBarFillType.h"
#include "Engine/UI/FWidgetDrawList.h"

#include <memory>

#include "UWidgetAsset.generated.h"

namespace Asset {
	class FAssetManager;
}

namespace Engine {

	class UProgressBar;
	class UTextBlock;
	class UUserWidget;

	// UI 에셋 노드가 생성할 위젯 종류
	UENUM()
	enum class EWidgetNodeType : Uint8 {
		Image,
		TextBlock,
		ProgressBar,
		Button
	};

	// 로딩 화면이나 HUD가 런타임 데이터를 자동 연결할 바인딩 역할
	UENUM()
	enum class EWidgetBindingRole : Uint8 {
		None,
		LoadingTitle,
		LoadingStatus,
		LoadingPercent,
		LoadingProgress
	};

	// 단일 UI 위젯 노드의 배치, 모양, 바인딩 직렬화 데이터
	struct FWidgetNodeData {
		Core::FString mName{"Widget"};
		Engine::EWidgetNodeType mType{Engine::EWidgetNodeType::Image};
		Engine::EWidgetBindingRole mBindingRole{Engine::EWidgetBindingRole::None};
		bool mVisible{true};
		Int32 mZOrder{};

		FVector2 mAnchorMin{0.0f, 0.0f};
		FVector2 mAnchorMax{0.0f, 0.0f};
		float mOffsetLeft{};
		float mOffsetTop{};
		float mOffsetRight{200.0f};
		float mOffsetBottom{48.0f};
		FVector2 mAlignment{0.0f, 0.0f};

		FVector4 mColor{1.0f, 1.0f, 1.0f, 1.0f};
		FVector4 mBackgroundColor{0.11f, 0.14f, 0.19f, 0.95f};
		FVector4 mFillColor{0.20f, 0.72f, 0.95f, 1.0f};
		FVector4 mBorderColor{0.34f, 0.46f, 0.60f, 0.95f};
		float mBorderThickness{2.0f};
		Engine::EProgressBarFillType mFillType{Engine::EProgressBarFillType::LeftToRight};
		float mPercent{0.5f};

		Core::FString mText{"Label"};
		float mFontSize{24.0f};
		// Content/Fonts/<이름>.json 글꼴 이름입니다. 비우면 기본 글꼴입니다.
		Core::FString mFontName{};
		Engine::EWidgetHorizontalAlignment mHorizontalAlignment{Engine::EWidgetHorizontalAlignment::Left};
		Engine::EWidgetVerticalAlignment mVerticalAlignment{Engine::EWidgetVerticalAlignment::Center};

		Core::FString mTexturePath{};
		float mSliceMargin{};
	};

	// 위젯 에셋 인스턴스화 시 바인딩 역할별로 추출되는 런타임 위젯 참조 모음
	struct FWidgetAssetBindings {
		Engine::UTextBlock* mTitleText{};
		Engine::UTextBlock* mStatusText{};
		Engine::UTextBlock* mPercentText{};
		Engine::UProgressBar* mProgressBar{};
	};

	// 콘텐츠 브라우저에서 편집하고 런타임에 인스턴스화하는 인게임 UI 위젯 에셋
	UCLASS()
	class UWidgetAsset final : public CoreUObject::UObject {
		GENERATED_BODY()

	public:
		UWidgetAsset();
		~UWidgetAsset() override;

	public:
		// 기본 로딩 화면 구성으로 에셋 노드 목록 초기화
		void InitializeDefaultLoadingScreen();

		// 직렬화로 깊은 복사본 생성
		std::unique_ptr<Engine::UWidgetAsset> Duplicate(Core::FString& Error) const;

		// 저장된 노드 구성을 실제 런타임 UUserWidget 트리로 생성
		std::unique_ptr<Engine::UUserWidget> CreateUserWidget(Asset::FAssetManager* Assets, Engine::FWidgetAssetBindings* OutBindings = nullptr) const;

		const Core::TArray<Engine::FWidgetNodeData>& GetNodes() const;
		Core::TArray<Engine::FWidgetNodeData>& GetMutableNodes();
		Engine::FWidgetNodeData* GetNode(Index_t Index);
		const Engine::FWidgetNodeData* GetNode(Index_t Index) const;
		Index_t AddNode(const Engine::FWidgetNodeData& Node);
		bool RemoveNode(Index_t Index);
		bool MoveNode(Index_t FromIndex, Index_t ToIndex);

		void Serialize(Core::FArchive& Archive) override;

	private:
		Core::TArray<Engine::FWidgetNodeData> mNodes{};
	};

}
