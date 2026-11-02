#include "EnginePCH.h"

#include "Editor/SkeletalMeshEditor/SkeletalMeshEditorManager.h"

#include <imgui.h>

bool FSkeletalMeshEditorManager::Init()
{
	return true;
}

void FSkeletalMeshEditorManager::Tick(float DeltaTime)
{
	// 지난 프레임에 닫힌 창 정리. ImGui가 그 창의 SRV를 다 그린 뒤라 안전하다
	for (int32 i = Editors.Num() - 1; i >= 0; --i)
	{
		if (!Editors[i]->IsOpen())
		{
			Editors.RemoveAt(i);
		}
	}

	// FEditorUI는 Window 메뉴로 꺼진 패널도 Tick을 부르므로 여기서 막는다
	if (!IsOpen())
	{
		return;
	}

	for (auto& Editor : Editors)
	{
		Editor->Tick(DeltaTime);
	}
}

void FSkeletalMeshEditorManager::OnRender()
{
	DrawDebugLauncher();

	for (auto& Editor : Editors)
	{
		Editor->OnRender();
	}
}

void FSkeletalMeshEditorManager::OpenEditor(const FString& AssetName, FMockSkinnedMesh Mesh)
{
	for (auto& Editor : Editors)
	{	
		// TODO : 포인터 비교로 수정
		if (Editor->GetAssetName() == AssetName)
		{
			Editor->Focus();
			return;
		}
	}

	Editors.Add(MakeUnique<FSkeletalMeshEditor>(AssetName, std::move(Mesh), NextEditorId++));
}

void FSkeletalMeshEditorManager::GetPreviewsToRender(TArray<const FSkeletalMeshEditor*>& OutEditors) const
{
	OutEditors.Reset();

	// 패널이 꺼지면 OnRender가 안 불려 에디터의 가시성이 갱신되지 않으므로 여기서 막는다
	if (!IsOpen())
	{
		return;
	}

	for (const auto& Editor : Editors)
	{
		if (Editor->ShouldRenderPreview())
		{
			OutEditors.Add(Editor.get());
		}
	}
}

void FSkeletalMeshEditorManager::DrawDebugLauncher()
{
	ImGui::SetNextWindowSize(ImVec2(260, 120), ImGuiCond_FirstUseEver);
	if (!ImGui::Begin(GetPanelName()))
	{
		ImGui::End();
		return;
	}

	if (ImGui::Button("Open Mock Humanoid"))
	{
		FMockSkinnedMesh Mesh;
		Mesh.Bones = MockSkeleton::MakeHumanoid();
		OpenEditor("MockHumanoid", std::move(Mesh));
	}
	if (ImGui::Button("Open Mock Cylinder"))
	{
		OpenEditor("MockCylinder", MockSkeleton::MakeCylinder());
	}
	ImGui::Text("Open editors: %d", Editors.Num());

	ImGui::End();
}
