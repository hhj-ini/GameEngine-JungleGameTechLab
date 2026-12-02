#include "EnginePCH.h"
#include "Editor/Viewports/EditorViewportClient.h"
#include "Components/PrimitiveComponent.h"
#include "Editor/Gizmo/Gizmo.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Input/InputSystem.h"
#include "Camera/ViewportCameraMovement.h"
#include "Math/EngineMath.h"
#include "Render/RenderCommand.h"
#include "Editor/AssetEditor/FPreviewScene.h"
#include "Math/BoxSphereBounds.h"
#include "Render/Renderer.h"
#include "Render/SceneRenderer.h"
#include "Landscape/LandscapeActor.h"
#include <imgui.h>

FEditorViewportClient::FEditorViewportClient() {}

FEditorViewportClient::FEditorViewportClient(FPreviewScene& InPreviewScene)
    : PreviewScene(&InPreviewScene) {}

UWorld* FEditorViewportClient::GetWorld() const {
  return PreviewScene ? PreviewScene->GetWorld() : World;
}

void FEditorViewportClient::SetWorld(UWorld* InWorld) {
  // AssetEditor Viewport인 경우, SetWorld를 무시
  // PreviewScene이 World를 직접 관리해야함
  if (PreviewScene) {
    return;
  }

  if (World != InWorld) {
    bFocusTransition = false;
    RenderData.ResetScene();
    World = InWorld;
  }
}

void FEditorViewportClient::FocusOnBounds(const FBoxSphereBounds& Bounds, bool bSmooth) {
  const float Radius = FMath::Max(FMath::Max(Bounds.SphereRadius, Bounds.BoxExtent.Size()), 0.1f);
  const float Aspect = FMath::Max(AspectRatio, 0.01f);
  const float HalfFOV = FMath::DegreesToRadians(FMath::Clamp(ViewFOV, 1.0f, 179.0f)) * 0.5f;
  const float LimitingHalfFOV = atanf(tanf(HalfFOV) * FMath::Min(Aspect, 1.0f));
  const float Distance = FMath::Max(Radius * 1.1f / sinf(LimitingHalfFOV), Radius + NearClip);

  FocusStartLocation = ViewLocation;
  FocusStartWidth = OrthoWidth;
  FocusTargetWidth = Radius * 2.2f * FMath::Max(Aspect, 1.0f);
  FocusTargetLocation = Bounds.Origin - GetViewForward() * Distance;
  FocusElapsed = 0.0f;
  bFocusTransition = bSmooth;
  if (!bSmooth) { OrthoWidth = FocusTargetWidth; ViewLocation = FocusTargetLocation; }
  FarClip = FMath::Max(FarClip, Distance + Radius * 2.0f);
}

void FEditorViewportClient::FocusOnTerrainPoint(const FTerrainHit& Hit)
{
    // 지형 칸 몇 개 정도가 화면에 들어오는 거리로 다가간다.
    constexpr float FocusCells = 5.0f;
    const float CellSize = Hit.Landscape ? Hit.Landscape->CellSize : 1.0f;
    const float Radius = FMath::Max(CellSize * FocusCells, 0.1f);

    // 점을 중심으로 한 가상의 구. FocusOnBounds가 이 구가 화면에 들어오는 거리를 계산한다
    const FBoxSphereBounds Bounds{ Hit.Location, FVector(Radius, Radius, Radius), Radius };
    FocusOnBounds(Bounds, /*bSmooth=*/true);
}

