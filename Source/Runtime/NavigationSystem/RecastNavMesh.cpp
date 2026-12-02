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
	TileSize = 128;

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

bool ARecastNavMesh::CopyNavMeshFrom(const ARecastNavMesh& Source)
{
	if (!Source.RecastNavMeshImpl)
	{
		return false;
	}

	if (!RecastNavMeshImpl)
	{
		RecastNavMeshImpl = new FPImplRecastNavMesh(this);
	}

	if (!RecastNavMeshImpl->CloneFrom(*Source.RecastNavMeshImpl))
	{
		return false;
	}

	++BuildGeneration;
	return true;
}

FBox ARecastNavMesh::GetBounds() const
{
	return RecastNavMeshImpl ? RecastNavMeshImpl->GetNavMeshBounds() : FBox{ FVector::ZeroVector, FVector::ZeroVector };
}

FPathFindingResult ARecastNavMesh::FindPath(const FNavAgentProperties& AgentProperties, const FPathFindingQuery& Query) const
{
	(void)AgentProperties;

	if (!RecastNavMeshImpl)
	{
		return FPathFindingResult(ENavigationQueryResult::Error);
	}

	TSharedPtr<FNavigationPath> NavPath = Query.PathInstanceToFill;
	if (!NavPath)
	{
		NavPath = MakeShared<FNavMeshPath>();
	}

	FNavMeshPath* NavMeshPath = static_cast<FNavMeshPath*>(NavPath.get());
	const ENavigationQueryResult::Type Status = RecastNavMeshImpl->FindPath(
		Query.StartLocation,
		Query.EndLocation,
		*NavMeshPath,
		Query.bAllowPartialPaths);

	FPathFindingResult Result(Status);
	Result.Path = NavPath;
	return Result;
}

bool ARecastNavMesh::ProjectPoint(const FVector& Point, FNavLocation& OutLocation, const FVector& Extent) const
{
	return RecastNavMeshImpl ? RecastNavMeshImpl->ProjectPointToNavMesh(Point, OutLocation, Extent) : false;
}

bool ARecastNavMesh::Raycast(const FVector& RayStart, const FVector& RayEnd, FVector& HitLocation) const
{
	return RecastNavMeshImpl ? RecastNavMeshImpl->Raycast(RayStart, RayEnd, HitLocation) : false;
}

bool ARecastNavMesh::FindMoveAlongSurface(const FNavLocation& StartLocation, const FVector& TargetPosition, FNavLocation& OutLocation) const
{
	return RecastNavMeshImpl ? RecastNavMeshImpl->FindMoveAlongSurface(StartLocation, TargetPosition, OutLocation) : false;
}

bool ARecastNavMesh::GetRandomReachablePointInRadius(const FVector& Origin, float Radius, FNavLocation& OutResult) const
{
	return RecastNavMeshImpl ? RecastNavMeshImpl->GetRandomReachablePointInRadius(Origin, Radius, OutResult) : false;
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
	OutConfig.tileSize = std::max(TileSize, 16);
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
