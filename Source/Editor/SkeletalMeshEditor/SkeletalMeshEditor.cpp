#include "EnginePCH.h"

#include "Editor/SkeletalMeshEditor/SkeletalMeshEditor.h"

#include "Asset/AssetManager.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/Actor/DirectionalLightActor.h"
#include "GameFramework/Actor/StaticMeshActor.h"
#include "Render/Mesh.h"
#include "Render/RenderCommand.h"

#include <imgui.h>
#include <cfloat>
#include <format>

FSkeletalMeshEditor::FSkeletalMeshEditor(const FString& InAssetName, FMockSkinnedMesh InMesh, int32 InEditorId)
	: AssetName(InAssetName)
	, EditorId(InEditorId)
	, Mesh(std::move(InMesh))
	, WindowTitle(std::format("{} - Skeletal Mesh Editor###SkeletalMeshEditor{}", InAssetName, InEditorId))
{
	CreatePreviewScene();
}

FSkeletalMeshEditor::~FSkeletalMeshEditor()
{
	// PIE 종료와 같은 순서. 액터는 월드가 지운다
	// TODO: 렌더가 붙으면 GPU가 이 월드의 자원을 쓰는 중에 지우지 않는지 확인
	if (PreviewWorld)
	{
		PreviewWorld->ClearWorld();
		delete PreviewWorld;
		PreviewWorld = nullptr;
		FloorActor = nullptr;
	}
}

void FSkeletalMeshEditor::Tick(float DeltaTime)
{
	// Tick이 OnRender보다 먼저 돌기 때문에 지난 프레임의 가시성으로 판단한다 (1프레임 지연은 무시 가능)
	if (!bIsVisible)
	{
		return;
	}

	// Editor 타입이라 게임 Tick 없이 Transform 갱신만 한다
	PreviewWorld->Tick(DeltaTime);

	// 렌더(RenderMultipleViewports)가 Tick 뒤에 오므로 여기서 타깃과 카메라를 맞춰 둔다
	UpdateRenderTargets();
	UpdatePreviewCamera();
}

void FSkeletalMeshEditor::UpdateRenderTargets()
{
	if (DesiredWidth == 0 || DesiredHeight == 0)
	{
		return;
	}
	if (DesiredWidth == TargetWidth && DesiredHeight == TargetHeight)
	{
		return;
	}

	// PIE 창 타깃과 같은 구성. Fog가 깊이를 읽으므로 깊이는 TYPELESS로 만든다
	D3D11_TEXTURE2D_DESC Desc{};
	Desc.Width = DesiredWidth;
	Desc.Height = DesiredHeight;
	Desc.MipLevels = 1;
	Desc.ArraySize = 1;
	Desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	Desc.SampleDesc.Count = 1;
	Desc.Usage = D3D11_USAGE_DEFAULT;
	Desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
	ColorTarget = RenderCommand::CreateTexture2D(Desc);

	Desc.Format = DXGI_FORMAT_R24G8_TYPELESS;
	Desc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
	DepthTarget = RenderCommand::CreateTexture2D(Desc);

	Desc.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
	Desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
	HDRTarget = RenderCommand::CreateTexture2D(Desc);

	RenderingInfo.ColorRenderTargets.Reset();
	RenderingInfo.ViewportSetting.Width = DesiredWidth;
	RenderingInfo.ViewportSetting.Height = DesiredHeight;
	FRenderingDesc ColorDesc{};
	ColorDesc.Texture = ColorTarget.get();
	RenderingInfo.ColorRenderTargets.Add(ColorDesc);
	RenderingInfo.DepthStencil.Texture = DepthTarget.get();

	TargetWidth = DesiredWidth;
	TargetHeight = DesiredHeight;
	ViewportClient.SetViewRect({ 0.0f, 0.0f, static_cast<float>(TargetWidth), static_cast<float>(TargetHeight) });
}

