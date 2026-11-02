#include "EnginePCH.h"

#include "Editor/SkeletalMeshEditor/SkeletalMeshEditor.h"

#include "Asset/AssetManager.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/Actor/DirectionalLightActor.h"
#include "GameFramework/Actor/StaticMeshActor.h"
#include "Render/LineBatcher.h"
#include "Render/Mesh.h"
#include "Render/RenderCommand.h"

#include <imgui.h>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <format>

namespace
{
	// 언리얼 SkeletalDebugRendering과 같은 값
	constexpr float BoneDrawSize = 1.0f;     // 관절 구 반지름 (cm). UPersonaOptions 기본값
	constexpr int32 NumSphereSides = 10;     // 구를 이루는 원 하나의 선분 수
	constexpr int32 NumConeSides = 4;        // 사각뿔
	constexpr float BonePickMargin = 5.0f;   // 그려진 구 / 뿔 둘레 클릭 여유 (픽셀). 언리얼 FViewport::HitProxySize

	// 언리얼 UPersonaOptions 기본 색은 Linear 값이다. 프리뷰 타깃은 톤 매핑 뒤 화면 값이라 감마를 씌워 같은 색으로 보이게 한다
	FVector4 LinearToDisplay(float R, float G, float B)
	{
		return FVector4(std::pow(R, 1.0f / 2.2f), std::pow(G, 1.0f / 2.2f), std::pow(B, 1.0f / 2.2f), 1.0f);
	}
	const FVector4 DefaultBoneColor = LinearToDisplay(0.0f, 0.0f, 0.025f);           // 남색 (기본)
	const FVector4 SelectedBoneColor = LinearToDisplay(0.2f, 1.0f, 0.2f);            // 초록 (선택)
	const FVector4 AffectedBoneColor = LinearToDisplay(1.0f, 1.0f, 1.0f);            // 흰색 (자손)
	const FVector4 ParentOfSelectedBoneColor = LinearToDisplay(0.85f, 0.45f, 0.12f); // 주황 (부모)
	const FVector4 RootConnectionColor = LinearToDisplay(1.0f, 0.0f, 0.0f);          // 빨강 (루트)

	// Center를 지나고 AxisA, AxisB가 만드는 평면 위의 원
	void AddWireCircle(FLineBatcher& LineBatcher, const FVector& Center, const FVector& AxisA, const FVector& AxisB, float Radius, const FVector4& Color)
	{
		const float Step = 2.0f * 3.14159265f / static_cast<float>(NumSphereSides);
		FVector Prev = Center + AxisA * Radius;
		for (int32 i = 1; i <= NumSphereSides; ++i)
		{
			const float Angle = Step * static_cast<float>(i);
			const FVector Next = Center + (AxisA * std::cos(Angle) + AxisB * std::sin(Angle)) * Radius;
			LineBatcher.AddLine(Prev, Next, Color);
			Prev = Next;
		}
	}

	// 본 축 기준 XY, XZ, YZ 원 3개
	void AddWireSphere(FLineBatcher& LineBatcher, const FVector& Center, const FVector& X, const FVector& Y, const FVector& Z, float Radius, const FVector4& Color)
	{
		AddWireCircle(LineBatcher, Center, X, Y, Radius, Color);
		AddWireCircle(LineBatcher, Center, X, Z, Radius, Color);
		AddWireCircle(LineBatcher, Center, Y, Z, Radius, Color);
	}

