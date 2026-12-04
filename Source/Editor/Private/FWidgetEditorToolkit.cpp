#include "FWidgetEditorToolkit.h"
#include "Asset/FAssetManager.h"
#include "Asset/UTexture2D.h"
#include "Core/FilePath.h"
#include "Editor/FEditorAssetCatalog.h"
#include "Editor/FEditorContext.h"
#include "Editor/FEditorToolkitHost.h"
#include "Editor/Widget/FEditorButtonWidget.h"
#include "Editor/Widget/FEditorCheckBoxWidget.h"
#include "Editor/Widget/FEditorColorInputWidget.h"
#include "Editor/Widget/FEditorComboWidget.h"
#include "Editor/Widget/FEditorSectionWidget.h"
#include "Editor/Widget/FEditorSliderWidget.h"
#include "Editor/Widget/FEditorTextInputWidget.h"
#include "EditorStyle.h"
#include "Engine/FProject.h"
#include "Engine/UI/FWidgetDrawList.h"
#include "Engine/UI/UWidget.h"
#include "Engine/UI/UWidgetAsset.h"
#include "Engine/UI/WidgetAssets.h"
#include "Engine/UI/WidgetImageSlices.h"
#include "RenderCore/IRendererModule.h"

#include <d3d11.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <string>
#include <utility>

using namespace Editor;

namespace {

	bool BeginWidgetProperties(const char* Id) {
		if (!ImGui::BeginTable(Id, 2, ImGuiTableFlags_SizingStretchProp)) {
			return false;
		}

		ImGui::TableSetupColumn("Property", ImGuiTableColumnFlags_WidthStretch, 0.45f);
		ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.55f);

		return true;
	}

	void BeginWidgetProperty(const char* Label) {
		ImGui::TableNextRow();
		ImGui::TableSetColumnIndex(0);
		ImGui::AlignTextToFramePadding();
		ImGui::TextWrapped("%s", Label);
		ImGui::TableSetColumnIndex(1);
		ImGui::SetNextItemWidth(-1.0f);
	}

	const char* NodeTypeLabel(Engine::EWidgetNodeType Type) {
		switch (Type) {
			case Engine::EWidgetNodeType::Image:
				return "Image";
			case Engine::EWidgetNodeType::TextBlock:
				return "TextBlock";
			case Engine::EWidgetNodeType::ProgressBar:
				return "ProgressBar";
			case Engine::EWidgetNodeType::Button:
				return "Button";
			default:
				return "Widget";
		}
	}

	const char* BindingRoleLabel(Engine::EWidgetBindingRole Role) {
		switch (Role) {
			case Engine::EWidgetBindingRole::LoadingTitle:
				return "Loading Title";
			case Engine::EWidgetBindingRole::LoadingStatus:
				return "Loading Status";
			case Engine::EWidgetBindingRole::LoadingPercent:
				return "Loading Percent";
			case Engine::EWidgetBindingRole::LoadingProgress:
				return "Loading Progress";
			case Engine::EWidgetBindingRole::None:
			default:
				return "None";
		}
	}

	ImU32 ToImColor(const FVector4& Color) {
		return ImGui::ColorConvertFloat4ToU32(ImVec4{
			std::clamp(Color.x, 0.0f, 1.0f),
			std::clamp(Color.y, 0.0f, 1.0f),
			std::clamp(Color.z, 0.0f, 1.0f),
			std::clamp(Color.w, 0.0f, 1.0f)
		});
	}

	Engine::FWidgetRect ComputeNodeRect(const Engine::FWidgetNodeData& Node, const Engine::FWidgetRect& ParentRect) {
		Engine::FWidgetRect Result{};
		const bool StretchX{std::fabs(Node.mAnchorMax.x - Node.mAnchorMin.x) > 0.0001f};
		const bool StretchY{std::fabs(Node.mAnchorMax.y - Node.mAnchorMin.y) > 0.0001f};

		if (StretchX) {
			const float MinX{ParentRect.mX + ParentRect.mWidth * Node.mAnchorMin.x + Node.mOffsetLeft};
			const float MaxX{ParentRect.mX + ParentRect.mWidth * Node.mAnchorMax.x - Node.mOffsetRight};
			Result.mX = MinX;
			Result.mWidth = std::max(0.0f, MaxX - MinX);
		} else {
			const float AnchorX{ParentRect.mX + ParentRect.mWidth * Node.mAnchorMin.x};
			Result.mWidth = std::max(0.0f, Node.mOffsetRight);
			Result.mX = AnchorX + Node.mOffsetLeft - Result.mWidth * Node.mAlignment.x;
		}

		if (StretchY) {
			const float MinY{ParentRect.mY + ParentRect.mHeight * Node.mAnchorMin.y + Node.mOffsetTop};
			const float MaxY{ParentRect.mY + ParentRect.mHeight * Node.mAnchorMax.y - Node.mOffsetBottom};
			Result.mY = MinY;
			Result.mHeight = std::max(0.0f, MaxY - MinY);
		} else {
			const float AnchorY{ParentRect.mY + ParentRect.mHeight * Node.mAnchorMin.y};
			Result.mHeight = std::max(0.0f, Node.mOffsetBottom);
			Result.mY = AnchorY + Node.mOffsetTop - Result.mHeight * Node.mAlignment.y;
		}

		return Result;
	}

}

