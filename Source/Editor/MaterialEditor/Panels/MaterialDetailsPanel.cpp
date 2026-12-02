#include "EnginePCH.h"
#include "MaterialDetailsPanel.h"
#include "Editor/MaterialEditor/MaterialEditor.h"
#include "Editor/EditorUI/EditorStyle.h"
#include "Editor/KurisuEd/EditorDragDrop.h"
#include "Asset/AssetManager.h"
#include "Render/Material.h"
#include "Render/Texture2D.h"
#include "UObject/UObjectIterator.h"

#include <filesystem>

namespace
{
	FString GetTextureDisplayName(const FString& Path)
	{
		if (Path.empty()) return "None";
		std::filesystem::path P(Path);
		return P.stem().string();
	}

	bool BeginMaterialPropTable(const char* TableId)
	{
		if (!ImGui::BeginTable(TableId, 2, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp))
		{
			return false;
		}
		ImGui::TableSetupColumn("Label", ImGuiTableColumnFlags_WidthStretch, 0.42f);
		ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 0.58f);
		return true;
	}

	void DrawPropRowLabel(const char* Label)
	{
		ImGui::TableNextRow();
		ImGui::TableSetColumnIndex(0);
		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(Label);
		ImGui::TableSetColumnIndex(1);
	}

	bool DrawMaterialTextureRow(const char* Label, const char* Id, UMaterial* Material, int32 SlotIndex)
	{
		bool bChanged = false;
		UTexture2D* Current = Material->GetTexture(SlotIndex);
		const float ThumbSize = EditorStyle::Scale(44.0f);
		const float ItemThumbSize = EditorStyle::Scale(22.0f);

		DrawPropRowLabel(Label);
		ImGui::PushID(Id);

		if (Current && Current->GetResource() && Current->GetResource()->GetSRV())
		{
			ImGui::Image((ImTextureID)Current->GetResource()->GetSRV(), ImVec2(ThumbSize, ThumbSize));
		}
		else
		{
			ImGui::Button("None", ImVec2(ThumbSize, ThumbSize));
		}

		if (ImGui::BeginDragDropTarget())
		{
			if (const ImGuiPayload* Payload = ImGui::AcceptDragDropPayload(EditorDragDrop::Texture))
			{
				UTexture2D* Dropped = *static_cast<UTexture2D**>(Payload->Data);
				if (Dropped != Current)
				{
					Material->SetTexture(SlotIndex, Dropped);
					Current = Dropped;
					bChanged = true;
				}
			}
			ImGui::EndDragDropTarget();
		}

		ImGui::SameLine();
		ImGui::BeginGroup();

		const FString CurrentPath = Current ? Current->GetPath() : "";
		const FString DisplayName = Current ? GetTextureDisplayName(CurrentPath) : "None";
		ImGui::SetNextItemWidth(-EditorStyle::Scale(28.0f));
		if (ImGui::BeginCombo("##TexCombo", DisplayName.c_str()))
		{
			if (ImGui::Selectable("None", Current == nullptr) && Current != nullptr)
			{
				Material->SetTexture(SlotIndex, nullptr);
				Current = nullptr;
				bChanged = true;
			}

			for (TObjectIterator<UTexture2D> It; It; ++It)
			{
				UTexture2D* Tex = *It;
				if (!Tex->GetResource() || !Tex->GetResource()->GetSRV() || Tex->GetPath().empty())
				{
					continue;
				}
				const FString TexPath = Tex->GetPath();
				if (TexPath == "WhiteTexture" || TexPath == "FlatNormalTexture")
				{
					continue;
				}
				const bool bSelected = (Tex == Current);
				ImGui::PushID(Tex);
				ImGui::Image((ImTextureID)Tex->GetResource()->GetSRV(), ImVec2(ItemThumbSize, ItemThumbSize));
				ImGui::SameLine();
				if (ImGui::Selectable(GetTextureDisplayName(TexPath).c_str(), bSelected, ImGuiSelectableFlags_None, ImVec2(0.0f, ItemThumbSize)) && !bSelected)
				{
					Material->SetTexture(SlotIndex, Tex);
					Current = Tex;
					bChanged = true;
				}
				if (ImGui::IsItemHovered())
				{
					ImGui::SetTooltip("%s", TexPath.c_str());
				}
				ImGui::PopID();
			}

			for (const FString& UnloadedPath : UAssetManager::GetUnloadedAssetPaths(EAssetType::Texture))
			{
				ImGui::PushID(UnloadedPath.c_str());
				ImGui::Dummy(ImVec2(ItemThumbSize, ItemThumbSize));
				ImGui::SameLine();
				if (ImGui::Selectable(GetTextureDisplayName(UnloadedPath).c_str(), false, ImGuiSelectableFlags_None, ImVec2(0.0f, ItemThumbSize)))
				{
					if (UTexture2D* Loaded = UAssetManager::GetAssetByPath<UTexture2D>(UnloadedPath))
					{
						Material->SetTexture(SlotIndex, Loaded);
						Current = Loaded;
						bChanged = true;
					}
				}
				if (ImGui::IsItemHovered())
				{
					ImGui::SetTooltip("%s", UnloadedPath.c_str());
				}
				ImGui::PopID();
			}
			ImGui::EndCombo();
		}
		if (ImGui::IsItemHovered() && Current)
		{
			ImGui::SetTooltip("%s", CurrentPath.c_str());
		}

		ImGui::SameLine();
		ImGui::BeginDisabled(Current == nullptr);
		if (ImGui::Button("X", ImVec2(EditorStyle::Scale(22.0f), 0.0f)))
		{
			Material->SetTexture(SlotIndex, nullptr);
			bChanged = true;
		}
		ImGui::EndDisabled();

		if (Current)
		{
			ImGui::TextDisabled("%s", CurrentPath.c_str());
		}
		else
		{
			ImGui::TextDisabled("Drop texture here or pick above");
		}

		ImGui::EndGroup();
		ImGui::PopID();
		return bChanged;
	}
}

