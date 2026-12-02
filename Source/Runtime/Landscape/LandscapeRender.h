#pragma once

#include "Engine/PrimitiveSceneProxy.h"
#include "Landscape/LandscapeVertexFactory.h"

class ULandscapeComponent;
class ALandscapeActor;
class FLandscapeSharedBuffers;
class FLandscapeRenderSystem;
class FLandscapeHeightmapAtlas;
class FConstantBuffer;
class UMaterial;
struct FTerrainData;

// ULandscapeComponent의 렌더 쪽 짝. UE FLandscapeComponentSceneProxy 대응.
// 아틀라스 안 자기 칸에 하이트맵을 굽고, 매 프레임 드로우 1개를 낸다.
class FLandscapeComponentSceneProxy : public FPrimitiveSceneProxy
{
public:
	explicit FLandscapeComponentSceneProxy(ULandscapeComponent* InComponent);
	~FLandscapeComponentSceneProxy() override;

	void UpdateRenderState() override;
	bool HasDynamicMeshElements() const override { return true; }
	void GetDynamicMeshElements(FRenderQueue& Queue, const FViewContext& View) override;

	const FLandscapeVertexFactory& GetVertexFactory() const { return VertexFactory; }
	// 아틀라스에 이 조각의 하이트맵을 다 구웠는지. 굽기에 실패하면 UpdateRenderState가 VertexFactory를 비워 둔다
	bool HasHeightTexture() const { return VertexFactory.IsValid(); }

	static int32 GetLiveCount() { return LiveCount; }
private:
	// 64x64 BGRA8 + 밉 5장 (UE 배치)을 만들어 아틀라스 안 자기 칸 (CX, CY)에 쓴다.
	// R·G = 높이 16bit, B·A = 구워 둔 월드 법선 X·Y (노말맵이 있으면 노말맵 값, 없으면 높이로 계산)
	bool BakeHeightmap(const ULandscapeComponent& Component, const ALandscapeActor& LandscapeActor, const FTerrainData& Data, int32 CX, int32 CY);

	TSharedPtr<FLandscapeRenderSystem> RenderSystem;   // 액터보다 오래 살아도 안전하도록 공유 소유
	TSharedPtr<FLandscapeSharedBuffers> SharedBuffers;   // 액터보다 오래 살아도 안전하도록 공유 소유
	TSharedPtr<FLandscapeHeightmapAtlas> HeightmapAtlas; // 64조각이 같이 쓰는 하이트맵 장들. 같은 이유로 공유 소유
	TUniquePtr<FConstantBuffer> ComponentConstants;      // 아틀라스 안 내 칸 (HeightmapScaleBias, b5)
	FLandscapeComponentConstants BuiltConstants;          // 마지막으로 올린 값. Blend Range만 바뀌면 이것만 고쳐 다시 올린다
	FLandscapeVertexFactory VertexFactory;
	UMaterial* Material = nullptr;
	int32 BuiltBaseX = -1;
	int32 BuiltBaseY = -1;
	float BuiltCellSize = 0.0f;      // 법선을 구울 때 쓴 값. 바뀌면 다시 굽는다
	float BuiltHeightScale = 0.0f;
	uint32 BuiltNormalMapRevision = 0;   // 노말맵이 바뀌면 다시 굽는다

	static inline int32 LiveCount{ 0 };
};