FWidgetEditorToolkit::FWidgetEditorToolkit(FEditorContext& Context, const std::filesystem::path& Path, FEditorAssetCatalog& Catalog, FMessageBox& Messages)
	: FAssetEditorToolkit{Path, Asset::EAssetType::Widget, "###WidgetEditor:" + Core::FilePath::ToGenericUtf8(Path)},
	  mContext{Context},
	  mAssets{*Context.GetProject()->GetAssets()},
	  mCatalog{Catalog},
	  mMessages{Messages} {
	GetTab().SetIcon(EEditorIcon::Component, IM_COL32(82, 206, 224, 255));

	Editor::FEditorToolkitHost& Host{GetToolkitHost()};
	Host.SetDockSpaceName("WidgetWorkspace");
	Host.SetLayoutBuilder([this](Uint32 DockSpace) {
		BuildLayout(DockSpace);
	});
	Host.SetToolbar([this]() {
		DrawToolbar();
	});
	Host.AddWidget("Hierarchy", "Hierarchy", [this](float) {
		DrawHierarchy();
	}, EEditorDockRegion::Left, false);
	Host.AddWidget("Designer", "Designer Preview", [this](float) {
		DrawCanvasPreview();
	}, EEditorDockRegion::Center, false);
	Host.AddWidget("Details", "Details", [this](float) {
		DrawDetails();
	}, EEditorDockRegion::Details, false);

	GetTab().SetCanCloseHandler([this]() {
		return RequestClose();
	});
	UpdateTitle();
}

FWidgetEditorToolkit::~FWidgetEditorToolkit() = default;

bool FWidgetEditorToolkit::Open(Engine::UWidgetAsset& Asset, Core::FString& Error) {
	mWorkingCopy = Asset.Duplicate(Error);

	if (mWorkingCopy == nullptr) {
		return false;
	}

	mSelectedIndex = mWorkingCopy->GetNodes().empty() ? -1 : 0;
	mDirty = false;
	mError.clear();
	UpdateTitle();

	return true;
}

void FWidgetEditorToolkit::CloseRetired(const std::filesystem::path& Absolute) {
	Core::FString Error{};
	const std::filesystem::path OwnPath{Core::FilePath::ToLower(mAssets.ResolvePath(GetAssetPath(), Error))};
	const std::filesystem::path Relative{OwnPath.lexically_relative(Core::FilePath::ToLower(Absolute))};

	if (!Relative.empty() && *Relative.begin() != L"..") {
		GetTab().SetVisible(false);
	}
}

std::optional<FMessageBox::FSavePrompt> FWidgetEditorToolkit::GetClosePrompt() {
	if (!mDirty || !GetTab().IsVisible()) {
		return {};
	}

	std::function<bool()> SaveAction{[this]() {
		return Save();
	}};
	std::function<bool()> DiscardAction{[this]() {
		mDirty = false;
		UpdateTitle();

		return true;
	}};

	return FMessageBox::FSavePrompt{"Widget Asset", "Save changes to " + Core::FilePath::ToUtf8(GetAssetPath().filename()) + "?", std::move(SaveAction), std::move(DiscardAction)};
}

void FWidgetEditorToolkit::UpdateEditor(float) {
}

void FWidgetEditorToolkit::HandleCommands() {
	if (mDirty && mContext.CanEditWorld() && GetTab().IsFocused() && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup) && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S)) {
		Save();
	}
}

bool FWidgetEditorToolkit::RequestClose() {
	std::optional<FMessageBox::FSavePrompt> Prompt{GetClosePrompt()};

	if (!Prompt) {
		return true;
	}

	mMessages.ConfirmSave({std::move(*Prompt)}, [this]() {
		GetTab().SetVisible(false);
	});

	return false;
}

bool FWidgetEditorToolkit::Save() {
	if (mWorkingCopy == nullptr) {
		return false;
	}

	mError.clear();

	if (!mAssets.SaveRegisteredAsset(GetAssetPath(), Asset::EAssetType::Widget, *mWorkingCopy, mError, true)) {
		mContext.AddLog(mError);

		return false;
	}

	mDirty = false;
	UpdateTitle();
	NotifyChanged();

	return true;
}

bool FWidgetEditorToolkit::Reload(Core::FString& Error) {
	Engine::UWidgetAsset* Asset{Engine::LoadWidgetAsset(mAssets, GetAssetPath(), Error)};
	std::unique_ptr<Engine::UWidgetAsset> Copy{Asset != nullptr ? Asset->Duplicate(Error) : nullptr};

	if (Copy == nullptr) {
		return false;
	}

	mWorkingCopy = std::move(Copy);
	mSelectedIndex = mWorkingCopy->GetNodes().empty() ? -1 : 0;
	mDirty = false;
	mError.clear();
	UpdateTitle();

	return true;
}

void FWidgetEditorToolkit::UpdateTitle() {
	const Core::FString Id{Core::FilePath::ToGenericUtf8(GetAssetPath())};
	const Core::FString Stem{Core::FilePath::ToUtf8(GetAssetPath().stem())};
	GetTab().SetName((mDirty ? "* " : "") + Stem + "###WidgetEditor:" + Id);
}

