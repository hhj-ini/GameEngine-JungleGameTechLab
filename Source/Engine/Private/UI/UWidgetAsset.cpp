#include "Engine/UI/UWidgetAsset.h"
#include "Asset/FAssetManager.h"
#include "Asset/UTexture2D.h"
#include "Core/Archive.h"
#include "Core/FilePath.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/UI/UButton.h"
#include "Engine/UI/UCanvasPanel.h"
#include "Engine/UI/UImage.h"
#include "Engine/UI/UProgressBar.h"
#include "Engine/UI/UTextBlock.h"
#include "Engine/UI/UUserWidget.h"
#include "Serialization/JsonArchive.h"

#include <algorithm>
#include <string>
#include <utility>

namespace Engine {

	namespace {
		constexpr Uint32 WidgetAssetVersion{1u};

		void SerializeVec2Field(Core::FArchive& Archive, std::string_view Name, FVector2& Value) {
			if (Archive.IsLoading() && !Archive.HasField(Name)) {
				return;
			}

			if (Archive.BeginObject(Name)) {
				Archive.Serialize("X", Value.x);
				Archive.Serialize("Y", Value.y);
				Archive.EndObject();
			}
		}

		void SerializeVec4Field(Core::FArchive& Archive, std::string_view Name, FVector4& Value) {
			if (Archive.IsLoading() && !Archive.HasField(Name)) {
				return;
			}

			if (Archive.BeginObject(Name)) {
				Archive.Serialize("R", Value.x);
				Archive.Serialize("G", Value.y);
				Archive.Serialize("B", Value.z);
				Archive.Serialize("A", Value.w);
				Archive.EndObject();
			}
		}

		void SerializeNodeData(Core::FArchive& Archive, Engine::FWidgetNodeData& Node) {
			if (!Archive.IsLoading() || Archive.HasField("Name")) {
				Archive.Serialize("Name", Node.mName);
			}

			Uint32 TypeValue{static_cast<Uint32>(Node.mType)};

			if (!Archive.IsLoading() || Archive.HasField("Type")) {
				Archive.Serialize("Type", TypeValue);

				if (Archive.IsLoading() && TypeValue <= static_cast<Uint32>(Engine::EWidgetNodeType::Button)) {
					Node.mType = static_cast<Engine::EWidgetNodeType>(TypeValue);
				}
			}

			Uint32 RoleValue{static_cast<Uint32>(Node.mBindingRole)};

			if (!Archive.IsLoading() || Archive.HasField("BindingRole")) {
				Archive.Serialize("BindingRole", RoleValue);

				if (Archive.IsLoading() && RoleValue <= static_cast<Uint32>(Engine::EWidgetBindingRole::LoadingProgress)) {
					Node.mBindingRole = static_cast<Engine::EWidgetBindingRole>(RoleValue);
				}
			}

			if (!Archive.IsLoading() || Archive.HasField("Visible")) {
				Archive.Serialize("Visible", Node.mVisible);
			}

			if (!Archive.IsLoading() || Archive.HasField("ZOrder")) {
				Archive.Serialize("ZOrder", Node.mZOrder);
			}

			SerializeVec2Field(Archive, "AnchorMin", Node.mAnchorMin);
			SerializeVec2Field(Archive, "AnchorMax", Node.mAnchorMax);

			if (!Archive.IsLoading() || Archive.HasField("OffsetLeft")) {
				Archive.Serialize("OffsetLeft", Node.mOffsetLeft);
			}

			if (!Archive.IsLoading() || Archive.HasField("OffsetTop")) {
				Archive.Serialize("OffsetTop", Node.mOffsetTop);
			}

			if (!Archive.IsLoading() || Archive.HasField("OffsetRight")) {
				Archive.Serialize("OffsetRight", Node.mOffsetRight);
			}

			if (!Archive.IsLoading() || Archive.HasField("OffsetBottom")) {
				Archive.Serialize("OffsetBottom", Node.mOffsetBottom);
			}

			SerializeVec2Field(Archive, "Alignment", Node.mAlignment);
			SerializeVec4Field(Archive, "Color", Node.mColor);
			SerializeVec4Field(Archive, "BackgroundColor", Node.mBackgroundColor);
			SerializeVec4Field(Archive, "FillColor", Node.mFillColor);
			SerializeVec4Field(Archive, "BorderColor", Node.mBorderColor);

			if (!Archive.IsLoading() || Archive.HasField("BorderThickness")) {
				Archive.Serialize("BorderThickness", Node.mBorderThickness);
			}

			Uint32 FillTypeValue{static_cast<Uint32>(Node.mFillType)};

			if (!Archive.IsLoading() || Archive.HasField("FillType")) {
				Archive.Serialize("FillType", FillTypeValue);

				if (Archive.IsLoading() && FillTypeValue <= static_cast<Uint32>(Engine::EProgressBarFillType::BottomToTop)) {
					Node.mFillType = static_cast<Engine::EProgressBarFillType>(FillTypeValue);
				}
			}

			if (!Archive.IsLoading() || Archive.HasField("Percent")) {
				Archive.Serialize("Percent", Node.mPercent);
			}

			if (!Archive.IsLoading() || Archive.HasField("Text")) {
				Archive.Serialize("Text", Node.mText);
			}

			if (!Archive.IsLoading() || Archive.HasField("FontSize")) {
				Archive.Serialize("FontSize", Node.mFontSize);
			}

			// 기본 글꼴인 노드는 필드를 쓰지 않아 기존 에셋의 내용이 그대로 유지됩니다.
			if (Archive.IsLoading() ? Archive.HasField("FontName") : !Node.mFontName.empty()) {
				Archive.Serialize("FontName", Node.mFontName);
			}

			Uint32 HorizontalValue{static_cast<Uint32>(Node.mHorizontalAlignment)};

			if (!Archive.IsLoading() || Archive.HasField("HorizontalAlignment")) {
				Archive.Serialize("HorizontalAlignment", HorizontalValue);

				if (Archive.IsLoading() && HorizontalValue <= static_cast<Uint32>(Engine::EWidgetHorizontalAlignment::Right)) {
					Node.mHorizontalAlignment = static_cast<Engine::EWidgetHorizontalAlignment>(HorizontalValue);
				}
			}

			Uint32 VerticalValue{static_cast<Uint32>(Node.mVerticalAlignment)};

			if (!Archive.IsLoading() || Archive.HasField("VerticalAlignment")) {
				Archive.Serialize("VerticalAlignment", VerticalValue);

				if (Archive.IsLoading() && VerticalValue <= static_cast<Uint32>(Engine::EWidgetVerticalAlignment::Bottom)) {
					Node.mVerticalAlignment = static_cast<Engine::EWidgetVerticalAlignment>(VerticalValue);
				}
			}

			if (!Archive.IsLoading() || Archive.HasField("TexturePath")) {
				Archive.Serialize("TexturePath", Node.mTexturePath);
			}
			if (Archive.IsLoading() ? Archive.HasField("SliceMargin") : Node.mSliceMargin > 0) {
				Archive.Serialize("SliceMargin", Node.mSliceMargin);
			}
		}
	}

