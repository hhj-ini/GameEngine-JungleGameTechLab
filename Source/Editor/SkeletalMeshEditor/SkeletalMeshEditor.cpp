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
#include <cmath>
#include <format>

FSkeletalMeshEditor::FSkeletalMeshEditor(const FString& InAssetName, FMockSkinnedMesh InMesh, int32 InEditorId)
	: AssetName(InAssetName)
	, EditorId(InEditorId)
	, Mesh(std::move(InMesh))
	// ### 뒤가 ImGui 창 ID. 에셋 이름으로 두어 imgui.ini에 에셋별 마지막 위치 / 도킹이 저장되게 한다
	// 같은 에셋은 Manager가 한 창만 열게 막으므로 ID가 겹치지 않는다
	, WindowTitle(std::format("{} - Skeletal Mesh Editor###SkeletalMeshEditor_{}", InAssetName, InAssetName))
{
	CreatePreviewScene();
	FocusOnMesh();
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

void FSkeletalMeshEditor::FocusOnMesh()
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
	OrbitTarget = FVector(0.0f, 0.0f, (MinZ + MaxZ) * 0.5f);
	// 캐릭터가 +X를 바라보므로 +X 쪽에서 살짝 내려다본다
	OrbitYaw = 180.0f;
	OrbitPitch = -10.0f;
	OrbitDistance = Height * 2.0f;
}

void FSkeletalMeshEditor::UpdatePreviewCamera()
{
	// 구면좌표 → 바라보는 방향. 카메라 위치 계산에 쓴다
	const float YawRad = OrbitYaw * (3.14159265f / 180.0f);
	const float PitchRad = OrbitPitch * (3.14159265f / 180.0f);
	const FVector Forward(std::cos(PitchRad) * std::cos(YawRad), std::cos(PitchRad) * std::sin(YawRad), std::sin(PitchRad));
	const FVector Location = OrbitTarget - Forward * OrbitDistance;

	// 이 엔진의 FRotator는 Pitch +가 아래라서 부호를 뒤집는다
	const FQuat Rotation = FRotator(-OrbitPitch, OrbitYaw, 0.0f).Quaternion();

	const FCameraProjection Projection{ EProjectionMode::Perspective, 60.0f, 1000.0f, 1.0f, 10000.0f };
	ViewportClient.SetCameraOverride(Location, Forward, Projection, &Rotation);
}