void FWidgetEditorToolkit::MarkDirty() {
	mError.clear();

	if (!mDirty) {
		mDirty = true;
		UpdateTitle();
	}
}

void FWidgetEditorToolkit::BuildLayout(Uint32 DockSpace) {
	ImGuiID Right{};
	ImGuiID Center{};
	const ImGuiID Left{ImGui::DockBuilderSplitNode(DockSpace, ImGuiDir_Left, 0.22f, nullptr, &Center)};
	Center = ImGui::DockBuilderSplitNode(Center, ImGuiDir_Right, 0.32f, &Right, &Center);
	GetToolkitHost().GetTabManager().ApplyLayout(Left, Left, Right, Right, Center);
}

void FWidgetEditorToolkit::DrawToolbar() {
	EditorStyle::PushViewportToolbar();
	ImGui::SetCursorPosY(ImGui::GetCursorPosY() + ImGui::GetStyle().ItemSpacing.y);

	ImGui::BeginDisabled(!mContext.CanEditWorld() || !mDirty);

	if (FEditorButtonWidget::Press("Save")) {
		Save();
	}

	ImGui::EndDisabled();
	ImGui::SameLine();

	if (FEditorButtonWidget::Press("Reload")) {
		Core::FString Error{};

		if (!Reload(Error) && !Error.empty()) {
			mError = Error;
		}
	}

	ImGui::SameLine();
	ImGui::TextDisabled("|");
	ImGui::SameLine();

	if (FEditorButtonWidget::Press("+ Image")) {
		AddDefaultNode(static_cast<Uint8>(Engine::EWidgetNodeType::Image));
	}

	ImGui::SameLine();

	if (FEditorButtonWidget::Press("+ Text")) {
		AddDefaultNode(static_cast<Uint8>(Engine::EWidgetNodeType::TextBlock));
	}

	ImGui::SameLine();

	if (FEditorButtonWidget::Press("+ ProgressBar")) {
		AddDefaultNode(static_cast<Uint8>(Engine::EWidgetNodeType::ProgressBar));
	}

	ImGui::SameLine();

	if (FEditorButtonWidget::Press("+ Button")) {
		AddDefaultNode(static_cast<Uint8>(Engine::EWidgetNodeType::Button));
	}

	ImGui::SameLine();
	ImGui::TextDisabled("|");
	ImGui::SameLine();

	if (FEditorButtonWidget::Press("Loading Preset")) {
		if (mWorkingCopy != nullptr) {
			mWorkingCopy->InitializeDefaultLoadingScreen();
			mSelectedIndex = mWorkingCopy->GetNodes().empty() ? -1 : 0;
			MarkDirty();
		}
	}

	ImGui::SameLine();
	FEditorCheckBoxWidget::EditValue("Simulate Progress", mUsePreviewProgress);

	if (mUsePreviewProgress) {
		ImGui::SameLine();
		ImGui::SetNextItemWidth(140.0f);
		float PreviewPercent{mPreviewProgress * 100.0f};

		if (FEditorSliderWidget::EditValue("##PreviewProgress", PreviewPercent, 0.0f, 100.0f, "%.0f%%")) {
			mPreviewProgress = PreviewPercent * 0.01f;
		}
	}

	if (!mError.empty()) {
		ImGui::SameLine();
		ImGui::TextColored(ImVec4{0.96f, 0.42f, 0.42f, 1.0f}, "%s", mError.c_str());
	}

	EditorStyle::PopViewportToolbar();
}

void FWidgetEditorToolkit::DrawHierarchy() {
	if (mWorkingCopy == nullptr) {
		ImGui::TextDisabled("No widget asset loaded");

		return;
	}

	Core::TArray<Engine::FWidgetNodeData>& Nodes{mWorkingCopy->GetMutableNodes()};

	if (FEditorButtonWidget::Press("Up") && mSelectedIndex > 0 && static_cast<Index_t>(mSelectedIndex) < Nodes.size()) {
		mWorkingCopy->MoveNode(static_cast<Index_t>(mSelectedIndex), static_cast<Index_t>(mSelectedIndex - 1));
		--mSelectedIndex;
		MarkDirty();
	}

	ImGui::SameLine();

	if (FEditorButtonWidget::Press("Down") && mSelectedIndex >= 0 && static_cast<Index_t>(mSelectedIndex + 1) < Nodes.size()) {
		mWorkingCopy->MoveNode(static_cast<Index_t>(mSelectedIndex), static_cast<Index_t>(mSelectedIndex + 1));
		++mSelectedIndex;
		MarkDirty();
	}

	ImGui::SameLine();

	if (FEditorButtonWidget::Press("Delete") && mSelectedIndex >= 0 && static_cast<Index_t>(mSelectedIndex) < Nodes.size()) {
		mWorkingCopy->RemoveNode(static_cast<Index_t>(mSelectedIndex));

		if (Nodes.empty()) {
			mSelectedIndex = -1;
		} else if (static_cast<Index_t>(mSelectedIndex) >= Nodes.size()) {
			mSelectedIndex = static_cast<Int32>(Nodes.size() - 1u);
		}

		MarkDirty();
	}

	ImGui::Separator();

	for (Index_t Index{}; Index < Nodes.size(); ++Index) {
		Engine::FWidgetNodeData& Node{Nodes[Index]};
		const bool Selected{static_cast<Int32>(Index) == mSelectedIndex};

		ImGui::PushID(static_cast<int>(Index));

		if (FEditorCheckBoxWidget::EditValue("##Vis", Node.mVisible)) {
			MarkDirty();
		}

		ImGui::SameLine();
		const Core::FString RowLabel{Node.mName + " [" + NodeTypeLabel(Node.mType) + "]"};

		if (FEditorButtonWidget::Press(RowLabel.c_str(), EEditorButtonStyle::Selectable, Selected)) {
			mSelectedIndex = static_cast<Int32>(Index);
		}

		ImGui::PopID();
	}
}

