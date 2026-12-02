#include "EnginePCH.h"
#include "RecastDebugRenderer.h"
#include "RecastNavMesh.h"
#include "PImplRecastNavMesh.h"
#include "RecastNavMeshGenerator.h"
#include "RecastHelpers.h"
#include "RecastIncludes.h"
#include "Render/RenderCommand.h"
#include "Render/RenderResourceManager.h"
#include "NavMeshDebugStats.h"

#include <cmath>
#include <limits>
#include <unordered_map>

namespace
{
	// 한 청크(타일)에 모인 디버그 정점들
	struct FChunkGeometry
	{
		TArray<FLineBatchVertex> OpaqueTriVertices;
		TArray<FLineBatchVertex> TranslucentTriVertices;
		TArray<FLineBatchVertex> LineVertices;
		FBox Bounds{
			FVector(std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max()),
			FVector(std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest()) };

		void Grow(const FVector& P)
		{
			Bounds.Min.X = std::min(Bounds.Min.X, P.X); Bounds.Max.X = std::max(Bounds.Max.X, P.X);
			Bounds.Min.Y = std::min(Bounds.Min.Y, P.Y); Bounds.Max.Y = std::max(Bounds.Max.Y, P.Y);
			Bounds.Min.Z = std::min(Bounds.Min.Z, P.Z); Bounds.Max.Z = std::max(Bounds.Max.Z, P.Z);
		}
	};

	// Recast 디버그 드로우를 받아 Detour 타일 격자 단위로 나눠 담는다.
	// 프리미티브(선·삼각형·사각형) 하나는 첫 정점이 속한 타일로 통째로 들어간다.
	// 타일 격자를 모르면(Detour 메시가 없는 모드) 전부 청크 하나에 담는다.
	class FRecastDebugDrawAdapter : public duDebugDraw
	{
	public:
		explicit FRecastDebugDrawAdapter(float InZLift)
			: ZLift(InZLift)
		{
		}

		// Detour 타일 격자 (Recast 좌표: X·Z가 바닥면)
		void SetTileGrid(const float* InOrigin, float InTileWidth, float InTileHeight)
		{
			if (!InOrigin || InTileWidth <= 0.0f || InTileHeight <= 0.0f)
				return;
			GridOriginX = InOrigin[0];
			GridOriginZ = InOrigin[2];
			TileWidth = InTileWidth;
			TileHeight = InTileHeight;
			bHasTileGrid = true;
		}

		TArray<FChunkGeometry>& GetChunks() { return Chunks; }

		~FRecastDebugDrawAdapter() override = default;

		void depthMask(bool state) override
		{
			bDepthMask = state;
		}

		void texture(bool state) override
		{
			(void)state;
		}

		void begin(duDebugDrawPrimitives prim, float size = 1.0f) override
		{
			(void)size;
			CurrentPrim = prim;
			PendingCount = 0;
		}

		void vertex(const float* pos, unsigned int color) override
		{
			if (!pos)
			{
				return;
			}
			vertex(pos[0], pos[1], pos[2], color);
		}