void FSkeletalMeshEditor::HandleViewportInput()
{
	const ImGuiIO& IO = ImGui::GetIO();

	// 이미지 위에서 누른 채 드래그 중일 때만
	if (ImGui::IsItemActive())
	{
		// 언리얼처럼 Alt + 좌클릭만 오빗. 그냥 좌클릭은 본 선택 / 기즈모용으로 남겨 둔다
		if (IO.KeyAlt && ImGui::IsMouseDown(ImGuiMouseButton_Left))
		{
			// 뒤집힌 상태에서는 화면 좌우도 반대이므로 Yaw 입력을 반전
			const bool bUpsideDown = std::cos(OrbitPitch * (3.14159265f / 180.0f)) < 0.0f;
			OrbitYaw += IO.MouseDelta.x * 0.3f * (bUpsideDown ? -1.0f : 1.0f);
			OrbitPitch -= IO.MouseDelta.y * 0.3f;
			// 계속 돌려도 값이 커지지 않게 -180 ~ 180으로 감싼다
			OrbitPitch = std::remainder(OrbitPitch, 360.0f);
		}
		else if (ImGui::IsMouseDown(ImGuiMouseButton_Middle))
		{
			// 화면 기준 오른쪽, 위쪽으로 대상 점을 옮긴다. 멀리 있을수록 크게 움직인다
			const float YawRad = OrbitYaw * (3.14159265f / 180.0f);
			const float PitchRad = OrbitPitch * (3.14159265f / 180.0f);
			const FVector Right(-std::sin(YawRad), std::cos(YawRad), 0.0f);
			const FVector Up(-std::sin(PitchRad) * std::cos(YawRad), -std::sin(PitchRad) * std::sin(YawRad), std::cos(PitchRad));
			const float PanSpeed = OrbitDistance * 0.02f;
			OrbitTarget = OrbitTarget - Right * (IO.MouseDelta.x * PanSpeed) + Up * (IO.MouseDelta.y * PanSpeed);
		}
		else if (ImGui::IsMouseDown(ImGuiMouseButton_Right))
		{
			const auto CalcForward = [this]()
			{
				const float YawRad = OrbitYaw * (3.14159265f / 180.0f);
				const float PitchRad = OrbitPitch * (3.14159265f / 180.0f);
				return FVector(std::cos(PitchRad) * std::cos(YawRad), std::cos(PitchRad) * std::sin(YawRad), std::sin(PitchRad));
			};

			// 제자리 회전: 카메라 위치는 고정하고 방향만 돌린 뒤, 그 앞쪽으로 Target을 다시 잡는다
			FVector Location = OrbitTarget - CalcForward() * OrbitDistance;
			// 오빗으로 뒤집힌 상태였다면, 같은 방향을 보는 바로 선 값으로 바꾼다 (Pitch' = 180 - Pitch, Yaw' = Yaw + 180)
			// 언리얼 Fly 카메라처럼 우클릭 회전은 뒤집히지 않게 ±89로 막는다
			if (std::cos(OrbitPitch * (3.14159265f / 180.0f)) < 0.0f)
			{
				OrbitPitch = std::remainder(180.0f - OrbitPitch, 360.0f);
				OrbitYaw += 180.0f;
			}
			OrbitYaw += IO.MouseDelta.x * 0.3f;
			OrbitPitch -= IO.MouseDelta.y * 0.3f;
			OrbitPitch = OrbitPitch > 89.0f ? 89.0f : (OrbitPitch < -89.0f ? -89.0f : OrbitPitch);
			const FVector Forward = CalcForward();

			// WASD: 바라보는 방향 기준 앞뒤 / 좌우, QE: 월드 위아래 (언리얼과 동일)
			const float YawRad = OrbitYaw * (3.14159265f / 180.0f);
			const FVector Right(-std::sin(YawRad), std::cos(YawRad), 0.0f);
			const float Axis[3] = {
				(ImGui::IsKeyDown(ImGuiKey_W) ? 1.0f : 0.0f) - (ImGui::IsKeyDown(ImGuiKey_S) ? 1.0f : 0.0f),
				(ImGui::IsKeyDown(ImGuiKey_D) ? 1.0f : 0.0f) - (ImGui::IsKeyDown(ImGuiKey_A) ? 1.0f : 0.0f),
				(ImGui::IsKeyDown(ImGuiKey_E) ? 1.0f : 0.0f) - (ImGui::IsKeyDown(ImGuiKey_Q) ? 1.0f : 0.0f)
			};
			// 메시 크기에 맞춰 1초에 오빗 거리만큼 이동
			const float MoveSpeed = OrbitDistance * IO.DeltaTime;
			Location = Location + (Forward * Axis[0] + Right * Axis[1] + FVector(0.0f, 0.0f, 1.0f) * Axis[2]) * MoveSpeed;

			OrbitTarget = Location + Forward * OrbitDistance;
		}
	}

	if (ImGui::IsItemHovered())
	{
		if (IO.MouseWheel != 0.0f)
		{
			// 한 칸마다 10%씩. 대상을 뚫고 지나가지 않게 최소 거리 유지
			OrbitDistance *= std::pow(0.9f, IO.MouseWheel);
			OrbitDistance = OrbitDistance < 10.0f ? 10.0f : OrbitDistance;
		}
		if (ImGui::IsKeyPressed(ImGuiKey_F))
		{
			FocusOnMesh();
		}
	}
}

void FSkeletalMeshEditor::CreatePreviewScene()
{
	// 게임 Tick이 돌지 않는 Editor 타입
	PreviewWorld = UWorld::CreateWorld(EWorldType::Editor, false);

	// -X 방향으로 40도 내려 비춘다.
	const FTransform LightTransform(FRotator(40.0f, 180.0f, 0.0f), FVector(0.0f, 0.0f, 300.0f));
	PreviewWorld->SpawnActor<ADirectionalLightActor>(NAME_None, &LightTransform);

	// 10m x 10m x 1cm 판. Plane은 뒷면이 없어 아래에서 안 보이므로 언리얼처럼 두께 있는 Cube를 쓴다
	// 윗면이 바닥 높이에 오도록 두께 절반만큼 내린다
	const FTransform FloorTransform(FRotator(0.0f, 0.0f, 0.0f), FVector(0.0f, 0.0f, ComputeFloorHeight() - 0.5f), FVector(1000.0f, 1000.0f, 1.0f));
	FloorActor = PreviewWorld->SpawnActor<AStaticMeshActor>(NAME_None, &FloorTransform);
	// AStaticMeshActor::SetPrimitiveType은 비어 있어서 메시를 직접 지정한다
	FloorActor->GetStaticMeshComponent()->SetStaticMesh(UAssetManager::GetAssetByPath<UStaticMesh>("Cube"));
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
		const ImVec2 ImageSize(static_cast<float>(TargetWidth), static_cast<float>(TargetHeight));
		const ImVec2 ImagePos = ImGui::GetCursorScreenPos();
		ImGui::Image((ImTextureID)ColorTarget->GetSRV(), ImageSize);

		// Image는 입력을 받지 않으므로 같은 자리에 같은 크기의 투명 버튼을 올려 마우스 입력을 받는다
		ImGui::SetCursorScreenPos(ImagePos);
		ImGui::InvisibleButton("##PreviewViewportInput", ImageSize,
			ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
		HandleViewportInput();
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