void FWidgetEditorToolkit::DrawCanvasPreview() {
	if (mWorkingCopy == nullptr) {
		ImGui::TextDisabled("No widget asset loaded");

		return;
	}

	const ImVec2 Available{ImGui::GetContentRegionAvail()};

	if (Available.x < 16.0f || Available.y < 16.0f) {
		return;
	}

	// 기준 종횡비에 맞춘 캔버스 영역 계산
	const float TargetAspect{16.0f / 9.0f};
	float CanvasWidth{Available.x - 16.0f};
	float CanvasHeight{CanvasWidth / TargetAspect};

	if (CanvasHeight > Available.y - 16.0f) {
		CanvasHeight = Available.y - 16.0f;
		CanvasWidth = CanvasHeight * TargetAspect;
	}

	CanvasWidth = std::max(CanvasWidth, 32.0f);
	CanvasHeight = std::max(CanvasHeight, 32.0f);

	const ImVec2 Origin{
		ImGui::GetCursorScreenPos().x + (Available.x - CanvasWidth) * 0.5f,
		ImGui::GetCursorScreenPos().y + (Available.y - CanvasHeight) * 0.5f
	};

	ImGui::SetCursorScreenPos(Origin);
	FEditorButtonWidget::DrawHitArea("##WidgetCanvasSurface", {CanvasWidth, CanvasHeight});
	const bool CanvasClicked{ImGui::IsItemClicked(ImGuiMouseButton_Left)};
	const ImVec2 MousePos{ImGui::GetIO().MousePos};

	ImDrawList* DrawList{ImGui::GetWindowDrawList()};
	DrawList->AddRectFilled(Origin, ImVec2{Origin.x + CanvasWidth, Origin.y + CanvasHeight}, IM_COL32(20, 23, 28, 255));
	DrawList->AddRect(Origin, ImVec2{Origin.x + CanvasWidth, Origin.y + CanvasHeight}, IM_COL32(95, 110, 130, 255), 0.0f, 0, 1.5f);

	const Engine::FWidgetRect CanvasRect{Origin.x, Origin.y, CanvasWidth, CanvasHeight};
	const float ScaleFactor{CanvasHeight / 720.0f};

	// ZOrder 순서대로 정렬한 인덱스 목록으로 프리뷰 렌더링
	const Core::TArray<Engine::FWidgetNodeData>& Nodes{mWorkingCopy->GetNodes()};
	Core::TArray<Index_t> SortedIndices{};
	SortedIndices.reserve(Nodes.size());

	for (Index_t Index{}; Index < Nodes.size(); ++Index) {
		SortedIndices.push_back(Index);
	}

	std::stable_sort(SortedIndices.begin(), SortedIndices.end(), [&Nodes](Index_t Left, Index_t Right) {
		return Nodes[Left].mZOrder < Nodes[Right].mZOrder;
	});

	Int32 HitSelection{-1};
	DrawList->PushClipRect(Origin, ImVec2{Origin.x + CanvasWidth, Origin.y + CanvasHeight}, true);

	for (const Index_t NodeIndex : SortedIndices) {
		const Engine::FWidgetNodeData& Node{Nodes[NodeIndex]};

		if (!Node.mVisible) {
			continue;
		}

		const Engine::FWidgetRect Rect{ComputeNodeRect(Node, CanvasRect)};
		const ImVec2 MinPt{Rect.mX, Rect.mY};
		const ImVec2 MaxPt{Rect.mX + Rect.mWidth, Rect.mY + Rect.mHeight};

		if (CanvasClicked && Rect.Contains(MousePos.x, MousePos.y)) {
			HitSelection = static_cast<Int32>(NodeIndex);
		}

		if (Node.mType == Engine::EWidgetNodeType::Image) {
			ID3D11ShaderResourceView* SRV{};
			Asset::UTexture2D* Texture{};

			if (!Node.mTexturePath.empty()) {
				Core::FString TextureError{};
				Texture = mAssets.LoadTexture(Core::FilePath::FromUtf8(Node.mTexturePath), TextureError);

				if (Texture != nullptr) {
					if (Texture->GetShaderResourceView() == nullptr && mContext.GetRenderer() != nullptr) {
						Texture->CreateResources(static_cast<ID3D11Device*>(mContext.GetRenderer()->GetNativeDevice()));
					}

					SRV = Texture->GetShaderResourceView();
				}
			}

			if (SRV != nullptr) {
				Engine::DrawWidgetImageSlices(Rect, {0, 0, 1, 1}, static_cast<float>(Texture->GetSizeX()), static_cast<float>(Texture->GetSizeY()),
				                              Node.mSliceMargin, ScaleFactor, [&](const Engine::FWidgetRect& Part, const FVector4& UV) {
					DrawList->AddImage(reinterpret_cast<ImTextureID>(SRV), {Part.mX, Part.mY}, {Part.mX + Part.mWidth, Part.mY + Part.mHeight},
					                   {UV.x, UV.y}, {UV.z, UV.w}, ToImColor(Node.mColor));
				});
			} else {
				DrawList->AddRectFilled(MinPt, MaxPt, ToImColor(Node.mColor));
			}
		} else if (Node.mType == Engine::EWidgetNodeType::ProgressBar) {
			const float Border{std::min(Node.mBorderThickness * ScaleFactor, std::min(Rect.mWidth, Rect.mHeight) * 0.5f)};

			if (Border > 0.0f) {
				DrawList->AddRectFilled(MinPt, MaxPt, ToImColor(Node.mBorderColor));
			}

			const ImVec2 InnerMin{MinPt.x + Border, MinPt.y + Border};
			const ImVec2 InnerMax{MaxPt.x - Border, MaxPt.y - Border};
			DrawList->AddRectFilled(InnerMin, InnerMax, ToImColor(Node.mBackgroundColor));

			const float Percent{(mUsePreviewProgress && Node.mBindingRole == Engine::EWidgetBindingRole::LoadingProgress) ? mPreviewProgress : Node.mPercent};
			const float Clamped{std::clamp(Percent, 0.0f, 1.0f)};
			const float InnerW{std::max(0.0f, InnerMax.x - InnerMin.x)};
			const float InnerH{std::max(0.0f, InnerMax.y - InnerMin.y)};

			if (Clamped > 0.0001f) {
				ImVec2 FillMin{InnerMin};
				ImVec2 FillMax{InnerMax};

				if (Node.mFillType == Engine::EProgressBarFillType::LeftToRight) {
					FillMax.x = InnerMin.x + InnerW * Clamped;
				} else if (Node.mFillType == Engine::EProgressBarFillType::RightToLeft) {
					FillMin.x = InnerMax.x - InnerW * Clamped;
				} else {
					FillMin.y = InnerMax.y - InnerH * Clamped;
				}

				DrawList->AddRectFilled(FillMin, FillMax, ToImColor(Node.mFillColor));
			}
		} else if (Node.mType == Engine::EWidgetNodeType::Button) {
			DrawList->AddRectFilled(MinPt, MaxPt, ToImColor(Node.mColor), 3.0f);
			DrawList->AddRect(MinPt, MaxPt, IM_COL32(200, 215, 235, 180), 3.0f);

			if (!Node.mText.empty()) {
				const float FontPx{std::max(10.0f, Node.mFontSize * ScaleFactor)};
				const ImVec2 TextSize{ImGui::GetFont()->CalcTextSizeA(FontPx, FLT_MAX, 0.0f, Node.mText.c_str())};
				const ImVec2 TextPos{Rect.mX + (Rect.mWidth - TextSize.x) * 0.5f, Rect.mY + (Rect.mHeight - TextSize.y) * 0.5f};
				DrawList->AddText(ImGui::GetFont(), FontPx, TextPos, IM_COL32(245, 248, 255, 255), Node.mText.c_str());
			}
		} else if (Node.mType == Engine::EWidgetNodeType::TextBlock) {
			Core::FString DisplayText{Node.mText};

			if (mUsePreviewProgress && Node.mBindingRole == Engine::EWidgetBindingRole::LoadingPercent) {
				DisplayText = std::to_string(static_cast<Int32>(std::round(mPreviewProgress * 100.0f))) + "%";
			}

			if (!DisplayText.empty()) {
				const float FontPx{std::max(10.0f, Node.mFontSize * ScaleFactor)};
				const ImVec2 TextSize{ImGui::GetFont()->CalcTextSizeA(FontPx, FLT_MAX, 0.0f, DisplayText.c_str())};
				float TextX{Rect.mX};
				float TextY{Rect.mY};

				if (Node.mHorizontalAlignment == Engine::EWidgetHorizontalAlignment::Center) {
					TextX = Rect.mX + (Rect.mWidth - TextSize.x) * 0.5f;
				} else if (Node.mHorizontalAlignment == Engine::EWidgetHorizontalAlignment::Right) {
					TextX = Rect.mX + Rect.mWidth - TextSize.x;
				}

				if (Node.mVerticalAlignment == Engine::EWidgetVerticalAlignment::Center) {
					TextY = Rect.mY + (Rect.mHeight - TextSize.y) * 0.5f;
				} else if (Node.mVerticalAlignment == Engine::EWidgetVerticalAlignment::Bottom) {
					TextY = Rect.mY + Rect.mHeight - TextSize.y;
				}

				DrawList->AddText(ImGui::GetFont(), FontPx, ImVec2{TextX, TextY}, ToImColor(Node.mColor), DisplayText.c_str());
			}
		}

		if (static_cast<Int32>(NodeIndex) == mSelectedIndex) {
			DrawList->AddRect(MinPt, MaxPt, IM_COL32(255, 200, 60, 255), 0.0f, 0, 2.0f);
		}
	}

	DrawList->PopClipRect();

	if (CanvasClicked && HitSelection >= 0) {
		mSelectedIndex = HitSelection;
	}
}