FMaterialDetailsPanel::FMaterialDetailsPanel(FMaterialEditor& InEditor)
	: FMaterialEditorPanel(InEditor, "Details & Parameters")
{
}

void FMaterialDetailsPanel::DrawContent()
{
	UMaterial* Material = Editor.GetMaterial();
	if (!Material)
	{
		ImGui::TextDisabled("No material loaded.");
		return;
	}

	ImGui::TextDisabled("Asset: %s", Editor.GetAssetPath().c_str());
	ImGui::Separator();

	bool bModified = false;

	// ── 섹션 1: Material (UE 머티리얼 디테일 영역) ──
	if (ImGui::CollapsingHeader("Material", ImGuiTreeNodeFlags_DefaultOpen))
	{
		if (BeginMaterialPropTable("##MatDetailsTable"))
		{
			// Material Domain
			DrawPropRowLabel("Material Domain");
			ImGui::SetNextItemWidth(-1.0f);
			const char* DomainNames[] = { "Surface", "Particle", "Decal", "UI" };
			int32 DomainIdx = static_cast<int32>(Material->MaterialDomain);
			if (ImGui::Combo("##MaterialDomain", &DomainIdx, DomainNames, IM_ARRAYSIZE(DomainNames)))
			{
				Material->MaterialDomain = static_cast<EMaterialDomain>(DomainIdx);
				bModified = true;
			}

			// Blend Mode
			DrawPropRowLabel("Blend Mode");
			ImGui::SetNextItemWidth(-1.0f);
			const char* BlendNames[] = { "Opaque", "Masked", "Translucent", "Additive" };
			int32 BlendIdx = static_cast<int32>(Material->BlendMode);
			if (ImGui::Combo("##BlendMode", &BlendIdx, BlendNames, IM_ARRAYSIZE(BlendNames)))
			{
				Material->BlendMode = static_cast<EMaterialBlendMode>(BlendIdx);
				bModified = true;
			}

			// Shading Model
			DrawPropRowLabel("Shading Model");
			ImGui::SetNextItemWidth(-1.0f);
			const char* ShadingNames[] = { "Default Lit", "Unlit" };
			int32 ShadingIdx = static_cast<int32>(Material->ShadingModel);
			if (ImGui::Combo("##ShadingModel", &ShadingIdx, ShadingNames, IM_ARRAYSIZE(ShadingNames)))
			{
				Material->ShadingModel = static_cast<EMaterialShadingModel>(ShadingIdx);
				bModified = true;
			}

			// Two Sided
			DrawPropRowLabel("Two Sided");
			if (ImGui::Checkbox("##TwoSided", &Material->bTwoSided))
			{
				bModified = true;
			}

			// Terrain Splat (켜면 Parameters의 텍스처 칸이 레이어 4장으로 바뀐다)
			DrawPropRowLabel("Terrain Splat");
			if (ImGui::Checkbox("##TerrainSplat", &Material->bUseTerrainSplat))
			{
				bModified = true;
			}

			if (Material->bUseTerrainSplat)
			{
				DrawPropRowLabel("Terrain Tile Scale");
				ImGui::SetNextItemWidth(-1.0f);
				// 1 m당 반복 횟수: 1.0 = 1 m마다 한 장, 0.25 = 4 m마다 한 장
				if (ImGui::DragFloat("##TerrainTileScale", &Material->TerrainTileScale, 0.01f, 0.001f, 100.0f, "%.3f /m",
					ImGuiSliderFlags_AlwaysClamp))
				{
					bModified = true;
				}
				if (ImGui::IsItemHovered())
					ImGui::SetTooltip("Layer texture repeats per meter (1.0 = one tile per 1 m)");
			}

			// Opacity Mask Clip Value (Masked일 때만 활성화)
			DrawPropRowLabel("Opacity Mask Clip Value");
			ImGui::BeginDisabled(!Material->IsMasked());
			ImGui::SetNextItemWidth(-1.0f);
			if (ImGui::DragFloat("##MaskClipValue", &Material->OpacityMaskClipValue, 0.01f, 0.0f, 1.0f, "%.3f"))
			{
				bModified = true;
			}
			ImGui::EndDisabled();

			// Sampler State
			DrawPropRowLabel("Sampler State");
			ImGui::SetNextItemWidth(-1.0f);
			const char* SamplerNames[] = { "Linear Clamp", "Linear Wrap", "Point Clamp", "Linear Wrap U / Clamp V" };
			const ESamplerState SamplerValues[] = {
				ESamplerState::LinearClamp,
				ESamplerState::LinearWrap,
				ESamplerState::PointClamp,
				ESamplerState::LinearWrapUClampV
			};
			int32 SamplerIdx = 0;
			for (int32 i = 0; i < IM_ARRAYSIZE(SamplerValues); ++i)
			{
				if (Material->SamplerState == SamplerValues[i])
				{
					SamplerIdx = i;
					break;
				}
			}
			if (ImGui::Combo("##SamplerState", &SamplerIdx, SamplerNames, IM_ARRAYSIZE(SamplerNames)))
			{
				Material->SamplerState = SamplerValues[SamplerIdx];
				bModified = true;
			}

			ImGui::EndTable();
		}
	}

	// ── 섹션 2: Parameters (UE 머티리얼 파라미터 영역 통합) ──
	if (ImGui::CollapsingHeader("Parameters", ImGuiTreeNodeFlags_DefaultOpen))
	{
		if (BeginMaterialPropTable("##MatParamsTable"))
		{
			// Base Color
			DrawPropRowLabel("Base Color");
			ImGui::SetNextItemWidth(-1.0f);
			if (ImGui::ColorEdit4("##BaseColor", &Material->BaseColor.X))
			{
				bModified = true;
			}

			if (Material->bUseTerrainSplat)
			{
				// Terrain Splat 모드: SplatMap은 ALandscapeActor::SplatMap(t18)·SplatMap2(t19)에서 받으므로 머티리얼에 두지 않는다.
				// SplatMap1용: 0~3번 = 레이어 albedo, 4~7번 = 레이어 normal (일반 머티리얼 경로로 t0~t7 바인딩)
				// SplatMap2용: 8~11번 = 레이어 albedo, 12~15번 = 레이어 normal (LandscapeVertexFactory가 t20~t27 바인딩)
				// 레이어 세트 = SplatMap 1장분(albedo 4 + normal 4 = 텍스처 8장). 셰이더가 SplatMap 2장까지만 읽으므로 최대 2세트.
				// 세트 수는 따로 저장하지 않고 Textures 길이로 정한다 (8장 초과면 2세트). + 는 배열을 16칸으로 늘리고, - 는 8칸으로 줄인다.
				constexpr int32 TexturesPerLayerSet = 8;
				constexpr int32 MaxLayerSets = 2;
				const int32 NumLayerSets = Material->Textures.Num() > TexturesPerLayerSet ? MaxLayerSets : 1;

				static const char* const ChannelNames[4] = { "R", "G", "B", "A" };
				int32 RemoveLayerSet = -1;
				for (int32 Set = 0; Set < NumLayerSets; ++Set)
				{
					ImGui::PushID(Set);
					const int32 Base = Set * TexturesPerLayerSet;

					// 세트 머리 행: 이름 + (2번째 세트만) 제거 버튼
					char HeaderLabel[32];
					std::snprintf(HeaderLabel, sizeof(HeaderLabel), "Layer Set %d (SplatMap%s)", Set + 1, Set == 0 ? "" : "2");
					DrawPropRowLabel(HeaderLabel);
					if (Set > 0 && ImGui::Button("-##RemoveLayerSet"))
						RemoveLayerSet = Set;

					for (int32 Ch = 0; Ch < 4; ++Ch)
					{
						char Label[32];
						char Id[32];
						std::snprintf(Label, sizeof(Label), "  Layer %s", ChannelNames[Ch]);
						std::snprintf(Id, sizeof(Id), "Layer%d%s", Set, ChannelNames[Ch]);
						bModified |= DrawMaterialTextureRow(Label, Id, Material, Base + Ch);
					}
					for (int32 Ch = 0; Ch < 4; ++Ch)
					{
						char Label[32];
						char Id[32];
						std::snprintf(Label, sizeof(Label), "  Normal %s", ChannelNames[Ch]);
						std::snprintf(Id, sizeof(Id), "Normal%d%s", Set, ChannelNames[Ch]);
						bModified |= DrawMaterialTextureRow(Label, Id, Material, Base + 4 + Ch);
					}
					ImGui::PopID();
				}

				// 세트 추가 행. 그리는 도중에 배열을 바꾸지 않도록 루프 밖에서 처리한다
				if (NumLayerSets < MaxLayerSets)
				{
					DrawPropRowLabel("Add Layer Set");
					if (ImGui::Button("+##AddLayerSet"))
					{
						Material->Textures.SetNum(MaxLayerSets * TexturesPerLayerSet);	// 새 칸은 nullptr
						bModified = true;
					}
				}
				if (RemoveLayerSet > 0)
				{
					Material->Textures.SetNum(RemoveLayerSet * TexturesPerLayerSet);	// 그 세트의 텍스처 8장 삭제
					bModified = true;
				}
			}
			else
			{
				// Base Color Texture (Albedo)
				bModified |= DrawMaterialTextureRow("Base Color Texture", "BaseColorTex", Material, 0);

				// Normal Map
				bModified |= DrawMaterialTextureRow("Normal Map", "NormalTex", Material, 1);
			}

			// Flip Normal Y
			DrawPropRowLabel("Flip Normal Y");
			if (ImGui::Checkbox("##FlipNormalY", &Material->bFlipNormalY))
			{
				bModified = true;
			}

			// Specular Color & Shininess (Lit일 때 주로 사용)
			ImGui::BeginDisabled(Material->IsUnlit());
			DrawPropRowLabel("Specular Color");
			ImGui::SetNextItemWidth(-1.0f);
			if (ImGui::ColorEdit3("##SpecularColor", &Material->SpecularColor.X))
			{
				bModified = true;
			}

			DrawPropRowLabel("Shininess");
			ImGui::SetNextItemWidth(-1.0f);
			if (ImGui::DragFloat("##Shininess", &Material->Shininess, 0.5f, 1.0f, 256.0f))
			{
				bModified = true;
			}
			ImGui::EndDisabled();

			// UV Scroll Speed
			DrawPropRowLabel("UV Scroll Speed");
			ImGui::SetNextItemWidth(-1.0f);
			if (ImGui::DragFloat2("##UVScrollSpeed", &Material->UVScrollSpeed.X, 0.01f))
			{
				bModified = true;
			}

			ImGui::EndTable();
		}
	}

	if (bModified)
	{
		Editor.MarkDirty();
	}
}