void FEditorViewportClient::TickInput(float DeltaTime, bool bCaptured,
                                      bool bHovered, int32 WheelDelta,
                                      float MoveSpeed, float MouseSensitivity,
                                      float MouseX, float MouseY, bool bLeftDrag) {

  FViewportCameraInput Input;
  Input.bCaptured = bCaptured;
  Input.bLeftDrag = bLeftDrag;
  Input.bAllowWheel = bCaptured || bHovered;
  // 캡처 중에는 엔진이 기준점에서 잰 이동량을 넘긴다 (커서를 숨기고 매 프레임 되돌리므로 WM_MOUSEMOVE 델타는 쓸 수 없다).
  Input.MouseX = MouseX;
  Input.MouseY = MouseY;
  Input.Wheel = static_cast<float>(WheelDelta);
  Input.bForward = FInputSystem::IsKeyDown(EKeyCode::W);
  Input.bBackward = FInputSystem::IsKeyDown(EKeyCode::S);
  Input.bRight = FInputSystem::IsKeyDown(EKeyCode::D);
  Input.bLeft = FInputSystem::IsKeyDown(EKeyCode::A);
  Input.bUp = FInputSystem::IsKeyDown(EKeyCode::E);
  Input.bDown = FInputSystem::IsKeyDown(EKeyCode::Q);
  if (bCaptured || bLeftDrag || (bHovered && WheelDelta != 0)) bFocusTransition = false;
  if (bFocusTransition)
  {
    FocusElapsed += DeltaTime;
    const float T = FMath::Clamp(FocusElapsed / 0.25f, 0.0f, 1.0f);
    const float Alpha = T * T * (3.0f - 2.0f * T);
    ViewLocation = FocusStartLocation + (FocusTargetLocation - FocusStartLocation) * Alpha;
    OrthoWidth = FocusStartWidth + (FocusTargetWidth - FocusStartWidth) * Alpha;
    if (T >= 1.0f) bFocusTransition = false;
  }
  FViewportCameraState Camera{ViewLocation, ViewRotation, OrthoWidth,
      Width > 0 ? static_cast<float>(Width) : 800.0f, bIsPerspective};
  ApplyViewportCameraMovement(Camera, Input, DeltaTime, MoveSpeed, MouseSensitivity);
  ViewLocation = Camera.Location;
  ViewRotation = Camera.Rotation;
  OrthoWidth = Camera.OrthoWidth;
}

// 기즈모 조작 및 액터 피킹 갱신
void FEditorViewportClient::UpdateGizmoAndPicking(
    FGizmo *InGizmo, const FVector2 &LocalMousePosition,
    const std::function<void(AActor *, bool)> &OnSelectActor) {
    if (!bActive || !InGizmo) {
    return;
    }

    const FVector2 ViewLocalMouse(LocalMousePosition.X - Rect.X,
                                LocalMousePosition.Y - Rect.Y);
    FRay Ray = DeprojectScreenToWorld(ViewLocalMouse);
    const FMatrix ViewProjection = GetViewProjectionMatrix();
    // 플랫폼 창으로 분리해도 동일한 ImGui 입력 경로를 사용한다.
    const bool bMouseDown = ImGui::IsMouseDown(ImGuiMouseButton_Left);

    InGizmo->Update(Ray, ViewLocalMouse, ViewProjection,
                    static_cast<int>(Rect.Width), static_cast<int>(Rect.Height),
                    bMouseDown, GetViewLocation(), !IsPerspective(), ImGui::IsMouseClicked(ImGuiMouseButton_Left));

    // 지형 더블클릭: 그 지점으로 카메라 이동
    // 기즈모 축 위에서는 하지 않는다 (축 드래그와 헷갈리지 않게)
    if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) &&
        !InGizmo->IsUsing() && InGizmo->GetHoveredAxis() < 0)
    {
        FHitResult ActorHit;
        FTerrainHit TerrainHit;
        // 액터가 지형보다 앞에 있으면 이동하지 않는다
        if (PickActorOrTerrain(Ray, ActorHit, TerrainHit) == EViewportPickResult::Terrain)
        {
            FocusOnTerrainPoint(TerrainHit);
            KRS_LOG(Info, "[EditorPick] Fly to ({:.1f}, {:.1f}, {:.1f})",
                TerrainHit.Location.X, TerrainHit.Location.Y, TerrainHit.Location.Z);
        }
    }

    // UE처럼 뗄 때 선택한다. 끌었다면(좌클릭 드래그 카메라 조작) 선택하지 않는다.
    // 문턱은 UEditorEngine의 LeftDragNavThreshold(3px)와 같다.
    constexpr float ClickSelectThreshold = 3.0f;
    const bool bClickReleased = ImGui::IsMouseReleased(ImGuiMouseButton_Left) &&
        ImGui::GetIO().MouseDragMaxDistanceSqr[ImGuiMouseButton_Left] <= ClickSelectThreshold * ClickSelectThreshold;
    if (bClickReleased && !InGizmo->IsUsing() && InGizmo->GetHoveredAxis() < 0)
    {
        const bool bCtrlToggle = ImGui::GetIO().KeyCtrl;

        FHitResult ActorHit;
        FTerrainHit TerrainHit;
        switch (PickActorOrTerrain(Ray, ActorHit, TerrainHit))
        {
        case EViewportPickResult::Terrain:
            bHasTerrainPick = true;
            LastTerrainPick = TerrainHit;
            KRS_LOG(Info, "[EditorPick] Pos ({:.1f}, {:.1f}) Height {:.1f} Normal ({:.2f}, {:.2f}, {:.2f}) Slope {:.1f}deg",
                TerrainHit.Location.X, TerrainHit.Location.Y, TerrainHit.Location.Z,
                TerrainHit.Normal.X, TerrainHit.Normal.Y, TerrainHit.Normal.Z, TerrainHit.SlopeDegrees);
            if (OnSelectActor) OnSelectActor(TerrainHit.Landscape, bCtrlToggle);
            break;

        case EViewportPickResult::Actor:
            bHasTerrainPick = false;   // 다른 걸 찍었으면 지형 마커는 지운다
            if (OnSelectActor) OnSelectActor(ActorHit.HitComponent->GetOwner(), bCtrlToggle);
            break;

        case EViewportPickResult::None:
            if (!bCtrlToggle)
            {
                bHasTerrainPick = false;
                if (OnSelectActor) OnSelectActor(nullptr, false);
            }
            break;
        }
    }
}