void FWidgetEditorToolkit::DrawDetails() {
	Engine::FWidgetNodeData* Node{GetSelectedNode()};

	if (Node == nullptr) {
		ImGui::TextDisabled("Select a widget in Hierarchy or Designer.");

		return;
	}

	if (BeginWidgetProperties("WidgetProperties")) {
		Core::TStaticArray<char, 128> NameBuffer{};
		const std::size_t NameLen{std::min(Node->mName.size(), NameBuffer.size() - 1u)};
		std::memcpy(NameBuffer.data(), Node->mName.data(), NameLen);
		NameBuffer[NameLen] = '\0';

		BeginWidgetProperty("Name");
		if (FEditorTextInputWidget::EditValue("##Name", NameBuffer)) {
			Node->mName = Core::FString{NameBuffer.data()};
			MarkDirty();
		}

		BeginWidgetProperty("Type");
		ImGui::TextDisabled("%s", NodeTypeLabel(Node->mType));

		BeginWidgetProperty("Visible");
		if (FEditorCheckBoxWidget::EditValue("##Visible", Node->mVisible)) {
			MarkDirty();
		}

		BeginWidgetProperty("ZOrder");
		if (FEditorSliderWidget::DragInteger("##ZOrder", Node->mZOrder)) {
			MarkDirty();
		}

		// 로딩 바인딩 역할 선택
		BeginWidgetProperty("Binding Role");
		FEditorComboWidget::DrawPopup("##BindingRole", BindingRoleLabel(Node->mBindingRole), [&]() {
			const Engine::EWidgetBindingRole Roles[]{
				Engine::EWidgetBindingRole::None,
				Engine::EWidgetBindingRole::LoadingTitle,
				Engine::EWidgetBindingRole::LoadingStatus,
				Engine::EWidgetBindingRole::LoadingPercent,
				Engine::EWidgetBindingRole::LoadingProgress
			};

			for (const Engine::EWidgetBindingRole Role : Roles) {
				const bool Selected{Node->mBindingRole == Role};

				if (FEditorButtonWidget::Press(BindingRoleLabel(Role), EEditorButtonStyle::Selectable, Selected)) {
					Node->mBindingRole = Role;
					MarkDirty();
				}

				if (Selected) {
					ImGui::SetItemDefaultFocus();
				}
			}
		});

		ImGui::EndTable();
	}

	if (FEditorSectionWidget::DrawHeader("Layout", ImGuiTreeNodeFlags_DefaultOpen)) {
		if (FEditorButtonWidget::Press("FullScreen")) {
			Node->mAnchorMin = {0.0f, 0.0f};
			Node->mAnchorMax = {1.0f, 1.0f};
			Node->mOffsetLeft = 0.0f;
			Node->mOffsetTop = 0.0f;
			Node->mOffsetRight = 0.0f;
			Node->mOffsetBottom = 0.0f;
			MarkDirty();
		}

		ImGui::SameLine();

		if (FEditorButtonWidget::Press("Center")) {
			Node->mAnchorMin = {0.5f, 0.5f};
			Node->mAnchorMax = {0.5f, 0.5f};
			Node->mAlignment = {0.5f, 0.5f};
			Node->mOffsetLeft = 0.0f;
			Node->mOffsetTop = 0.0f;
			Node->mOffsetRight = 320.0f;
			Node->mOffsetBottom = 48.0f;
			MarkDirty();
		}

		ImGui::SameLine();

		if (FEditorButtonWidget::Press("Bottom Bar")) {
			Node->mAnchorMin = {0.15f, 0.85f};
			Node->mAnchorMax = {0.85f, 0.85f};
			Node->mOffsetLeft = 0.0f;
			Node->mOffsetTop = -12.0f;
			Node->mOffsetRight = 0.0f;
			Node->mOffsetBottom = 24.0f;
			MarkDirty();
		}

		if (BeginWidgetProperties("WidgetLayout")) {
			float AnchorMinValues[]{Node->mAnchorMin.x, Node->mAnchorMin.y};
			BeginWidgetProperty("Anchor Min");
			if (FEditorSliderWidget::EditValue("##AnchorMin", AnchorMinValues, 0.0f, 1.0f, "%.3f", 0.01f)) {
				Node->mAnchorMin = {AnchorMinValues[0], AnchorMinValues[1]};
				MarkDirty();
			}

			float AnchorMaxValues[]{Node->mAnchorMax.x, Node->mAnchorMax.y};
			BeginWidgetProperty("Anchor Max");
			if (FEditorSliderWidget::EditValue("##AnchorMax", AnchorMaxValues, 0.0f, 1.0f, "%.3f", 0.01f)) {
				Node->mAnchorMax = {AnchorMaxValues[0], AnchorMaxValues[1]};
				MarkDirty();
			}

			BeginWidgetProperty("Offset Left");
			if (FEditorSliderWidget::EditValue("##OffsetLeft", Node->mOffsetLeft, 0.0f, 0.0f, "%.3f", 1.0f)) {
				MarkDirty();
			}

			BeginWidgetProperty("Offset Top");
			if (FEditorSliderWidget::EditValue("##OffsetTop", Node->mOffsetTop, 0.0f, 0.0f, "%.3f", 1.0f)) {
				MarkDirty();
			}

			BeginWidgetProperty("Offset Right / Width");
			if (FEditorSliderWidget::EditValue("##OffsetRight", Node->mOffsetRight, 0.0f, 0.0f, "%.3f", 1.0f)) {
				MarkDirty();
			}

			BeginWidgetProperty("Offset Bottom / Height");
			if (FEditorSliderWidget::EditValue("##OffsetBottom", Node->mOffsetBottom, 0.0f, 0.0f, "%.3f", 1.0f)) {
				MarkDirty();
			}

			float AlignmentValues[]{Node->mAlignment.x, Node->mAlignment.y};
			BeginWidgetProperty("Alignment");
			if (FEditorSliderWidget::EditValue("##Alignment", AlignmentValues, 0.0f, 1.0f, "%.3f", 0.01f)) {
				Node->mAlignment = {AlignmentValues[0], AlignmentValues[1]};
				MarkDirty();
			}

			ImGui::EndTable();
		}
	}

	if (FEditorSectionWidget::DrawHeader("Appearance", ImGuiTreeNodeFlags_DefaultOpen) && BeginWidgetProperties("WidgetAppearance")) {
		if (Node->mType == Engine::EWidgetNodeType::Image || Node->mType == Engine::EWidgetNodeType::TextBlock || Node->mType == Engine::EWidgetNodeType::Button) {
			BeginWidgetProperty("Color");
			if (FEditorColorInputWidget::EditValue("##Color", Node->mColor)) {
				MarkDirty();
			}
		}

		if (Node->mType == Engine::EWidgetNodeType::Image) {
			const char* TexturePreview{Node->mTexturePath.empty() ? "None (Solid Color)" : Node->mTexturePath.c_str()};

			BeginWidgetProperty("Texture");
			FEditorComboWidget::DrawPopup("##Texture", TexturePreview, [&]() {
				if (FEditorButtonWidget::Press("None (Solid Color)", EEditorButtonStyle::Selectable, Node->mTexturePath.empty())) {
					Node->mTexturePath.clear();
					MarkDirty();
				}

				for (const Editor::FEditorAssetEntry& Entry : mCatalog.GetEntries()) {
					if (Entry.GetType().has_value() && Entry.GetType().value() == Asset::EAssetType::Texture) {
						const Core::FString PathStr{Core::FilePath::ToGenericUtf8(Entry.GetPath())};
						const bool Selected{Node->mTexturePath == PathStr};

						if (FEditorButtonWidget::Press(PathStr.c_str(), EEditorButtonStyle::Selectable, Selected)) {
							Node->mTexturePath = PathStr;
							MarkDirty();
						}
					}
				}
			});
			if (!Node->mTexturePath.empty()) {
				BeginWidgetProperty("Slice Margin (px)");
				if (FEditorSliderWidget::EditValue("##SliceMargin", Node->mSliceMargin, 0.0f, 128.0f, "%.0f", 1.0f)) {
					MarkDirty();
				}
			}
		}

		if (Node->mType == Engine::EWidgetNodeType::TextBlock || Node->mType == Engine::EWidgetNodeType::Button) {
			Core::TStaticArray<char, 256> TextBuffer{};
			const std::size_t TextLen{std::min(Node->mText.size(), TextBuffer.size() - 1u)};
			std::memcpy(TextBuffer.data(), Node->mText.data(), TextLen);
			TextBuffer[TextLen] = '\0';

			BeginWidgetProperty("Text");
			if (FEditorTextInputWidget::EditValue("##Text", TextBuffer)) {
				Node->mText = Core::FString{TextBuffer.data()};
				MarkDirty();
			}

			BeginWidgetProperty("Font Size");
			if (FEditorSliderWidget::EditValue("##FontSize", Node->mFontSize, 8.0f, 96.0f, "%.3f", 0.5f)) {
				MarkDirty();
			}

			// 프로젝트 Content/Fonts에 구운 아틀라스(<이름>.json + .png)를 고릅니다. 미리보기는 기본 글꼴로 그립니다.
			BeginWidgetProperty("Font");
			FEditorComboWidget::DrawPopup("##Font", Node->mFontName.empty() ? "Default" : Node->mFontName.c_str(), [&]() {
				if (FEditorButtonWidget::Press("Default", EEditorButtonStyle::Selectable, Node->mFontName.empty())) {
					Node->mFontName.clear();
					MarkDirty();
				}

				std::error_code FontError{};

				for (const auto& Entry : std::filesystem::directory_iterator{mAssets.GetContentRoot() / "Fonts", FontError}) {
					std::filesystem::path Image{Entry.path()};
					Image.replace_extension(L".png");

					if (Entry.path().extension() != L".json" || !std::filesystem::is_regular_file(Image, FontError)) {
						continue;
					}

					const Core::FString FontName{Core::FilePath::ToUtf8(Entry.path().stem())};

					if (FEditorButtonWidget::Press(FontName.c_str(), EEditorButtonStyle::Selectable, Node->mFontName == FontName)) {
						Node->mFontName = FontName;
						MarkDirty();
					}
				}
			});
		}

		if (Node->mType == Engine::EWidgetNodeType::TextBlock) {
			const char* HorizontalNames[]{"Left", "Center", "Right"};
			int Horizontal{static_cast<int>(Node->mHorizontalAlignment)};

			BeginWidgetProperty("Horizontal Align");
			if (FEditorComboWidget::EditIndex("##HorizontalAlign", Horizontal, HorizontalNames)) {
				Node->mHorizontalAlignment = static_cast<Engine::EWidgetHorizontalAlignment>(Horizontal);
				MarkDirty();
			}

			const char* VerticalNames[]{"Top", "Center", "Bottom"};
			int Vertical{static_cast<int>(Node->mVerticalAlignment)};

			BeginWidgetProperty("Vertical Align");
			if (FEditorComboWidget::EditIndex("##VerticalAlign", Vertical, VerticalNames)) {
				Node->mVerticalAlignment = static_cast<Engine::EWidgetVerticalAlignment>(Vertical);
				MarkDirty();
			}
		}

		if (Node->mType == Engine::EWidgetNodeType::ProgressBar) {
			BeginWidgetProperty("Default Percent");
			if (FEditorSliderWidget::EditValue("##DefaultPercent", Node->mPercent, 0.0f, 1.0f)) {
				MarkDirty();
			}

			BeginWidgetProperty("Background Color");
			if (FEditorColorInputWidget::EditValue("##BackgroundColor", Node->mBackgroundColor)) {
				MarkDirty();
			}

			BeginWidgetProperty("Fill Color");
			if (FEditorColorInputWidget::EditValue("##FillColor", Node->mFillColor)) {
				MarkDirty();
			}

			BeginWidgetProperty("Border Color");
			if (FEditorColorInputWidget::EditValue("##BorderColor", Node->mBorderColor)) {
				MarkDirty();
			}

			BeginWidgetProperty("Border Thickness");
			if (FEditorSliderWidget::EditValue("##BorderThickness", Node->mBorderThickness, 0.0f, 16.0f, "%.3f", 0.25f)) {
				MarkDirty();
			}

			const char* FillTypeNames[]{"Left To Right", "Right To Left", "Bottom To Top"};
			int FillType{static_cast<int>(Node->mFillType)};

			BeginWidgetProperty("Fill Type");
			if (FEditorComboWidget::EditIndex("##FillType", FillType, FillTypeNames)) {
				Node->mFillType = static_cast<Engine::EProgressBarFillType>(FillType);
				MarkDirty();
			}
		}

		ImGui::EndTable();
	}
}