void FSkeletalMeshEditor::UpdatePreviewCamera()
{
	// 메시 높이의 가운데를 본다. 정점이 없으면(Humanoid) 키 170cm 기준
	float MinZ = 0.0f;
	float MaxZ = 170.0f;
	if (Mesh.Vertices.Num() > 0)
	{
		MinZ = FLT_MAX;
		MaxZ = -FLT_MAX;
		for (const FMockSkinnedVertex& Vertex : Mesh.Vertices)
		{
			MinZ = Vertex.Position.Z < MinZ ? Vertex.Position.Z : MinZ;
			MaxZ = Vertex.Position.Z > MaxZ ? Vertex.Position.Z : MaxZ;
		}
	}

	const float Height = MaxZ - MinZ > 1.0f ? MaxZ - MinZ : 1.0f;
	const FVector Target(0.0f, 0.0f, (MinZ + MaxZ) * 0.5f);
	// 캐릭터가 +X를 바라보므로 +X 쪽에서 -X 방향으로 본다
	const FVector Location = Target + FVector(Height * 2.0f, 0.0f, Height * 0.2f);

	const FCameraProjection Projection{ EProjectionMode::Perspective, 60.0f, 1000.0f, 1.0f, 10000.0f };
	ViewportClient.SetCameraOverride(Location, Target - Location, Projection);
}

void FSkeletalMeshEditor::CreatePreviewScene()
{
	// 게임 Tick이 돌지 않는 Editor 타입
	PreviewWorld = UWorld::CreateWorld(EWorldType::Editor, false);

	// -X 방향으로 40도 내려 비춘다.
	const FTransform LightTransform(FRotator(40.0f, 180.0f, 0.0f), FVector(0.0f, 0.0f, 300.0f));
	PreviewWorld->SpawnActor<ADirectionalLightActor>(NAME_None, &LightTransform);

	// 10m x 10m
	const FTransform FloorTransform(FRotator(0.0f, 0.0f, 0.0f), FVector(0.0f, 0.0f, ComputeFloorHeight()), FVector(1000.0f, 1000.0f, 1.0f));
	FloorActor = PreviewWorld->SpawnActor<AStaticMeshActor>(NAME_None, &FloorTransform);
	// AStaticMeshActor::SetPrimitiveType은 비어 있어서 메시를 직접 지정한다
	FloorActor->GetStaticMeshComponent()->SetStaticMesh(UAssetManager::GetAssetByPath<UStaticMesh>("Plane"));
	FloorActor->GetStaticMeshComponent()->SetVisible(bShowFloor);

	// TODO: USkeletalMeshComponent가 생기면 여기서 메시 액터 배치
}

float FSkeletalMeshEditor::ComputeFloorHeight() const
{
	if (Mesh.Vertices.Num() == 0)
	{
		return 0.0f;
	}

	float MinZ = FLT_MAX;
	for (const FMockSkinnedVertex& Vertex : Mesh.Vertices)
	{
		MinZ = Vertex.Position.Z < MinZ ? Vertex.Position.Z : MinZ;
	}
	return MinZ;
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

void FSkeletalMeshEditor::DrawViewport()
{
	// 툴바 한 줄
	if (ImGui::Checkbox("Show Floor", &bShowFloor))
	{
		FloorActor->GetStaticMeshComponent()->SetVisible(bShowFloor);
	}
	ImGui::SameLine();
	ImGui::Text("Bones: %d  Vertices: %d  Triangles: %d",
		Mesh.Bones.Num(), Mesh.Vertices.Num(), Mesh.Indices.Num() / 3);

	// 남은 영역 크기를 기록해 두면 다음 Tick에서 타깃을 맞춘다 (1프레임 지연)
	const ImVec2 Avail = ImGui::GetContentRegionAvail();
	DesiredWidth = Avail.x > 1.0f ? static_cast<uint32>(Avail.x) : 0;
	DesiredHeight = Avail.y > 1.0f ? static_cast<uint32>(Avail.y) : 0;

	if (ColorTarget)
	{
		ImGui::Image((ImTextureID)ColorTarget->GetSRV(), ImVec2(static_cast<float>(TargetWidth), static_cast<float>(TargetHeight)));
	}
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