		void vertex(const float x, const float y, const float z, unsigned int color) override
		{
			FVector KurisuPos = Recast2KurisuPoint(FVector(x, y, z));
			KurisuPos.Z += ZLift;

			const FColor C = Recast2KurisuColor(color);
			const FVector4 LinearColor(
				C.R / 255.0f,
				C.G / 255.0f,
				C.B / 255.0f,
				C.A / 255.0f);

			const FLineBatchVertex V{ KurisuPos, FVector2(), LinearColor };

			// 프리미티브의 첫 정점이 청크를 정한다
			if (PendingCount == 0)
			{
				PendingChunk = FindOrAddChunk(x, z);
			}

			switch (CurrentPrim)
			{
			case DU_DRAW_POINTS:
			{
				constexpr float Half = 0.04f;
				FChunkGeometry& Chunk = Chunks[PendingChunk];
				AddLine(Chunk, KurisuPos - FVector(Half, 0.0f, 0.0f), KurisuPos + FVector(Half, 0.0f, 0.0f), LinearColor);
				AddLine(Chunk, KurisuPos - FVector(0.0f, Half, 0.0f), KurisuPos + FVector(0.0f, Half, 0.0f), LinearColor);
				AddLine(Chunk, KurisuPos - FVector(0.0f, 0.0f, Half), KurisuPos + FVector(0.0f, 0.0f, Half), LinearColor);
				break;
			}
			case DU_DRAW_LINES:
			{
				Pending[PendingCount++] = V;
				if (PendingCount == 2)
				{
					FChunkGeometry& Chunk = Chunks[PendingChunk];
					AddVertex(Chunk, Chunk.LineVertices, Pending[0]);
					AddVertex(Chunk, Chunk.LineVertices, Pending[1]);
					PendingCount = 0;
				}
				break;
			}
			case DU_DRAW_TRIS:
			{
				Pending[PendingCount++] = V;
				if (PendingCount == 3)
				{
					FChunkGeometry& Chunk = Chunks[PendingChunk];
					TArray<FLineBatchVertex>& Target = ChooseTriTarget(Chunk, Pending[0].Color.W);
					AddVertex(Chunk, Target, Pending[0]);
					AddVertex(Chunk, Target, Pending[1]);
					AddVertex(Chunk, Target, Pending[2]);
					PendingCount = 0;
				}
				break;
			}
			case DU_DRAW_QUADS:
			{
				Pending[PendingCount++] = V;
				if (PendingCount == 4)
				{
					FChunkGeometry& Chunk = Chunks[PendingChunk];
					TArray<FLineBatchVertex>& Target = ChooseTriTarget(Chunk, Pending[0].Color.W);
					AddVertex(Chunk, Target, Pending[0]);
					AddVertex(Chunk, Target, Pending[1]);
					AddVertex(Chunk, Target, Pending[2]);
					AddVertex(Chunk, Target, Pending[0]);
					AddVertex(Chunk, Target, Pending[2]);
					AddVertex(Chunk, Target, Pending[3]);
					PendingCount = 0;
				}
				break;
			}
			default:
				break;
			}
		}

		void vertex(const float* pos, unsigned int color, const float* uv) override
		{
			(void)uv;
			vertex(pos, color);
		}

		void vertex(const float x, const float y, const float z, unsigned int color, const float u, const float v) override
		{
			(void)u;
			(void)v;
			vertex(x, y, z, color);
		}

		void end() override
		{
			PendingCount = 0;
		}

	private:
		// Recast 좌표 (X, Z)가 속한 타일의 청크 번호. 처음 보는 타일이면 청크를 만든다
		int32 FindOrAddChunk(float RecastX, float RecastZ)
		{
			int64 Key = 0;
			if (bHasTileGrid)
			{
				const int32 TX = static_cast<int32>(std::floor((RecastX - GridOriginX) / TileWidth));
				const int32 TY = static_cast<int32>(std::floor((RecastZ - GridOriginZ) / TileHeight));
				Key = (static_cast<int64>(TX) << 32) | static_cast<uint32>(TY);
			}

			if (auto It = ChunkIndexByKey.find(Key); It != ChunkIndexByKey.end())
			{
				return It->second;
			}

			const int32 Index = static_cast<int32>(Chunks.Num());
			Chunks.Add(FChunkGeometry{});
			ChunkIndexByKey.emplace(Key, Index);
			return Index;
		}

		TArray<FLineBatchVertex>& ChooseTriTarget(FChunkGeometry& Chunk, float Alpha)
		{
			return (bDepthMask && Alpha >= 0.99f) ? Chunk.OpaqueTriVertices : Chunk.TranslucentTriVertices;
		}

		static void AddVertex(FChunkGeometry& Chunk, TArray<FLineBatchVertex>& Target, const FLineBatchVertex& V)
		{
			Target.Add(V);
			Chunk.Grow(V.Position);
		}

		static void AddLine(FChunkGeometry& Chunk, const FVector& A, const FVector& B, const FVector4& Color)
		{
			AddVertex(Chunk, Chunk.LineVertices, FLineBatchVertex{ A, FVector2(), Color });
			AddVertex(Chunk, Chunk.LineVertices, FLineBatchVertex{ B, FVector2(), Color });
		}

		float ZLift = 0.0f;
		bool bDepthMask = true;
		duDebugDrawPrimitives CurrentPrim = DU_DRAW_LINES;
		FLineBatchVertex Pending[4]{};
		int32 PendingCount = 0;
		int32 PendingChunk = 0;