	UWidgetAsset::UWidgetAsset() = default;

	UWidgetAsset::~UWidgetAsset() = default;

	void UWidgetAsset::InitializeDefaultLoadingScreen() {
		mNodes.clear();

		Engine::FWidgetNodeData Backdrop{};
		Backdrop.mName = "Backdrop";
		Backdrop.mType = Engine::EWidgetNodeType::Image;
		Backdrop.mAnchorMin = {0.0f, 0.0f};
		Backdrop.mAnchorMax = {1.0f, 1.0f};
		Backdrop.mOffsetLeft = 0.0f;
		Backdrop.mOffsetTop = 0.0f;
		Backdrop.mOffsetRight = 0.0f;
		Backdrop.mOffsetBottom = 0.0f;
		Backdrop.mColor = {0.05f, 0.06f, 0.09f, 0.96f};
		Backdrop.mZOrder = 0;
		mNodes.push_back(std::move(Backdrop));

		Engine::FWidgetNodeData Accent{};
		Accent.mName = "AccentLine";
		Accent.mType = Engine::EWidgetNodeType::Image;
		Accent.mAnchorMin = {0.18f, 0.72f};
		Accent.mAnchorMax = {0.82f, 0.72f};
		Accent.mOffsetLeft = 0.0f;
		Accent.mOffsetTop = -54.0f;
		Accent.mOffsetRight = 0.0f;
		Accent.mOffsetBottom = 2.0f;
		Accent.mColor = {0.20f, 0.72f, 0.95f, 0.85f};
		Accent.mZOrder = 1;
		mNodes.push_back(std::move(Accent));

		Engine::FWidgetNodeData Title{};
		Title.mName = "LoadingTitle";
		Title.mType = Engine::EWidgetNodeType::TextBlock;
		Title.mBindingRole = Engine::EWidgetBindingRole::LoadingTitle;
		Title.mAnchorMin = {0.18f, 0.72f};
		Title.mAnchorMax = {0.68f, 0.72f};
		Title.mOffsetLeft = 0.0f;
		Title.mOffsetTop = -96.0f;
		Title.mOffsetRight = 0.0f;
		Title.mOffsetBottom = 40.0f;
		Title.mColor = {0.95f, 0.97f, 1.0f, 1.0f};
		Title.mText = "Loading...";
		Title.mFontSize = 34.0f;
		Title.mHorizontalAlignment = Engine::EWidgetHorizontalAlignment::Left;
		Title.mVerticalAlignment = Engine::EWidgetVerticalAlignment::Bottom;
		Title.mZOrder = 2;
		mNodes.push_back(std::move(Title));

		Engine::FWidgetNodeData Percent{};
		Percent.mName = "LoadingPercent";
		Percent.mType = Engine::EWidgetNodeType::TextBlock;
		Percent.mBindingRole = Engine::EWidgetBindingRole::LoadingPercent;
		Percent.mAnchorMin = {0.68f, 0.72f};
		Percent.mAnchorMax = {0.82f, 0.72f};
		Percent.mOffsetLeft = 0.0f;
		Percent.mOffsetTop = -90.0f;
		Percent.mOffsetRight = 0.0f;
		Percent.mOffsetBottom = 34.0f;
		Percent.mColor = {0.85f, 0.93f, 1.0f, 1.0f};
		Percent.mText = "0%";
		Percent.mFontSize = 24.0f;
		Percent.mHorizontalAlignment = Engine::EWidgetHorizontalAlignment::Right;
		Percent.mVerticalAlignment = Engine::EWidgetVerticalAlignment::Bottom;
		Percent.mZOrder = 2;
		mNodes.push_back(std::move(Percent));

		Engine::FWidgetNodeData Bar{};
		Bar.mName = "LoadingProgressBar";
		Bar.mType = Engine::EWidgetNodeType::ProgressBar;
		Bar.mBindingRole = Engine::EWidgetBindingRole::LoadingProgress;
		Bar.mAnchorMin = {0.18f, 0.72f};
		Bar.mAnchorMax = {0.82f, 0.72f};
		Bar.mOffsetLeft = 0.0f;
		Bar.mOffsetTop = -36.0f;
		Bar.mOffsetRight = 0.0f;
		Bar.mOffsetBottom = 20.0f;
		Bar.mBackgroundColor = {0.11f, 0.14f, 0.19f, 0.95f};
		Bar.mFillColor = {0.20f, 0.72f, 0.95f, 1.0f};
		Bar.mBorderColor = {0.34f, 0.46f, 0.60f, 0.95f};
		Bar.mBorderThickness = 2.0f;
		Bar.mPercent = 0.0f;
		Bar.mZOrder = 2;
		mNodes.push_back(std::move(Bar));

		Engine::FWidgetNodeData Status{};
		Status.mName = "LoadingStatus";
		Status.mType = Engine::EWidgetNodeType::TextBlock;
		Status.mBindingRole = Engine::EWidgetBindingRole::LoadingStatus;
		Status.mAnchorMin = {0.18f, 0.72f};
		Status.mAnchorMax = {0.82f, 0.72f};
		Status.mOffsetLeft = 0.0f;
		Status.mOffsetTop = -6.0f;
		Status.mOffsetRight = 0.0f;
		Status.mOffsetBottom = 28.0f;
		Status.mColor = {0.72f, 0.78f, 0.86f, 0.95f};
		Status.mText = "Preparing level...";
		Status.mFontSize = 18.0f;
		Status.mHorizontalAlignment = Engine::EWidgetHorizontalAlignment::Left;
		Status.mVerticalAlignment = Engine::EWidgetVerticalAlignment::Top;
		Status.mZOrder = 2;
		mNodes.push_back(std::move(Status));
	}