void FEditorViewportClient::MouseMove(FViewport *Viewport, int32 X, int32 Y) {}

bool FEditorViewportClient::InputKey(FViewport *Viewport, int32 Key,
                                     bool bDown) {
  return false;
}

bool FEditorViewportClient::InputAxis(FViewport* Viewport, int32 ControllerId, EGameInputAxis AxisKey, float Delta, float DeltaTime) {
  return false;
}

// 뷰 행렬 계산
FMatrix FEditorViewportClient::GetViewMatrix() const {
  FQuat WorldQuat = ViewRotation.Quaternion();
  FMatrix RotationMatrix = WorldQuat.ToFMatrix();

  FMatrix InverseTranslation = FMatrix::MakeTranslation(ViewLocation * -1.0f);
  FMatrix InverseRotation = RotationMatrix.GetTransposed();

  return InverseTranslation * InverseRotation;
}

// 원근 투영 행렬
FMatrix FEditorViewportClient::GetPerspectiveMatrix() const {
  const float HalfFOV = FMath::DegreesToRadians(ViewFOV) * 0.5f;

  const float YScale = 1.0f / tan(HalfFOV);
  const float XScale = YScale / AspectRatio;

  const float ZScale = FarClip / (FarClip - NearClip);
  const float ZOffset = -NearClip * FarClip / (FarClip - NearClip);

  return FMatrix(0.0f, 0.0f, ZScale, 1.0f, XScale, 0.0f, 0.0f, 0.0f, 0.0f,
                 YScale, 0.0f, 0.0f, 0.0f, 0.0f, ZOffset, 0.0f);
}

// 직교 투영 행렬
FMatrix FEditorViewportClient::GetOrthogonalMatrix() const {
  const float Width = OrthoWidth;
  const float Height = Width / AspectRatio;

  const float XScale = 2.0f / Width;
  const float YScale = 2.0f / Height;

  const float ZScale = 1.0f / (FarClip - NearClip);
  const float ZOffset = -NearClip / (FarClip - NearClip);

  return FMatrix(0.0f, 0.0f, ZScale, 0.0f, XScale, 0.0f, 0.0f, 0.0f, 0.0f,
                 YScale, 0.0f, 0.0f, 0.0f, 0.0f, ZOffset, 1.0f);
}

// 투영 행렬
FMatrix FEditorViewportClient::GetProjectionMatrix() const {
  if (bIsPerspective) {
    return GetPerspectiveMatrix();
  }
  return GetOrthogonalMatrix();
}

// 뷰 프로젝션 행렬
FMatrix FEditorViewportClient::GetViewProjectionMatrix() const {
  return GetViewMatrix() * GetProjectionMatrix();
}

// 전방 벡터 계산
FVector FEditorViewportClient::GetViewForward() const {
  FQuat WorldQuat = ViewRotation.Quaternion();
  return WorldQuat.GetForwardVector();
}