	//  Base 쪽 사각형에서 Apex로 모이는 사각뿔
	void AddWireCone(FLineBatcher& LineBatcher, const FVector& Base, const FVector& Apex, float Radius, const FVector4& Color)
	{
		const FVector ToApex = Apex - Base;
		if (ToApex.Size() < 1.0e-4f)
		{
			return;
		}
		const FVector Dir = ToApex.Normalized();
		const FVector Helper = std::abs(Dir.Z) < 0.99f ? FVector(0.0f, 0.0f, 1.0f) : FVector(1.0f, 0.0f, 0.0f);
		const FVector U = FVector::Cross(Dir, Helper).Normalized();
		const FVector V = FVector::Cross(Dir, U);

		FVector Corners[NumConeSides];
		for (int32 i = 0; i < NumConeSides; ++i)
		{
			const float Angle = 2.0f * 3.14159265f * static_cast<float>(i) / static_cast<float>(NumConeSides);
			Corners[i] = Base + (U * std::cos(Angle) + V * std::sin(Angle)) * Radius;
		}
		for (int32 i = 0; i < NumConeSides; ++i)
		{
			LineBatcher.AddLine(Corners[i], Apex, Color);
			LineBatcher.AddLine(Corners[i], Corners[(i + 1) % NumConeSides], Color);
		}
	}

	// Start를 구 반지름만큼 밀고, End(꼭짓점)까지 뿔
	void AddConeConnection(FLineBatcher& LineBatcher, const FVector& Start, const FVector& End, float Radius, const FVector4& Color)
	{
		const FVector Delta = End - Start;
		if (Delta.Size() <= Radius)
		{
			return;
		}
		AddWireCone(LineBatcher, Start + Delta.Normalized() * Radius, End, Radius, Color);
	}
}

