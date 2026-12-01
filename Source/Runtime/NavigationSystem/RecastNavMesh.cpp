#include "EnginePCH.h"
#include "RecastNavMesh.h"
#include "NavDataGenerator.h"
#include "PImplRecastNavMesh.h"
#include "RecastNavMeshGenerator.h"
#include "RecastDebugRenderer.h"
#include <algorithm>

ARecastNavMesh::ARecastNavMesh()
{
	RecastNavMeshImpl = new FPImplRecastNavMesh(this);

	CellSize = 0.25f;
	CellHeight = 0.1f;
	AgentRadius = 0.4f;
	AgentHeight = 1.8f;
	AgentMaxSlope = 45.0f;
	AgentMaxStepHeight = 0.45f;
	MinRegionArea = 8.0f;
	MergeRegionSize = 20.0f;
	MaxSimplificationError = 1.3f;

	NavDataConfig.AgentRadius = AgentRadius;
	NavDataConfig.AgentHeight = AgentHeight;
	NavDataConfig.AgentStepHeight = AgentMaxStepHeight;
	NavDataConfig.DefaultQueryExtent = FVector(0.5f, 0.5f, 2.5f);

	bEnableDrawing = true;
}

ARecastNavMesh::~ARecastNavMesh()
{
	CleanUp();
}

void ARecastNavMesh::ConditionalConstructGenerator()
{
	if (NavDataGenerator)
	{
		NavDataGenerator->CancelBuild();
		NavDataGenerator.reset();
	}

	TSharedPtr<FRecastNavMeshGenerator> Generator = MakeShared<FRecastNavMeshGenerator>();
	Generator->SetConfig(MakeBuildConfig());
	NavDataGenerator = Generator;
}

void ARecastNavMesh::RebuildAll()
{
	if (!NavDataGenerator)
	{
		ConditionalConstructGenerator();
	}

	if (!RecastNavMeshImpl)
	{
		RecastNavMeshImpl = new FPImplRecastNavMesh(this);
	}

	FRecastNavMeshGenerator* RecastNavMeshGen = static_cast<FRecastNavMeshGenerator*>(NavDataGenerator.get());
	if (!RecastNavMeshGen)
	{
		return;
	}

	RecastNavMeshGen->SetConfig(MakeBuildConfig());

	if (RecastNavMeshGen->RebuildAll())
	{
		RecastNavMeshImpl->SetRecastMesh(RecastNavMeshGen->ReleaseNavMesh().release());
	}
	else
	{
		RecastNavMeshImpl->SetRecastMesh(nullptr);
	}

	++BuildGeneration;
}

FBox ARecastNavMesh::GetBounds() const
{
	return RecastNavMeshImpl ? RecastNavMeshImpl->GetNavMeshBounds() : FBox{ FVector::ZeroVector, FVector::ZeroVector };
}

void ARecastNavMesh::CleanUp()
{
	if (DebugRenderer)
	{
		DebugRenderer->Reset();
		DebugRenderer.reset();
	}

	if (NavDataGenerator)
	{
		NavDataGenerator->CancelBuild();
		NavDataGenerator.reset();
	}

	if (RecastNavMeshImpl)
	{
		delete RecastNavMeshImpl;
		RecastNavMeshImpl = nullptr;
	}

	Super::CleanUp();
}

void ARecastNavMesh::GetDebugEdges(TArray<FVector>& OutInteriorVerts, TArray<FVector>& OutExteriorVerts) const
{
	if (RecastNavMeshImpl)
	{
		RecastNavMeshImpl->GetAllPolyEdges(true, true, OutInteriorVerts, OutExteriorVerts);
	}
}

void ARecastNavMesh::RenderDebug(const FMatrix& ViewProjection)
{
	if (!bEnableDrawing || DebugDrawMode == ERecastDebugDrawMode::None)
	{
		return;
	}

	if (!DebugRenderer)
	{
		DebugRenderer = MakeUnique<FRecastDebugRenderer>();
	}

	DebugRenderer->Render(*this, ViewProjection);
}

FRecastBuildConfig ARecastNavMesh::MakeBuildConfig() const
{
	FRecastBuildConfig OutConfig;

	const float SafeCellSize = std::max(CellSize, 0.01f);
	const float SafeCellHeight = std::max(CellHeight, 0.01f);

	OutConfig.cs = SafeCellSize;
	OutConfig.ch = SafeCellHeight;
	OutConfig.walkableSlopeAngle = AgentMaxSlope;
	OutConfig.maxSimplificationError = MaxSimplificationError;
	OutConfig.minRegionArea = static_cast<int>(MinRegionArea * MinRegionArea);
	OutConfig.mergeRegionArea = static_cast<int>(MergeRegionSize * MergeRegionSize);
	OutConfig.maxEdgeLen = static_cast<int>(12.0f / SafeCellSize);
	OutConfig.detailSampleDist = SafeCellSize * 6.0f;
	OutConfig.detailSampleMaxError = SafeCellHeight * 1.0f;
	OutConfig.AgentRadius = AgentRadius;
	OutConfig.AgentHeight = AgentHeight;
	OutConfig.AgentMaxClimb = AgentMaxStepHeight;

	return OutConfig;
}
