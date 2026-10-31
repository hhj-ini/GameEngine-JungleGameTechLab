#pragma once
#include "Editor/SkeletalMeshEditor/Mock/MockSkeleton.h"

class UWorld;
class AStaticMeshActor;

// Asset 하나에 대응하는 편집창 하나
// Todo : FBX Importer가 생기면 FMockSkinnedMesh ->s USkeletalMesh* 로 수정
class FSkeletalMeshEditor
{
public:
    // 에셋 이름, Mesh, 고유 ID로 창 제목(이름###ID) 생성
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

    FString AssetName;
    FMockSkinnedMesh Mesh;
    FString WindowTitle;    // 이름###고유ID

    UWorld* PreviewWorld = nullptr;         // 이 에디터 전용 월드. 엔진 WorldList에 넣지 않는다
    AStaticMeshActor* FloorActor = nullptr; // 소유는 PreviewWorld
    bool bShowFloor = true;

    int32 SelectedBoneIndex = -1;
    bool bIsOpen = true;
    bool bIsVisible = false;    // 지난 프레임 Begin 결과. 접힘 / 다른 도킹 탭 뒤면 false
    bool bFocusRequested = true;
};
