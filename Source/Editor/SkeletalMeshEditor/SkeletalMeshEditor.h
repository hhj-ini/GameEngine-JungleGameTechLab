#pragma once
#include "Editor/SkeletalMeshEditor/Mock/MockSkeleton.h"
#include "Editor/Viewports/EditorViewportClient.h"
#include "Render/RenderingInfo.h"
#include "Render/Texture2D.h"

class UWorld;
class AStaticMeshActor;

// Asset 하나에 대응하는 편집창 하나
// Todo : FBX Importer가 생기면 FMockSkinnedMesh ->s USkeletalMesh* 로 수정
class FSkeletalMeshEditor
{
public:
    // 에셋 이름으로 창 제목(이름###에셋 이름) 생성. 고유 ID는 프리뷰 ViewId에 쓴다
    FSkeletalMeshEditor(const FString& InAssetName, FMockSkinnedMesh InMesh, int32 InEditorId);
    // PreviewWorld 정리
    ~FSkeletalMeshEditor();

    // PreviewWorld를 raw pointer로 소유하므로 복사 금지
    FSkeletalMeshEditor(const FSkeletalMeshEditor&) = delete;
    FSkeletalMeshEditor& operator=(const FSkeletalMeshEditor&) = delete;

    // 안 보이면 skip. 월드, 카메라, 스키닝 갱신이 들어올 곳
    void Tick(float DeltaTime);
    // 창을 열고(X 버튼, 가시성 기록) 3칸 레이아웃으로 나눔
    void OnRender();

    // X로 닫혔는지 확인. Manager가 삭제할 때 씀
    bool IsOpen() const { return bIsOpen; }
    // 다음 프레임에 이 창을 앞으로 가져오도록 예약
    void Focus() { bFocusRequested = true; }
    // 같은 에셋이 이미 열려 있는지 비교할 때 씀
    const FString& GetAssetName() const { return AssetName; }

    // 이번 프레임에 프리뷰를 그려야 하는지. 창이 보이고 렌더 타깃이 있을 때만
    bool ShouldRenderPreview() const { return bIsVisible && ColorTarget != nullptr; }
    // UEditorEngine이 프리뷰 View를 그릴 때 쓰는 값들
    UWorld* GetPreviewWorld() const { return PreviewWorld; }
    const FEditorViewportClient& GetViewportClient() const { return ViewportClient; }
    const FRenderingInfo& GetRenderingInfo() const { return RenderingInfo; }
    FTexture2D* GetHDRTarget() const { return HDRTarget.get(); }
    // 레벨 View(1~5)와 겹치지 않는 그림자 / 라이트 캐시 키
    uint32 GetViewId() const { return 100u + static_cast<uint32>(EditorId); }

private:
    // 본 목록을 그리고, 클릭하면 SelectedBoneIndex 갱신
    void DrawSkeletonTree();
    // 지금은 본/정점/삼각형 개수만 표시. 렌더 이미지로 교체 예정
    void DrawViewport();
    // 선택한 본의 이름, 부모, Local 위치 표시
    void DrawDetails();

    // 프리뷰 월드 생성 + 라이트, 바닥 배치
    void CreatePreviewScene();
    // 메시에서 가장 낮은 정점의 Z. 바닥 높이
    float ComputeFloorHeight() const;
    // 뷰포트 칸 크기가 바뀌었으면 렌더 타깃을 다시 만든다
    void UpdateRenderTargets();
    // 오빗 값(Target, Yaw, Pitch, Distance)으로 카메라 위치와 방향 설정
    void UpdatePreviewCamera();
    // 메시 높이 가운데를 대상으로, 키의 2배 거리에서 보도록 초기화 (생성 시, F키)
    void FocusOnMesh();
    // 프리뷰 이미지 위의 마우스 입력으로 오빗 값 갱신
    void HandleViewportInput();

    FString AssetName;
    int32 EditorId = 0;
    FMockSkinnedMesh Mesh;
    FString WindowTitle;    // 이름###에셋 이름. 에셋별로 창 위치가 저장된다

    UWorld* PreviewWorld = nullptr;         // 이 에디터 전용 월드. 엔진 WorldList에 넣지 않는다
    AStaticMeshActor* FloorActor = nullptr; // 소유는 PreviewWorld
    bool bShowFloor = true;

    // 레벨 뷰포트 슬롯 / PIE 창과 같은 구성 (EditorEngine::UpdatePIEWindowTargets)
    FEditorViewportClient ViewportClient;
    TUniquePtr<FTexture2D> ColorTarget;     // 톤 매핑 결과. ImGui::Image로 표시
    TUniquePtr<FTexture2D> DepthTarget;
    TUniquePtr<FTexture2D> HDRTarget;       // 장면을 먼저 그리는 곳
    FRenderingInfo RenderingInfo{};
    uint32 TargetWidth = 0;
    uint32 TargetHeight = 0;
    uint32 DesiredWidth = 0;                // 지난 프레임 뷰포트 칸 크기
    uint32 DesiredHeight = 0;

    // 오빗 카메라. 각도는 도 단위, Yaw 180 = +X 쪽에서 -X를 바라봄
    FVector OrbitTarget{ 0.0f, 0.0f, 0.0f };
    float OrbitYaw = 180.0f;
    float OrbitPitch = -10.0f;
    float OrbitDistance = 300.0f;

    int32 SelectedBoneIndex = -1;
    bool bIsOpen = true;
    bool bIsVisible = false;    // 지난 프레임 Begin 결과. 접힘 / 다른 도킹 탭 뒤면 false
    bool bFocusRequested = true;
};