		bool bHasTileGrid = false;
		float GridOriginX = 0.0f;
		float GridOriginZ = 0.0f;
		float TileWidth = 1.0f;
		float TileHeight = 1.0f;

		TArray<FChunkGeometry> Chunks;
		std::unordered_map<int64, int32> ChunkIndexByKey;
	};
}

bool FRecastDebugRenderer::EnsurePipelineResources()
{
	if (!Shader)
	{
		Shader = FRenderResourceManager::GetShaderProgram("EngineResources/Shaders/BoundingBoxShader.hlsl");
		if (!Shader)
		{
			return false;
		}

		OpaqueTriPSO.Shader = Shader;
		OpaqueTriPSO.Topology = EPrimitiveTopology::TriangleList;
		OpaqueTriPSO.RasterizerState = ERasterizerState::SolidNone;
		OpaqueTriPSO.BlendState = EBlendState::Opaque;
		OpaqueTriPSO.DepthStencilState = EDepthStencilState::Default;

		TranslucentTriPSO.Shader = Shader;
		TranslucentTriPSO.Topology = EPrimitiveTopology::TriangleList;
		TranslucentTriPSO.RasterizerState = ERasterizerState::SolidNone;
		TranslucentTriPSO.BlendState = EBlendState::AlphaBlend;
		TranslucentTriPSO.DepthStencilState = EDepthStencilState::ReadOnly;

		LinePSO.Shader = Shader;
		LinePSO.Topology = EPrimitiveTopology::LineList;
		LinePSO.RasterizerState = ERasterizerState::SolidNone;
		LinePSO.BlendState = EBlendState::AlphaBlend;
		LinePSO.DepthStencilState = EDepthStencilState::ReadOnly;
	}

	if (!ViewProjCB)
	{
		ViewProjCB = RenderCommand::CreateConstantBuffer(sizeof(FMatrix));
		if (!ViewProjCB)
		{
			return false;
		}
	}

	return true;
}

void FRecastDebugRenderer::Reset()
{
	OpaqueTriVB.reset();
	TranslucentTriVB.reset();
	LineVB.reset();
	Chunks.Reset();
	FNavMeshDebugStats::SetNumChunks(0);

	bHasCachedData = false;
}