// 씬 뷰 정보 구성
FSceneView FEditorViewportClient::CalcSceneView(const FRect &InViewRect) const {
    FSceneView OutView;
    OutView.ViewIndex = ViewIndex;
    OutView.ViewLocation = ViewLocation;
    OutView.ViewRotation = ViewRotation;
    OutView.ViewForward = GetViewForward();
    OutView.ViewMatrix = GetViewMatrix();
    OutView.ProjectionMatrix = GetProjectionMatrix();
    OutView.ViewProjectionMatrix = GetViewProjectionMatrix();
    OutView.Frustum = ExtractFrustumPlanes(OutView.ViewProjectionMatrix);
    OutView.FrustumCorners = GenerateFrustumCorners(OutView.ViewProjectionMatrix.Inverse());
    OutView.ViewRect = InViewRect;
    OutView.FieldOfView = ViewFOV;
    OutView.AspectRatio = AspectRatio;
    OutView.NearClip = NearClip;
    OutView.FarClip = FarClip;
    OutView.OrthoWidth = OrthoWidth;
    OutView.bIsPerspective = bIsPerspective;
    OutView.bIsWireframe = ViewportMode == EViewportMode::Wireframe;
    // 직교 뷰는 초점 거리 개념이 없어 DOF 값을 얹지 않는다
    if (bIsPerspective)
        OutView.FinalPostProcessSettings.OverrideBlend(ViewPostProcessSettings, 1.0f);

    return OutView;
}

// 씬 뷰 생성
FSceneView FEditorViewportClient::CalcSceneView() const {
  return CalcSceneView(
      FRect(0.0f, 0.0f, static_cast<float>(Width), static_cast<float>(Height)));
}

// 이 뷰포트의 월드를 자기 카메라로 자기 타깃에 그린다. 레벨 에디터와 에셋 에디터가 같이 쓰는 순서다.
void FEditorViewportClient::Draw(FRenderer* Renderer)
{
	UWorld* TargetWorld = GetWorld();
	if (!TargetWorld || !Renderer) return;

	// 카메라를 뷰·투영 행렬로 바꾼다.
	const FSceneView SceneView = CalcSceneView();

	// 보이는 물체와 라이트를 모은다.
	FSceneRenderer SceneRenderer(TargetWorld, SceneView, RenderData);
	const FSceneRenderOptions RenderOptions = GetRenderOptions();
	SceneRenderer.InitViews(Renderer, RenderOptions);

	// 패스를 순서대로 실행해 ViewTargets에 그린다. 씬 위에 올릴 에디터 요소는
	// 두 번째 Draw가 등록하고, 등록한 함수는 Render 안에서 불린다.
	SceneRenderer.Render(Renderer, ViewTargets, RenderOptions,
		[this, &SceneView](FScenePassCallbacks& Callbacks)
		{
			Draw(&SceneView, Callbacks);
		});
}

// 기본 뷰포트는 씬 위에 아무것도 올리지 않는다.
void FEditorViewportClient::Draw(const FSceneView* View, FScenePassCallbacks& Callbacks)
{
}

// 뷰포트 크기 변경 및 타깃 생성
void FEditorViewportClient::Resize(const uint32 InWidth,
                                   const uint32 InHeight) {
  if (InWidth == 0 || InHeight == 0) {
    return;
  }

  if (Width == InWidth && Height == InHeight &&
      ViewTargets.IsValidFor(InWidth, InHeight)) {
    return;
  }

  const uint32 OldWidth = Width;
  const uint32 OldHeight = Height;

  Width = InWidth;
  Height = InHeight;

  ViewTargets.Resize(Width, Height);

  if (Height > 0) {
    SetAspectRatio(static_cast<float>(Width) / static_cast<float>(Height));
  }

  if (!bIsPerspective && OldWidth > 1 && Width > 1) {
    // 화면 크기 변경 시 직교 배율 유지
    OrthoWidth *= static_cast<float>(Width) / static_cast<float>(OldWidth);
  }
}

