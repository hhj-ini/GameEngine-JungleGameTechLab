#pragma once

#include "Core/Types.h"
#include "Containers/Array.h"
#include "Math/Matrix.h"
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

	TUniquePtr<FVertexBuffer> OpaqueTriVB;
	uint32 OpaqueTriVertexCount = 0;

	TUniquePtr<FVertexBuffer> TranslucentTriVB;
	uint32 TranslucentTriVertexCount = 0;

	TUniquePtr<FVertexBuffer> LineVB;
	uint32 LineVertexCount = 0;

	uint32 CachedBuildGeneration = 0;
	ERecastDebugDrawMode CachedMode = static_cast<ERecastDebugDrawMode>(0);
	bool bHasCachedData = false;
};
