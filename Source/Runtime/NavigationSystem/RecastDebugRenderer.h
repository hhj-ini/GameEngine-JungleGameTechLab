#pragma once

#include "Core/Types.h"
#include "Containers/Array.h"
#include "Math/Matrix.h"
#include "Math/Frustum.h"
#include "Render/Buffer.h"
#include "Render/PipelineState.h"
#include "Render/Vertex.h"

class ARecastNavMesh;
enum class ERecastDebugDrawMode : uint8;

class FRecastDebugRenderer
{
public:
	FRecastDebugRenderer() = default;
	~FRecastDebugRenderer() = default;

	FRecastDebugRenderer(const FRecastDebugRenderer&) = delete;
	FRecastDebugRenderer& operator=(const FRecastDebugRenderer&) = delete;

	void Render(const ARecastNavMesh& NavMesh, const FMatrix& ViewProjection);
	void Reset();

private:
	bool EnsurePipelineResources();
	void RebuildBuffers(const ARecastNavMesh& NavMesh, ERecastDebugDrawMode Mode);

	FShaderProgram* Shader = nullptr;
	TUniquePtr<FConstantBuffer> ViewProjCB;

	FPipelineState OpaqueTriPSO;
	FPipelineState TranslucentTriPSO;
	FPipelineState LinePSO;

	// 디버그 지오메트리 한 덩어리. Detour 타일 하나 = 청크 하나.
	// 정점은 아래 공유 버퍼 3개에 청크 순서로 이어 붙어 있고, 청크는 자기 구간만 가리킨다
	struct FChunk
	{
		FBox Bounds;                 // Kurisu 월드 공간. 프러스텀 컬링용
		uint32 OpaqueStart = 0;
		uint32 OpaqueCount = 0;
		uint32 TranslucentStart = 0;
		uint32 TranslucentCount = 0;
		uint32 LineStart = 0;
		uint32 LineCount = 0;
	};
	TArray<FChunk> Chunks;

	TUniquePtr<FVertexBuffer> OpaqueTriVB;
	TUniquePtr<FVertexBuffer> TranslucentTriVB;
	TUniquePtr<FVertexBuffer> LineVB;

	uint32 CachedBuildGeneration = 0;
	ERecastDebugDrawMode CachedMode = static_cast<ERecastDebugDrawMode>(0);
	bool bHasCachedData = false;
};