FEditorViewportClient::EViewportPickResult FEditorViewportClient::PickActorOrTerrain(const FRay& Ray, FHitResult& OutActorHit, FTerrainHit& OutTerrainHit) const
{
    UWorld* PickingWorld = GetWorld();
    if (!PickingWorld) return EViewportPickResult::None;

    // 1. 액터
    const bool bActorHit = PickingWorld->LineTraceSingle(Ray, OutActorHit)
        && OutActorHit.HitComponent && OutActorHit.HitComponent->GetOwner();
    const float ActorDist = bActorHit ? (OutActorHit.ImpactPoint - Ray.Origin).Length() : FLT_MAX;

    // 2. 지형
    const bool bTerrainHit = PickTerrain(PickingWorld, Ray, OutTerrainHit);
    const float TerrainDist = bTerrainHit ? (OutTerrainHit.Location - Ray.Origin).Length() : FLT_MAX;

    // 3. 더 가까운 쪽 (같으면 지형)
    if (bTerrainHit && TerrainDist <= ActorDist) return EViewportPickResult::Terrain;
    if (bActorHit) return EViewportPickResult::Actor;
    return EViewportPickResult::None;
}

// 뷰포트 시점 설정
void FEditorViewportClient::SetViewportType(const ELevelViewportType InType) {
  ViewportType = InType;
  switch (InType) {
  case ELevelViewportType::Perspective:
    bIsPerspective = true;
    ViewLocation = FVector(-5.0f, -10.0f, 10.0f);
    ViewRotation = FRotator(30.0f, 45.0f, 0.0f);
    break;
  case ELevelViewportType::Top:
    bIsPerspective = false;
    ViewLocation = FVector(0.0f, 0.0f, 20.0f);
    ViewRotation = FRotator(90.0f, 0.0f, 0.0f);
    break;
  case ELevelViewportType::Front:
    bIsPerspective = false;
    ViewLocation = FVector(20.0f, 0.0f, 0.0f);
    ViewRotation = FRotator(0.0f, 180.0f, 0.0f);
    break;
  case ELevelViewportType::Right:
    bIsPerspective = false;
    ViewLocation = FVector(0.0f, 20.0f, 0.0f);
    ViewRotation = FRotator(0.0f, -90.0f, 0.0f);
    break;
  // 아래 세 방향은 각각 Top, Right, Front의 반대편에서 본다.
  case ELevelViewportType::Bottom:
    bIsPerspective = false;
    ViewLocation = FVector(0.0f, 0.0f, -20.0f);
    ViewRotation = FRotator(-90.0f, 0.0f, 0.0f);
    break;
  case ELevelViewportType::Left:
    bIsPerspective = false;
    ViewLocation = FVector(0.0f, -20.0f, 0.0f);
    ViewRotation = FRotator(0.0f, 90.0f, 0.0f);
    break;
  case ELevelViewportType::Back:
    bIsPerspective = false;
    ViewLocation = FVector(-20.0f, 0.0f, 0.0f);
    ViewRotation = FRotator(0.0f, 0.0f, 0.0f);
    break;
  default:
    break;
  }
}

// 화면 좌표 역투영
FRay FEditorViewportClient::DeprojectScreenToWorld(
    const FVector2 &ScreenPos) const {
  if (Width == 0 || Height == 0) {
    return FRay();
  }
  const float ScreenWidth = static_cast<float>(Width);
  const float ScreenHeight = static_cast<float>(Height);
  const float NdcX = (ScreenPos.X / ScreenWidth) * 2.0f - 1.0f;
  const float NdcY = 1.0f - (ScreenPos.Y / ScreenHeight) * 2.0f;
  const float Aspect =
      AspectRatio > 0.0f ? AspectRatio : (ScreenWidth / ScreenHeight);
  const FQuat Rotation = ViewRotation.Quaternion();
  const FVector Forward = Rotation.GetForwardVector();
  const FVector Right = Rotation.GetRightVector();
  const FVector Up = Rotation.GetUpVector();

  if (bIsPerspective) {
    const float Tangent = tanf(FMath::DegreesToRadians(ViewFOV) * 0.5f);
    const FVector Direction =
        (Forward + Right * (NdcX * Tangent * Aspect) + Up * (NdcY * Tangent))
            .Normalized();
    return FRay(ViewLocation, Direction);
  } else {
    const float OrthoHeight = OrthoWidth / Aspect;
    const FVector Origin = ViewLocation + Forward * NearClip +
                           Right * (NdcX * OrthoWidth * 0.5f) +
                           Up * (NdcY * OrthoHeight * 0.5f);
    return FRay(Origin, Forward.Normalized());
  }
}