void FRecastDebugRenderer::RebuildBuffers(const ARecastNavMesh& NavMesh, ERecastDebugDrawMode Mode)
{
	Reset();

	CachedBuildGeneration = NavMesh.GetBuildGeneration();
	CachedMode = Mode;
	bHasCachedData = true;

	if (Mode == ERecastDebugDrawMode::None)
	{
		return;
	}

	const bool bIs3DVolumeMode =
		Mode == ERecastDebugDrawMode::HeightfieldSolid ||
		Mode == ERecastDebugDrawMode::HeightfieldWalkable ||
		Mode == ERecastDebugDrawMode::NavMeshBVTree;

	FRecastDebugDrawAdapter Adapter(bIs3DVolumeMode ? 0.0f : 0.02f);

	const FPImplRecastNavMesh* Impl = NavMesh.GetRecastNavMeshImpl();
	const dtNavMesh* DetourNavMesh = Impl ? Impl->GetRecastMesh() : nullptr;
	const FRecastNavMeshGenerator* Generator = static_cast<const FRecastNavMeshGenerator*>(NavMesh.GetGenerator());

	// 타일 격자대로 청크를 나눈다. 생성기 디버그 데이터도 같은 Recast 월드 좌표라 같은 격자를 쓴다
	if (DetourNavMesh)
	{
		if (const dtNavMeshParams* Params = DetourNavMesh->getParams())
		{
			Adapter.SetTileGrid(Params->orig, Params->tileWidth, Params->tileHeight);
		}
	}

	switch (Mode)
	{
	case ERecastDebugDrawMode::NavMesh:
		if (DetourNavMesh)
		{
			duDebugDrawNavMesh(&Adapter, *DetourNavMesh, DU_DRAWNAVMESH_OFFMESHCONS | DU_DRAWNAVMESH_COLOR_TILES);
		}
		break;

	case ERecastDebugDrawMode::NavMeshBVTree:
		if (DetourNavMesh)
		{
			duDebugDrawNavMeshBVTree(&Adapter, *DetourNavMesh);
		}
		break;

	case ERecastDebugDrawMode::PolyMesh:
		if (Generator && Generator->GetDebugPolyMesh())
		{
			duDebugDrawPolyMesh(&Adapter, *Generator->GetDebugPolyMesh());
		}
		break;

	case ERecastDebugDrawMode::PolyMeshDetail:
		if (Generator && Generator->GetDebugPolyMeshDetail())
		{
			duDebugDrawPolyMeshDetail(&Adapter, *Generator->GetDebugPolyMeshDetail());
		}
		break;

	case ERecastDebugDrawMode::Contours:
		if (Generator && Generator->GetDebugContourSet())
		{
			duDebugDrawContours(&Adapter, *Generator->GetDebugContourSet());
		}
		break;

	case ERecastDebugDrawMode::RawContours:
		if (Generator && Generator->GetDebugContourSet())
		{
			duDebugDrawRawContours(&Adapter, *Generator->GetDebugContourSet());
		}
		break;

	case ERecastDebugDrawMode::RegionConnections:
		if (Generator && Generator->GetDebugContourSet())
		{
			duDebugDrawRegionConnections(&Adapter, *Generator->GetDebugContourSet());
		}
		break;

	case ERecastDebugDrawMode::CompactHeightfieldSolid:
		if (Generator && Generator->GetDebugCompactHeightfield())
		{
			duDebugDrawCompactHeightfieldSolid(&Adapter, *Generator->GetDebugCompactHeightfield());
		}
		break;

	case ERecastDebugDrawMode::CompactHeightfieldDistance:
		if (Generator && Generator->GetDebugCompactHeightfield())
		{
			duDebugDrawCompactHeightfieldDistance(&Adapter, *Generator->GetDebugCompactHeightfield());
		}
		break;

	case ERecastDebugDrawMode::CompactHeightfieldRegions:
		if (Generator && Generator->GetDebugCompactHeightfield())
		{
			duDebugDrawCompactHeightfieldRegions(&Adapter, *Generator->GetDebugCompactHeightfield());
		}
		break;

	case ERecastDebugDrawMode::HeightfieldWalkable:
		if (Generator && Generator->GetDebugHeightfield())
		{
			duDebugDrawHeightfieldWalkable(&Adapter, *Generator->GetDebugHeightfield());
		}
		break;

	case ERecastDebugDrawMode::HeightfieldSolid:
		if (Generator && Generator->GetDebugHeightfield())
		{
			duDebugDrawHeightfieldSolid(&Adapter, *Generator->GetDebugHeightfield());
		}
		break;

	default:
		break;
	}

	// 청크마다 정점을 공유 버퍼 3개에 이어 붙이고, 청크는 자기 구간과 경계 상자만 기억한다
	TArray<FLineBatchVertex> OpaqueVertices;
	TArray<FLineBatchVertex> TranslucentVertices;
	TArray<FLineBatchVertex> LineVertices;

	for (const FChunkGeometry& Geometry : Adapter.GetChunks())
	{
		const uint32 NumVerts = static_cast<uint32>(
			Geometry.OpaqueTriVertices.Num() + Geometry.TranslucentTriVertices.Num() + Geometry.LineVertices.Num());
		if (NumVerts == 0)
		{
			continue;
		}

		FChunk Chunk;
		Chunk.Bounds = Geometry.Bounds;
		Chunk.OpaqueStart = static_cast<uint32>(OpaqueVertices.Num());
		Chunk.OpaqueCount = static_cast<uint32>(Geometry.OpaqueTriVertices.Num());
		Chunk.TranslucentStart = static_cast<uint32>(TranslucentVertices.Num());
		Chunk.TranslucentCount = static_cast<uint32>(Geometry.TranslucentTriVertices.Num());
		Chunk.LineStart = static_cast<uint32>(LineVertices.Num());
		Chunk.LineCount = static_cast<uint32>(Geometry.LineVertices.Num());

		OpaqueVertices.Append(Geometry.OpaqueTriVertices);
		TranslucentVertices.Append(Geometry.TranslucentTriVertices);
		LineVertices.Append(Geometry.LineVertices);
		Chunks.Add(Chunk);
	}

	FNavMeshDebugStats::SetNumChunks(static_cast<uint32>(Chunks.Num()));

	auto CreateVB = [](const TArray<FLineBatchVertex>& Vertices) -> TUniquePtr<FVertexBuffer>
	{
		if (Vertices.IsEmpty())
		{
			return nullptr;
		}
		return RenderCommand::CreateStaticVertexBuffer(
			Vertices.GetData(),
			static_cast<uint32>(Vertices.Num() * sizeof(FLineBatchVertex)),
			sizeof(FLineBatchVertex));
	};

	OpaqueTriVB = CreateVB(OpaqueVertices);
	TranslucentTriVB = CreateVB(TranslucentVertices);
	LineVB = CreateVB(LineVertices);
}