FSkeletalMeshEditor::FSkeletalMeshEditor(const FString& InAssetName, FMockSkinnedMesh InMesh, int32 InEditorId)
	: AssetName(InAssetName)
	, EditorId(InEditorId)
	, Mesh(std::move(InMesh))
	// ### 뒤가 ImGui 창 ID. 에셋 이름으로 두어 imgui.ini에 에셋별 마지막 위치 / 도킹이 저장되게 한다
	// 같은 에셋은 Manager가 한 창만 열게 막으므로 ID가 겹치지 않는다
	, WindowTitle(std::format("{} - Skeletal Mesh Editor###SkeletalMeshEditor_{}", InAssetName, InAssetName))
{
	// 처음 포즈는 Bind Pose. 자식 목록은 ParentIndex로 한 번만 만든다
	const int32 NumBones = Mesh.Bones.Num();
	BoneSpaceTransforms.Reserve(NumBones);
	BoneChildren.SetNum(NumBones);
	for (int32 i = 0; i < NumBones; ++i)
	{
		BoneSpaceTransforms.Add(Mesh.Bones[i].LocalBind);
		const int32 Parent = Mesh.Bones[i].ParentIndex;
		if (Parent < 0)
		{
			RootBones.Add(i);
		}
		else
		{
			BoneChildren[Parent].Add(i);
		}
	}
	UpdateBonePose();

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

	// 기즈모가 Local을 바꾸면 여기서 반영
	UpdateBonePose();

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

void FSkeletalMeshEditor::UpdateBonePose()
{
	// 부모가 항상 앞 인덱스라 한 번 훑으면 끝난다
	ComponentSpaceTransforms = MockSkeleton::ComputeComponentTransforms(Mesh.Bones, BoneSpaceTransforms);
}

bool FSkeletalMeshEditor::IsAncestorOf(int32 Ancestor, int32 Bone) const
{
	for (int32 Parent = Mesh.Bones[Bone].ParentIndex; Parent >= 0; Parent = Mesh.Bones[Parent].ParentIndex)
	{
		if (Parent == Ancestor)
		{
			return true;
		}
	}
	return false;
}

bool FSkeletalMeshEditor::ShouldDrawBone(int32 BoneIndex) const
{
	switch (BoneDrawMode)
	{
	case EBoneDrawMode::All:
		return true;
	case EBoneDrawMode::Selected:
		return BoneIndex == SelectedBoneIndex;
	default:
		return false;
	}
}

FVector FSkeletalMeshEditor::GetBoneLocation(int32 BoneIndex) const
{
	// Row-vector 행렬이라 이동은 4번째 행
	const FMatrix& M = ComponentSpaceTransforms[BoneIndex];
	return FVector(M.M[3][0], M.M[3][1], M.M[3][2]);
}

FRotator FSkeletalMeshEditor::GetBoneRotation(int32 BoneIndex) const
{
	// USceneComponent::SetWorldTransform과 같은 방법. 축 길이(스케일)를 빼고 회전만 남긴다
	const FMatrix& M = ComponentSpaceTransforms[BoneIndex];
	FMatrix Rotation = FMatrix::Identity;
	Rotation.SetAxis(0, FVector(M.M[0][0], M.M[0][1], M.M[0][2]).Normalized());
	Rotation.SetAxis(1, FVector(M.M[1][0], M.M[1][1], M.M[1][2]).Normalized());
	Rotation.SetAxis(2, FVector(M.M[2][0], M.M[2][1], M.M[2][2]).Normalized());
	return MatrixToRotator(Rotation);
}

void FSkeletalMeshEditor::SyncBoneGizmoPivot()
{
	if (SelectedBoneIndex < 0)
	{
		BoneGizmo.ClearPivot();
		return;
	}

	// 축은 본의 Component 회전, 스케일은 Local 값 (언리얼처럼 스케일은 부모 기준으로 조작)
	BoneGizmo.SetPivot(GetBoneLocation(SelectedBoneIndex), GetBoneRotation(SelectedBoneIndex), BoneSpaceTransforms[SelectedBoneIndex].Scale);
}

void FSkeletalMeshEditor::ApplyBoneGizmoDragResult()
{
	if (SelectedBoneIndex < 0 || !BoneGizmo.HasDragResult())
	{
		return;
	}

	const FGizmoDragResult& Result = BoneGizmo.GetDragResult();
	FTransform& Local = BoneSpaceTransforms[SelectedBoneIndex];
	const int32 Parent = Mesh.Bones[SelectedBoneIndex].ParentIndex;

	// Component = Local * Parent 이므로 Local = Component * Parent^-1. 루트는 Component가 곧 Local
	switch (BoneGizmo.GetMode())
	{
	case EGizmoMode::Location:
		Local.Location = Parent < 0 ? Result.Location : ComponentSpaceTransforms[Parent].Inverse().TransformPosition(Result.Location);
		break;
	case EGizmoMode::Rotation:
		if (Parent < 0)
		{
			Local.Rotation = Result.Rotation;
		}
		else
		{
			// 회전 행렬은 직교라 역행렬 = 전치
			const FMatrix NewRotation = Result.Rotation.Quaternion().ToFMatrix();
			const FMatrix ParentRotation = GetBoneRotation(Parent).Quaternion().ToFMatrix();
			Local.Rotation = MatrixToRotator(NewRotation * ParentRotation.GetTransposed());
		}
		break;
	case EGizmoMode::Scale:
		Local.Scale = Result.Scale;
		break;
	}

	// 같은 프레임에 그리는 본과 기즈모가 새 포즈를 쓰도록 바로 다시 누적
	UpdateBonePose();
}

void FSkeletalMeshEditor::DrawBones(FLineBatcher& LineBatcher) const
{
	if (BoneDrawMode == EBoneDrawMode::None)
	{
		return;
	}

	// 프리뷰 메시는 월드 원점에 있으므로 Component 공간 = 월드 공간
	const FVector ComponentOrigin(0.0f, 0.0f, 0.0f);

	for (int32 BoneIndex = 0; BoneIndex < Mesh.Bones.Num(); ++BoneIndex)
	{
		if (!ShouldDrawBone(BoneIndex))
		{
			continue;
		}

		const bool bIsSelected = BoneIndex == SelectedBoneIndex;
		const bool bIsAffected = SelectedBoneIndex >= 0 && IsAncestorOf(SelectedBoneIndex, BoneIndex);
		const FVector4& BoneColor = bIsSelected ? SelectedBoneColor : (bIsAffected ? AffectedBoneColor : DefaultBoneColor);

		// 구는 본 축 방향으로 (스케일은 뺀다)
		const FMatrix& M = ComponentSpaceTransforms[BoneIndex];
		const FVector AxisX = FVector(M.M[0][0], M.M[0][1], M.M[0][2]).Normalized();
		const FVector AxisY = FVector(M.M[1][0], M.M[1][1], M.M[1][2]).Normalized();
		const FVector AxisZ = FVector(M.M[2][0], M.M[2][1], M.M[2][2]).Normalized();
		const FVector BoneLocation = GetBoneLocation(BoneIndex);
		AddWireSphere(LineBatcher, BoneLocation, AxisX, AxisY, AxisZ, BoneDrawSize, BoneColor);

		// 자식으로 가는 뿔. 양 끝을 구 반지름만큼 줄여 구와 겹치지 않게 한다
		for (const int32 ChildIndex : BoneChildren[BoneIndex])
		{
			const FVector ChildLocation = GetBoneLocation(ChildIndex);
			const FVector Delta = ChildLocation - BoneLocation;
			if (Delta.Size() <= BoneDrawSize * 2.0f)
			{
				continue;
			}
			const FVector Offset = Delta.Normalized() * BoneDrawSize;
			const FVector4& ChildColor = (!bIsSelected && ChildIndex == SelectedBoneIndex) ? ParentOfSelectedBoneColor : BoneColor;
			AddWireCone(LineBatcher, BoneLocation + Offset, ChildLocation - Offset, BoneDrawSize, ChildColor);
		}

		if (Mesh.Bones[BoneIndex].ParentIndex < 0)
		{
			AddConeConnection(LineBatcher, BoneLocation, ComponentOrigin, BoneDrawSize, RootConnectionColor);
		}
	}

	// Selected 모드에서는 부모 본을 그리지 않으므로, 부모 → 선택 본 뿔을 따로 그린다
	if (BoneDrawMode == EBoneDrawMode::Selected && SelectedBoneIndex >= 0)
	{
		const int32 ParentIndex = Mesh.Bones[SelectedBoneIndex].ParentIndex;
		if (ParentIndex >= 0)
		{
			AddConeConnection(LineBatcher, GetBoneLocation(ParentIndex), GetBoneLocation(SelectedBoneIndex), BoneDrawSize, ParentOfSelectedBoneColor);
		}
	}
}

int32 FSkeletalMeshEditor::PickBone(float ScreenX, float ScreenY) const
{
	if (TargetWidth == 0 || TargetHeight == 0)
	{
		return -1;
	}

	// 언리얼 HitProxy 흉내: DrawBones가 그린 구와 뿔을 화면에 투영해, 그 모양 + 5px 안을 누르면 그 본이다
	//  - 구: 관절 중심에서 (투영된 구 반지름 + 5px) 안
	//  - 뿔: 뼈 선분에서 (투영된 뿔 두께 + 5px) 안. 뿔은 그 뿔을 그린 본(부모 쪽) 소속 (DrawWireBoneAdvanced와 같음)
	//  - 겹치면: 모양 안을 직접 누른 것 중 카메라에 가까운 것 (HitProxy 버퍼의 깊이 테스트)
	//            직접 누른 게 없으면 여유 범위 안에서 화면상 가장 가까운 것
	FMatrix View;
	FMatrix Projection;
	ViewportClient.CalcViewMatrices(View, Projection);
	const FMatrix ViewProjection = View * Projection;
	const float Width = static_cast<float>(TargetWidth);
	const float Height = static_cast<float>(TargetHeight);
	// 깊이 W에서 월드 1cm가 화면 몇 px인지 = ScaleY / W * (높이 / 2)
	const float PixelsPerUnitAtW1 = Projection.M[2][1] * 0.5f * Height;

	struct FScreenPoint
	{
		float X = 0.0f;
		float Y = 0.0f;
		float W = 0.0f;  // 카메라와의 거리. 0 이하면 카메라 뒤
	};
	const auto ProjectToScreen = [&](const FVector& Location)
	{
		const FVector4 Clip = ViewProjection.TransformFVector4(FVector4(Location, 1.0f));
		FScreenPoint Result;
		Result.W = Clip.W;
		if (Clip.W > 0.0f)
		{
			// NDC(-1~1, Y 위) → 이미지 픽셀(0~크기, Y 아래)
			Result.X = (Clip.X / Clip.W * 0.5f + 0.5f) * Width;
			Result.Y = (0.5f - Clip.Y / Clip.W * 0.5f) * Height;
		}
		return Result;
	};

	int32 BestDirectBone = -1;           // 모양 안을 직접 누른 후보 중 카메라에 가장 가까운 것
	float BestDirectDepth = FLT_MAX;
	int32 BestMarginBone = -1;           // 여유 범위에만 걸친 후보 중 화면상 가장 가까운 것
	float BestMarginGap = FLT_MAX;

	// Distance: 마우스 ~ 모양 중심선 거리, ShapeRadius: 그 지점에서 모양의 화면 반지름
	const auto Consider = [&](int32 BoneIndex, float Distance, float ShapeRadius, float Depth)
	{
		if (Distance <= ShapeRadius)
		{
			if (Depth < BestDirectDepth)
			{
				BestDirectDepth = Depth;
				BestDirectBone = BoneIndex;
			}
		}
		else if (Distance <= ShapeRadius + BonePickMargin)
		{
			const float Gap = Distance - ShapeRadius;
			if (Gap < BestMarginGap)
			{
				BestMarginGap = Gap;
				BestMarginBone = BoneIndex;
			}
		}
	};

	// 뿔: Base(반지름 BoneDrawSize)에서 Apex(0)로 가늘어지는 선분
	const auto ConsiderCone = [&](int32 OwnerBone, const FVector& Base, const FVector& Apex)
	{
		const FScreenPoint A = ProjectToScreen(Base);
		const FScreenPoint B = ProjectToScreen(Apex);
		if (A.W <= 0.0f || B.W <= 0.0f)
		{
			return;
		}
		// 마우스에서 선분 AB로 내린 수선의 위치 T(0~1)
		const float ABX = B.X - A.X;
		const float ABY = B.Y - A.Y;
		const float LengthSq = ABX * ABX + ABY * ABY;
		float T = 0.0f;
		if (LengthSq > 1.0e-6f)
		{
			T = ((ScreenX - A.X) * ABX + (ScreenY - A.Y) * ABY) / LengthSq;
			T = T < 0.0f ? 0.0f : (T > 1.0f ? 1.0f : T);
		}
		const float DX = ScreenX - (A.X + ABX * T);
		const float DY = ScreenY - (A.Y + ABY * T);
		const float Depth = A.W + (B.W - A.W) * T;
		const float ConeRadius = BoneDrawSize * (1.0f - T) * PixelsPerUnitAtW1 / Depth;
		Consider(OwnerBone, std::sqrt(DX * DX + DY * DY), ConeRadius, Depth);
	};

	const FVector ComponentOrigin(0.0f, 0.0f, 0.0f);
	for (int32 BoneIndex = 0; BoneIndex < Mesh.Bones.Num(); ++BoneIndex)
	{
		if (!ShouldDrawBone(BoneIndex))
		{
			continue;
		}

		// 구
		const FVector BoneLocation = GetBoneLocation(BoneIndex);
		const FScreenPoint Joint = ProjectToScreen(BoneLocation);
		if (Joint.W > 0.0f)
		{
			const float DX = ScreenX - Joint.X;
			const float DY = ScreenY - Joint.Y;
			Consider(BoneIndex, std::sqrt(DX * DX + DY * DY), BoneDrawSize * PixelsPerUnitAtW1 / Joint.W, Joint.W);
		}

		// 자식으로 가는 뿔 (DrawBones와 같은 위치: 양 끝을 구 반지름만큼 줄임)
		for (const int32 ChildIndex : BoneChildren[BoneIndex])
		{
			const FVector ChildLocation = GetBoneLocation(ChildIndex);
			const FVector Delta = ChildLocation - BoneLocation;
			if (Delta.Size() <= BoneDrawSize * 2.0f)
			{
				continue;
			}
			const FVector Offset = Delta.Normalized() * BoneDrawSize;
			ConsiderCone(BoneIndex, BoneLocation + Offset, ChildLocation - Offset);
		}

		// 루트 → 컴포넌트 원점 뿔
		if (Mesh.Bones[BoneIndex].ParentIndex < 0)
		{
			const FVector Delta = ComponentOrigin - BoneLocation;
			if (Delta.Size() > BoneDrawSize)
			{
				ConsiderCone(BoneIndex, BoneLocation + Delta.Normalized() * BoneDrawSize, ComponentOrigin);
			}
		}
	}

	// Selected 모드에서 따로 그린 부모 → 선택 본 뿔. 선택 본을 위해 그린 것이라 선택 본 소속
	if (BoneDrawMode == EBoneDrawMode::Selected && SelectedBoneIndex >= 0)
	{
		const int32 ParentIndex = Mesh.Bones[SelectedBoneIndex].ParentIndex;
		if (ParentIndex >= 0)
		{
			const FVector ParentLocation = GetBoneLocation(ParentIndex);
			const FVector Delta = GetBoneLocation(SelectedBoneIndex) - ParentLocation;
			if (Delta.Size() > BoneDrawSize)
			{
				ConsiderCone(SelectedBoneIndex, ParentLocation + Delta.Normalized() * BoneDrawSize, GetBoneLocation(SelectedBoneIndex));
			}
		}
	}

	return BestDirectBone >= 0 ? BestDirectBone : BestMarginBone;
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
	const ImVec2 ImageMin = ImGui::GetItemRectMin();
	const FVector2 MousePos(IO.MousePos.x - ImageMin.x, IO.MousePos.y - ImageMin.y);

	// 기즈모. 위치를 넣어 주고 결과를 본에 적용한다 (레벨 에디터의 UpdateGizmoAndPicking과 같은 흐름)
	SyncBoneGizmoPivot();
	if (ImGui::IsItemHovered() || BoneGizmo.IsUsing())
	{
		// 누르는 순간에만 드래그를 시작한다. Alt + 좌클릭은 오빗
		const bool bGizmoMouseDown = BoneGizmo.IsUsing()
			? ImGui::IsMouseDown(ImGuiMouseButton_Left)
			: ImGui::IsItemClicked(ImGuiMouseButton_Left) && !IO.KeyAlt;
		BoneGizmo.Update(
			ViewportClient.DeprojectScreen(MousePos),
			MousePos,
			ViewportClient.CalcViewProjection(),
			static_cast<int>(TargetWidth),
			static_cast<int>(TargetHeight),
			bGizmoMouseDown,
			ViewportClient.GetViewLocation(),
			ViewportClient.IsOrthographic());
		ApplyBoneGizmoDragResult();
		SyncBoneGizmoPivot();
		bGizmoUsedThisClick = bGizmoUsedThisClick || BoneGizmo.IsUsing();
	}

	// 이미지 위에서 누른 채 드래그 중일 때만
	if (ImGui::IsItemActive())
	{
		// 언리얼처럼 Alt + 좌클릭만 오빗. 그냥 좌클릭은 본 선택 / 기즈모용으로 남겨 둔다
		if (IO.KeyAlt && ImGui::IsMouseDown(ImGuiMouseButton_Left) && !BoneGizmo.IsUsing())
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

	// 선택. 빈 곳이면 선택 해제. 기즈모를 누른 클릭은 제외
	const float DragThresholdSq = IO.MouseDragThreshold * IO.MouseDragThreshold;
	if (ImGui::IsItemDeactivated() && ImGui::IsMouseReleased(ImGuiMouseButton_Left) && !IO.KeyAlt
		&& !bGizmoUsedThisClick && IO.MouseDragMaxDistanceSqr[ImGuiMouseButton_Left] < DragThresholdSq)
	{
		SelectedBoneIndex = PickBone(MousePos.X, MousePos.Y);
		bRevealSelectedInTree = SelectedBoneIndex >= 0;
		SyncBoneGizmoPivot();
	}
	if (ImGui::IsItemDeactivated())
	{
		bGizmoUsedThisClick = false;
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

	// 레벨 에디터(FEditorControlsPanel)와 같이 Space로 이동 → 회전 → 크기 순환
	// 트리에서 본을 고른 직후에도 되도록 뷰포트 hover가 아니라 이 창(자식 포함)이 포커스일 때 받는다
	if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::GetIO().WantTextInput
		&& ImGui::IsKeyPressed(ImGuiKey_Space, false) && !BoneGizmo.IsUsing())
	{
		const int NextMode = (static_cast<int>(BoneGizmo.GetMode()) + 1) % 3;
		BoneGizmo.SetMode(static_cast<EGizmoMode>(NextMode));
	}

	// 왼쪽 트리 | 가운데 뷰포트 | 오른쪽 디테일. 열 경계선을 드래그해 폭을 바꾼다
	// 폭은 imgui.ini에 창 ID(에셋)별로 저장된다. 창 크기가 바뀌면 뷰포트(Stretch)만 늘고 준다
	constexpr ImGuiTableFlags LayoutFlags = ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV;
	if (ImGui::BeginTable("##SkeletalMeshEditorLayout", 3, LayoutFlags))
	{
		ImGui::TableSetupColumn("SkeletonTree", ImGuiTableColumnFlags_WidthFixed, 250.0f);
		ImGui::TableSetupColumn("Viewport", ImGuiTableColumnFlags_WidthStretch);
		ImGui::TableSetupColumn("Details", ImGuiTableColumnFlags_WidthFixed, 300.0f);
		ImGui::TableNextRow();

		// 칸마다 Child로 감싸 따로 스크롤되게 한다. 높이 0 = 창 아래 끝까지
		ImGui::TableSetColumnIndex(0);
		ImGui::BeginChild("SkeletonTree");
		DrawSkeletonTree();
		ImGui::EndChild();

		ImGui::TableSetColumnIndex(1);
		// 휠은 줌에 쓰므로 스크롤을 끈다
		ImGui::BeginChild("Viewport", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
		DrawViewport();
		ImGui::EndChild();

		ImGui::TableSetColumnIndex(2);
		ImGui::BeginChild("Details");
		DrawDetails();
		ImGui::EndChild();

		ImGui::EndTable();
	}

	ImGui::End();
}

void FSkeletalMeshEditor::DrawSkeletonTree()
{
	ImGui::TextUnformatted("Skeleton Tree");
	ImGui::Separator();

	// 키보드 내비게이션을 끈다. 켜 두면 클릭한 노드가 포커스를 받아 Space가 노드 접기 / 펼치기로 먹힌다
	ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true);
	for (const int32 RootIndex : RootBones)
	{
		DrawBoneTreeNode(RootIndex);
	}
	ImGui::PopItemFlag();

	// 펼치기 / 스크롤은 한 번만
	bRevealSelectedInTree = false;
}

void FSkeletalMeshEditor::DrawBoneTreeNode(int32 BoneIndex)
{
	const TArray<int32>& Children = BoneChildren[BoneIndex];
	const bool bIsLeaf = Children.Num() == 0;

	// 화살표로 펼치고 이름 클릭으로 선택. 처음엔 모두 펼친 상태
	ImGuiTreeNodeFlags Flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick
		| ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_DefaultOpen;
	if (bIsLeaf)
	{
		Flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
	}
	if (BoneIndex == SelectedBoneIndex)
	{
		Flags |= ImGuiTreeNodeFlags_Selected;
	}

	// 뷰포트에서 고른 본이 접힌 곳에 있으면 조상들을 펼친다
	if (bRevealSelectedInTree && !bIsLeaf && SelectedBoneIndex >= 0 && IsAncestorOf(BoneIndex, SelectedBoneIndex))
	{
		ImGui::SetNextItemOpen(true);
	}

	// ID는 본 인덱스. 이름이 같은 본이 있어도 겹치지 않는다
	const bool bIsOpen = ImGui::TreeNodeEx(reinterpret_cast<void*>(static_cast<intptr_t>(BoneIndex)), Flags, "%s", Mesh.Bones[BoneIndex].Name.c_str());
	if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
	{
		SelectedBoneIndex = BoneIndex;
	}
	if (bRevealSelectedInTree && BoneIndex == SelectedBoneIndex)
	{
		ImGui::SetScrollHereY(0.5f);
	}

	if (bIsOpen && !bIsLeaf)
	{
		for (const int32 ChildIndex : Children)
		{
			DrawBoneTreeNode(ChildIndex);
		}
		ImGui::TreePop();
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
	// 언리얼 캐릭터 메뉴 → 본 그리기 모드
	int32 DrawModeIndex = static_cast<int32>(BoneDrawMode);
	ImGui::SetNextItemWidth(100.0f);
	if (ImGui::Combo("Bones", &DrawModeIndex, "None\0Selected\0All\0"))
	{
		BoneDrawMode = static_cast<EBoneDrawMode>(DrawModeIndex);
	}
	ImGui::SameLine();
	// 기즈모 모드(Space로 순환)와 축 공간
	int32 GizmoModeIndex = static_cast<int32>(BoneGizmo.GetMode());
	ImGui::SetNextItemWidth(90.0f);
	if (ImGui::Combo("##BoneGizmoMode", &GizmoModeIndex, "Location\0Rotation\0Scale\0"))
	{
		BoneGizmo.SetMode(static_cast<EGizmoMode>(GizmoModeIndex));
	}
	ImGui::SameLine();
	int32 GizmoSpaceIndex = static_cast<int32>(BoneGizmo.GetSpace());
	ImGui::SetNextItemWidth(70.0f);
	if (ImGui::Combo("##BoneGizmoSpace", &GizmoSpaceIndex, "Local\0World\0"))
	{
		BoneGizmo.SetSpace(static_cast<EGizmoSpace>(GizmoSpaceIndex));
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
	// 지금 포즈 (기즈모로 바뀐 값)
	const FTransform& Local = BoneSpaceTransforms[SelectedBoneIndex];
	ImGui::Text("Location : (%.1f, %.1f, %.1f)", Local.Location.X, Local.Location.Y, Local.Location.Z);
	ImGui::Text("Rotation : (%.1f, %.1f, %.1f)", Local.Rotation.Pitch, Local.Rotation.Yaw, Local.Rotation.Roll);
	ImGui::Text("Scale    : (%.2f, %.2f, %.2f)", Local.Scale.X, Local.Scale.Y, Local.Scale.Z);

	// 언리얼 Persona의 "본 트랜스폼 리셋"처럼 Bind Pose로 되돌린다
	if (ImGui::Button("Reset Bone"))
	{
		BoneSpaceTransforms[SelectedBoneIndex] = Bone.LocalBind;
		UpdateBonePose();
	}
	ImGui::SameLine();
	if (ImGui::Button("Reset All"))
	{
		BoneSpaceTransforms = MockSkeleton::GetBindLocals(Mesh.Bones);
		UpdateBonePose();
	}
}