	std::unique_ptr<Engine::UWidgetAsset> UWidgetAsset::Duplicate(Core::FString& Error) const {
		Serialization::FJsonArchive Writer{Core::EArchiveMode::Saving};
		const_cast<Engine::UWidgetAsset*>(this)->Serialize(Writer);

		if (Writer.HasError()) {
			Error = Writer.GetError();

			return nullptr;
		}

		Serialization::FJsonArchive Reader{Core::EArchiveMode::Loading};

		if (!Reader.Parse(Writer.ToString())) {
			Error = Reader.GetError();

			return nullptr;
		}

		std::unique_ptr<Engine::UWidgetAsset> Copy{CoreUObject::NewObject<Engine::UWidgetAsset>()};
		Copy->Serialize(Reader);

		if (Reader.HasError()) {
			Error = Reader.GetError();

			return nullptr;
		}

		Copy->SetName(GetName());

		return Copy;
	}

	std::unique_ptr<Engine::UUserWidget> UWidgetAsset::CreateUserWidget(Asset::FAssetManager* Assets, Engine::FWidgetAssetBindings* OutBindings) const {
		if (OutBindings != nullptr) {
			*OutBindings = {};
		}

		std::unique_ptr<Engine::UUserWidget> UserWidget{CoreUObject::NewObject<Engine::UUserWidget>()};
		UserWidget->SetName(GetName().empty() ? "WidgetInstance" : GetName());

		std::unique_ptr<Engine::UCanvasPanel> Canvas{CoreUObject::NewObject<Engine::UCanvasPanel>()};
		Canvas->SetName("RootCanvas");
		Canvas->SetAnchors({0.0f, 0.0f}, {1.0f, 1.0f});
		Canvas->SetOffsets(0.0f, 0.0f, 0.0f, 0.0f);

		Engine::UProgressBar* FallbackBar{};

		for (const Engine::FWidgetNodeData& Node : mNodes) {
			std::unique_ptr<Engine::UWidget> Created{};

			if (Node.mType == Engine::EWidgetNodeType::Image) {
				std::unique_ptr<Engine::UImage> Image{CoreUObject::NewObject<Engine::UImage>()};
				Image->SetColorAndOpacity(Node.mColor);
				Image->SetSliceMargin(Node.mSliceMargin);

				if (Assets != nullptr && !Node.mTexturePath.empty()) {
					Core::FString TextureError{};
					Asset::UTexture2D* Texture{Assets->LoadTexture(Core::FilePath::FromUtf8(Node.mTexturePath), TextureError)};

					if (Texture != nullptr) {
						Image->SetTexture(Texture);
					}
				}

				Created = std::move(Image);
			} else if (Node.mType == Engine::EWidgetNodeType::TextBlock) {
				std::unique_ptr<Engine::UTextBlock> Text{CoreUObject::NewObject<Engine::UTextBlock>()};
				Text->SetText(Node.mText);
				Text->SetFontSize(Node.mFontSize);
				Text->SetFontName(Node.mFontName);
				Text->SetColorAndOpacity(Node.mColor);
				Text->SetHorizontalAlignment(Node.mHorizontalAlignment);
				Text->SetVerticalAlignment(Node.mVerticalAlignment);

				if (OutBindings != nullptr) {
					if (Node.mBindingRole == Engine::EWidgetBindingRole::LoadingTitle && OutBindings->mTitleText == nullptr) {
						OutBindings->mTitleText = Text.get();
					} else if (Node.mBindingRole == Engine::EWidgetBindingRole::LoadingStatus && OutBindings->mStatusText == nullptr) {
						OutBindings->mStatusText = Text.get();
					} else if (Node.mBindingRole == Engine::EWidgetBindingRole::LoadingPercent && OutBindings->mPercentText == nullptr) {
						OutBindings->mPercentText = Text.get();
					}
				}

				Created = std::move(Text);
			} else if (Node.mType == Engine::EWidgetNodeType::ProgressBar) {
				std::unique_ptr<Engine::UProgressBar> Bar{CoreUObject::NewObject<Engine::UProgressBar>()};
				Bar->SetBackgroundColor(Node.mBackgroundColor);
				Bar->SetFillColor(Node.mFillColor);
				Bar->SetBorderColor(Node.mBorderColor);
				Bar->SetBorderThickness(Node.mBorderThickness);
				Bar->SetFillType(Node.mFillType);
				Bar->SetPercentImmediate(Node.mPercent);
				Bar->SetSmoothInterpSpeed(10.0f);

				if (FallbackBar == nullptr) {
					FallbackBar = Bar.get();
				}

				if (OutBindings != nullptr && Node.mBindingRole == Engine::EWidgetBindingRole::LoadingProgress && OutBindings->mProgressBar == nullptr) {
					OutBindings->mProgressBar = Bar.get();
				}

				Created = std::move(Bar);
			} else if (Node.mType == Engine::EWidgetNodeType::Button) {
				std::unique_ptr<Engine::UButton> Button{CoreUObject::NewObject<Engine::UButton>()};
				Button->SetNormalColor(Node.mColor);

				if (!Node.mText.empty()) {
					std::unique_ptr<Engine::UTextBlock> Label{CoreUObject::NewObject<Engine::UTextBlock>()};
					Label->SetName(Node.mName + "_Label");
					Label->SetText(Node.mText);
					Label->SetFontSize(Node.mFontSize);
					Label->SetFontName(Node.mFontName);
					Label->SetHorizontalAlignment(Engine::EWidgetHorizontalAlignment::Center);
					Label->SetVerticalAlignment(Engine::EWidgetVerticalAlignment::Center);
					Button->SetContent(std::move(Label));
				}

				Created = std::move(Button);
			}

			if (Created != nullptr) {
				Created->SetName(Node.mName);
				Created->SetVisibility(Node.mVisible ? Engine::ESlateVisibility::Visible : Engine::ESlateVisibility::Collapsed);
				Created->SetZOrder(Node.mZOrder);
				Created->SetAnchors(Node.mAnchorMin, Node.mAnchorMax);
				Created->SetOffsets(Node.mOffsetLeft, Node.mOffsetTop, Node.mOffsetRight, Node.mOffsetBottom);
				Created->SetAlignment(Node.mAlignment);
				Canvas->AddChild(std::move(Created));
			}
		}

		// 바인딩 역할이 지정되지 않았더라도 첫 프로그레스 바를 자동 연결
		if (OutBindings != nullptr && OutBindings->mProgressBar == nullptr) {
			OutBindings->mProgressBar = FallbackBar;
		}

		UserWidget->SetRootWidget(std::move(Canvas));
		UserWidget->NativeConstruct();

		return UserWidget;
	}