void FRecastDebugRenderer::Render(const ARecastNavMesh& NavMesh, const FMatrix& ViewProjection)
{
	if (!NavMesh.IsDrawingEnabled() || NavMesh.DebugDrawMode == ERecastDebugDrawMode::None)
	{
		return;
	}

	if (!EnsurePipelineResources())
	{
		return;
	}

	if (!bHasCachedData ||
		CachedBuildGeneration != NavMesh.GetBuildGeneration() ||
		CachedMode != NavMesh.DebugDrawMode)
	{
		RebuildBuffers(NavMesh, NavMesh.DebugDrawMode);
	}

	if (Chunks.IsEmpty())
	{
		return;
	}

	// 뷰 프러스텀 밖 청크는 건너뛴다. 남은 청크 번호만 모아 세 패스가 같이 쓴다
	const FFrustumPlanes Frustum = ExtractFrustumPlanes(ViewProjection);
	TArray<int32> VisibleChunks;
	VisibleChunks.Reserve(static_cast<uint32>(Chunks.Num()));
	for (int32 i = 0; i < static_cast<int32>(Chunks.Num()); ++i)
	{
		uint32 PlaneMask = FrustumAllPlanesMask;
		if (ClassifyBoxInFrustum(Chunks[i].Bounds, Frustum, PlaneMask) != EFrustumTest::Outside)
		{
			VisibleChunks.Add(i);
		}
	}

	uint32 DrawCalls = 0;
	uint64 DrawnVertices = 0;

	if (!VisibleChunks.IsEmpty())
	{
		FMatrix VP = ViewProjection;
		RenderCommand::UpdateBufferData(ViewProjCB.get(), &VP, sizeof(FMatrix));

		// 불투명 → 반투명 → 선 순서는 그대로 둔다 (반투명이 불투명 깊이를 읽어야 한다)
		auto DrawPass = [&](const FPipelineState& PSO, FVertexBuffer* VB, uint32 FChunk::* Start, uint32 FChunk::* Count)
		{
			if (!VB)
			{
				return;
			}

			bool bBound = false;
			for (const int32 ChunkIndex : VisibleChunks)
			{
				const FChunk& Chunk = Chunks[ChunkIndex];
				if (Chunk.*Count == 0)
				{
					continue;
				}

				if (!bBound)
				{
					RenderCommand::BindPipelineState(PSO);
					RenderCommand::BindVertexBuffer(VB);
					RenderCommand::BindConstantBuffer(0, ViewProjCB.get(), EShaderBindFlagBits::Vertex);
					bBound = true;
				}

				RenderCommand::Draw(Chunk.*Count, Chunk.*Start);
				++DrawCalls;
				DrawnVertices += Chunk.*Count;
			}
		};

		DrawPass(OpaqueTriPSO, OpaqueTriVB.get(), &FChunk::OpaqueStart, &FChunk::OpaqueCount);
		DrawPass(TranslucentTriPSO, TranslucentTriVB.get(), &FChunk::TranslucentStart, &FChunk::TranslucentCount);
		DrawPass(LinePSO, LineVB.get(), &FChunk::LineStart, &FChunk::LineCount);
	}

	FNavMeshDebugStats::AddView(
		static_cast<uint32>(Chunks.Num()),
		static_cast<uint32>(VisibleChunks.Num()),
		DrawCalls,
		DrawnVertices);
}