void FWidgetEditorToolkit::AddDefaultNode(Uint8 NodeTypeValue) {
	if (mWorkingCopy == nullptr) {
		return;
	}

	const Engine::EWidgetNodeType Type{static_cast<Engine::EWidgetNodeType>(NodeTypeValue)};
	Engine::FWidgetNodeData Node{};
	Node.mType = Type;
	Node.mName = Core::FString{NodeTypeLabel(Type)} + "_" + std::to_string(mWorkingCopy->GetNodes().size() + 1u);
	Node.mZOrder = static_cast<Int32>(mWorkingCopy->GetNodes().size());
	Node.mAnchorMin = {0.5f, 0.5f};
	Node.mAnchorMax = {0.5f, 0.5f};
	Node.mAlignment = {0.5f, 0.5f};

	if (Type == Engine::EWidgetNodeType::ProgressBar) {
		Node.mBindingRole = Engine::EWidgetBindingRole::LoadingProgress;
		Node.mOffsetRight = 420.0f;
		Node.mOffsetBottom = 24.0f;
	} else if (Type == Engine::EWidgetNodeType::TextBlock) {
		Node.mText = "New Text";
		Node.mOffsetRight = 240.0f;
		Node.mOffsetBottom = 36.0f;
	} else if (Type == Engine::EWidgetNodeType::Button) {
		Node.mText = "Button";
		Node.mColor = {0.20f, 0.26f, 0.34f, 0.95f};
		Node.mOffsetRight = 180.0f;
		Node.mOffsetBottom = 44.0f;
	} else {
		Node.mColor = {0.16f, 0.20f, 0.28f, 0.90f};
		Node.mOffsetRight = 240.0f;
		Node.mOffsetBottom = 140.0f;
	}

	mSelectedIndex = static_cast<Int32>(mWorkingCopy->AddNode(Node));
	MarkDirty();
}

Engine::FWidgetNodeData* FWidgetEditorToolkit::GetSelectedNode() {
	if (mWorkingCopy == nullptr || mSelectedIndex < 0) {
		return nullptr;
	}

	return mWorkingCopy->GetNode(static_cast<Index_t>(mSelectedIndex));
}
