#include "EnginePCH.h"

#include "Editor/SkeletalMeshEditor/SkeletalMeshEditor.h"

#include <imgui.h>
#include <format>

FSkeletalMeshEditor::FSkeletalMeshEditor(const FString& InAssetName, FMockSkinnedMesh InMesh, int32 InEditorId)
	: AssetName(InAssetName)
	, Mesh(std::move(InMesh))
	, WindowTitle(std::format("{} - Skeletal Mesh Editor###SkeletalMeshEditor{}", InAssetName, InEditorId))
{
}

void FSkeletalMeshEditor::Tick(float DeltaTime)
{
	// Tick이 OnRender보다 먼저 돌기 때문에 지난 프레임의 가시성으로 판단한다 (1프레임 지연은 무시 가능)
	if (!bIsVisible)
	{
		return;
	}
}

void FSkeletalMeshEditor::OnRender()
{
	if (bFocusRequested)
	{
		ImGui::SetNextWindowFocus();
		bFocusRequested = false;
	}

	ImGui::SetNextWindowSize(ImVec2(1100, 650), ImGuiCond_FirstUseEver);
	bIsVisible = ImGui::Begin(WindowTitle.c_str(), &bIsOpen);
	if (!bIsVisible)
	{
		ImGui::End();
		return;
	}

	// 왼쪽 트리 | 가운데 뷰포트 | 오른쪽 디테일
	const float TreeWidth = 250.0f;
	const float DetailsWidth = 300.0f;
	const float AvailWidth = ImGui::GetContentRegionAvail().x;
	const float ViewportWidth = AvailWidth - TreeWidth - DetailsWidth - ImGui::GetStyle().ItemSpacing.x * 2.0f;

	ImGui::BeginChild("SkeletonTree", ImVec2(TreeWidth, 0), ImGuiChildFlags_Borders);
	DrawSkeletonTree();
	ImGui::EndChild();

	ImGui::SameLine();
	ImGui::BeginChild("Viewport", ImVec2(ViewportWidth > 100.0f ? ViewportWidth : 100.0f, 0), ImGuiChildFlags_Borders);
	DrawViewport();
	ImGui::EndChild();

	ImGui::SameLine();
	ImGui::BeginChild("Details", ImVec2(0, 0), ImGuiChildFlags_Borders);
	DrawDetails();
	ImGui::EndChild();

	ImGui::End();
}

// TODO: 계층 트리로 바꿀 예정
void FSkeletalMeshEditor::DrawSkeletonTree()
{
	ImGui::TextUnformatted("Skeleton Tree");
	ImGui::Separator();

	for (int32 i = 0; i < Mesh.Bones.Num(); ++i)
	{
		const FString Label = std::format("[{}] {}", i, Mesh.Bones[i].Name);
		if (ImGui::Selectable(Label.c_str(), SelectedBoneIndex == i))
		{
			SelectedBoneIndex = i;
		}
	}
}

// TODO : ImGui::Image
void FSkeletalMeshEditor::DrawViewport()
{
	ImGui::Text("Viewport (B4)");
	ImGui::Text("Bones: %d  Vertices: %d  Triangles: %d",
		Mesh.Bones.Num(), Mesh.Vertices.Num(), Mesh.Indices.Num() / 3);
}

// B8에서 Transform 편집으로 바꾼다.
void FSkeletalMeshEditor::DrawDetails()
{
	ImGui::TextUnformatted("Details");
	ImGui::Separator();

	if (SelectedBoneIndex < 0)
	{
		ImGui::TextDisabled("No bone selected");
		return;
	}

	const FMockBone& Bone = Mesh.Bones[SelectedBoneIndex];
	const FString ParentName = Bone.ParentIndex >= 0 ? Mesh.Bones[Bone.ParentIndex].Name : FString("None");
	ImGui::Text("Name   : %s", Bone.Name.c_str());
	ImGui::Text("Parent : %s", ParentName.c_str());
	ImGui::Text("Local  : (%.1f, %.1f, %.1f)",
		Bone.LocalBind.Location.X, Bone.LocalBind.Location.Y, Bone.LocalBind.Location.Z);
}