	const Core::TArray<Engine::FWidgetNodeData>& UWidgetAsset::GetNodes() const {
		return mNodes;
	}

	Core::TArray<Engine::FWidgetNodeData>& UWidgetAsset::GetMutableNodes() {
		return mNodes;
	}

	Engine::FWidgetNodeData* UWidgetAsset::GetNode(Index_t Index) {
		return Index < mNodes.size() ? &mNodes[Index] : nullptr;
	}

	const Engine::FWidgetNodeData* UWidgetAsset::GetNode(Index_t Index) const {
		return Index < mNodes.size() ? &mNodes[Index] : nullptr;
	}

	Index_t UWidgetAsset::AddNode(const Engine::FWidgetNodeData& Node) {
		mNodes.push_back(Node);

		return mNodes.size() - 1u;
	}

	bool UWidgetAsset::RemoveNode(Index_t Index) {
		if (Index >= mNodes.size()) {
			return false;
		}

		mNodes.erase(mNodes.begin() + static_cast<std::ptrdiff_t>(Index));

		return true;
	}

	bool UWidgetAsset::MoveNode(Index_t FromIndex, Index_t ToIndex) {
		if (FromIndex >= mNodes.size() || ToIndex >= mNodes.size() || FromIndex == ToIndex) {
			return false;
		}

		Engine::FWidgetNodeData Moving{std::move(mNodes[FromIndex])};
		mNodes.erase(mNodes.begin() + static_cast<std::ptrdiff_t>(FromIndex));
		mNodes.insert(mNodes.begin() + static_cast<std::ptrdiff_t>(ToIndex), std::move(Moving));

		return true;
	}

	void UWidgetAsset::Serialize(Core::FArchive& Archive) {
		CoreUObject::UObject::Serialize(Archive);

		Uint32 Version{WidgetAssetVersion};

		if (!Archive.IsLoading() || Archive.HasField("WidgetAssetVersion")) {
			Archive.Serialize("WidgetAssetVersion", Version);
		}

		Uint32 Count{static_cast<Uint32>(mNodes.size())};

		if (Archive.IsLoading() && !Archive.HasField("Nodes")) {
			mNodes.clear();

			return;
		}

		if (Archive.BeginArray("Nodes", Count)) {
			if (Archive.IsLoading()) {
				mNodes.clear();
				mNodes.resize(Count);
			}

			for (Uint32 Index{}; Index < Count && !Archive.HasError(); ++Index) {
				if (Archive.BeginObject(std::to_string(Index))) {
					SerializeNodeData(Archive, mNodes[Index]);
					Archive.EndObject();
				}
			}

			Archive.EndArray();
		}
	}

}
