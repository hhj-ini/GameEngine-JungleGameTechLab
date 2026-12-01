#include "EnginePCH.h"
#include "RecastDebugRenderer.h"
#include "RecastNavMesh.h"
#include "PImplRecastNavMesh.h"
#include "RecastNavMeshGenerator.h"
#include "RecastHelpers.h"
#include "RecastIncludes.h"
#include "Render/RenderCommand.h"
#include "Render/RenderResourceManager.h"

namespace
{
	class FRecastDebugDrawAdapter : public duDebugDraw
	{
	public:
		explicit FRecastDebugDrawAdapter(float InZLift)
			: ZLift(InZLift)
		{
		}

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

			switch (CurrentPrim)
			{
			case DU_DRAW_POINTS:
			{
				constexpr float Half = 0.04f;
				AddLine(KurisuPos - FVector(Half, 0.0f, 0.0f), KurisuPos + FVector(Half, 0.0f, 0.0f), LinearColor);
				AddLine(KurisuPos - FVector(0.0f, Half, 0.0f), KurisuPos + FVector(0.0f, Half, 0.0f), LinearColor);
				AddLine(KurisuPos - FVector(0.0f, 0.0f, Half), KurisuPos + FVector(0.0f, 0.0f, Half), LinearColor);
				break;
			}
			case DU_DRAW_LINES:
			{
				Pending[PendingCount++] = V;
				if (PendingCount == 2)
				{
					LineVertices.Add(Pending[0]);
					LineVertices.Add(Pending[1]);
					PendingCount = 0;
				}
				break;
			}
			case DU_DRAW_TRIS:
			{
				Pending[PendingCount++] = V;
				if (PendingCount == 3)
				{
					TArray<FLineBatchVertex>& Target = ChooseTriTarget(Pending[0].Color.W);
					Target.Add(Pending[0]);
					Target.Add(Pending[1]);
					Target.Add(Pending[2]);
					PendingCount = 0;
				}
				break;
			}
			case DU_DRAW_QUADS:
			{
				Pending[PendingCount++] = V;
				if (PendingCount == 4)
				{
					TArray<FLineBatchVertex>& Target = ChooseTriTarget(Pending[0].Color.W);
					Target.Add(Pending[0]);
					Target.Add(Pending[1]);
					Target.Add(Pending[2]);
					Target.Add(Pending[0]);
					Target.Add(Pending[2]);
					Target.Add(Pending[3]);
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

		TArray<FLineBatchVertex> OpaqueTriVertices;
		TArray<FLineBatchVertex> TranslucentTriVertices;
		TArray<FLineBatchVertex> LineVertices;

	private:
		TArray<FLineBatchVertex>& ChooseTriTarget(float Alpha)
		{
			return (bDepthMask && Alpha >= 0.99f) ? OpaqueTriVertices : TranslucentTriVertices;
		}

		void AddLine(const FVector& A, const FVector& B, const FVector4& Color)
		{
			LineVertices.Add(FLineBatchVertex{ A, FVector2(), Color });
			LineVertices.Add(FLineBatchVertex{ B, FVector2(), Color });
		}

		float ZLift = 0.0f;
		bool bDepthMask = true;
		duDebugDrawPrimitives CurrentPrim = DU_DRAW_LINES;
		FLineBatchVertex Pending[4]{};
		int32 PendingCount = 0;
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
	OpaqueTriVertexCount = 0;

	TranslucentTriVB.reset();
	TranslucentTriVertexCount = 0;

	LineVB.reset();
	LineVertexCount = 0;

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

	if (!Adapter.OpaqueTriVertices.IsEmpty())
	{
		OpaqueTriVertexCount = static_cast<uint32>(Adapter.OpaqueTriVertices.Num());
		OpaqueTriVB = RenderCommand::CreateStaticVertexBuffer(
			Adapter.OpaqueTriVertices.GetData(),
			OpaqueTriVertexCount * sizeof(FLineBatchVertex),
			sizeof(FLineBatchVertex));
	}

	if (!Adapter.TranslucentTriVertices.IsEmpty())
	{
		TranslucentTriVertexCount = static_cast<uint32>(Adapter.TranslucentTriVertices.Num());
		TranslucentTriVB = RenderCommand::CreateStaticVertexBuffer(
			Adapter.TranslucentTriVertices.GetData(),
			TranslucentTriVertexCount * sizeof(FLineBatchVertex),
			sizeof(FLineBatchVertex));
	}

	if (!Adapter.LineVertices.IsEmpty())
	{
		LineVertexCount = static_cast<uint32>(Adapter.LineVertices.Num());
		LineVB = RenderCommand::CreateStaticVertexBuffer(
			Adapter.LineVertices.GetData(),
			LineVertexCount * sizeof(FLineBatchVertex),
			sizeof(FLineBatchVertex));
	}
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

	if (OpaqueTriVertexCount == 0 && TranslucentTriVertexCount == 0 && LineVertexCount == 0)
	{
		return;
	}

	FMatrix VP = ViewProjection;
	RenderCommand::UpdateBufferData(ViewProjCB.get(), &VP, sizeof(FMatrix));

	if (OpaqueTriVB && OpaqueTriVertexCount > 0)
	{
		RenderCommand::BindPipelineState(OpaqueTriPSO);
		RenderCommand::BindVertexBuffer(OpaqueTriVB.get());
		RenderCommand::BindConstantBuffer(0, ViewProjCB.get(), EShaderBindFlagBits::Vertex);
		RenderCommand::Draw(OpaqueTriVertexCount, 0);
	}

	if (TranslucentTriVB && TranslucentTriVertexCount > 0)
	{
		RenderCommand::BindPipelineState(TranslucentTriPSO);
		RenderCommand::BindVertexBuffer(TranslucentTriVB.get());
		RenderCommand::BindConstantBuffer(0, ViewProjCB.get(), EShaderBindFlagBits::Vertex);
		RenderCommand::Draw(TranslucentTriVertexCount, 0);
	}

	if (LineVB && LineVertexCount > 0)
	{
		RenderCommand::BindPipelineState(LinePSO);
		RenderCommand::BindVertexBuffer(LineVB.get());
		RenderCommand::BindConstantBuffer(0, ViewProjCB.get(), EShaderBindFlagBits::Vertex);
		RenderCommand::Draw(LineVertexCount, 0);
	}
}
