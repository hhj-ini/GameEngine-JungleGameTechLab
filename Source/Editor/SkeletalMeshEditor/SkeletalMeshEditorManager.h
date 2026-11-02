#pragma once

#include "Editor/EditorUI/EditorPanel.h"
#include "Editor/SkeletalMeshEditor/SkeletalMeshEditor.h"

// 열린 Skeletal Mesh Editor 창들을 관리
// FEditorUI에는 Manager만 등록
class FSkeletalMeshEditorManager : public IEditorPanel
{
public:
	// 등록할 때 1번 호출. 지금은 비어 있음
	bool Init() override;
	// 지난 프레임에 닫힌 Editor를 삭제한 뒤, 패널이 꺼져 있으면 skip, 켜져 있으면 모든 Editor의 Tick 호출
	void Tick(float DeltaTime) override;
	// 런처와 모든 Editor를 그린다. 닫힌 Editor는 ImGui가 SRV를 다 그린 다음 Tick에서 삭제
	void OnRender() override;
	// Window 메뉴와 런처 창에 쓰이는 이름
	const char* GetPanelName() const override { return "Skeletal Mesh Editors"; }

	// 같은 에셋이 열려 있으면 그 창에 Focus, 없으면 새로 생성
	void OpenEditor(const FString& AssetName, FMockSkinnedMesh Mesh);

	// 열린 에디터를 모두 닫는다. 엔진 종료 시 UObject 일괄 삭제 전에 불러야 한다
	void CloseAllEditors() { Editors.Reset(); }

	// 이번 프레임에 프리뷰를 그릴 에디터들. 패널이 꺼져 있으면 비어 있다
	void GetPreviewsToRender(TArray<const FSkeletalMeshEditor*>& OutEditors) const;

private:
	// Mock 데이터를 여는 임시 버튼 창
	// TODO: 콘텐츠 브라우저에서 에셋을 열 수 있게 되면 삭제
	void DrawDebugLauncher();

	TArray<TUniquePtr<FSkeletalMeshEditor>> Editors;
	int32 NextEditorId = 0;     // 창마다 고유한 프리뷰 ViewId 번호. 닫아도 재사용하지 않는다
};
