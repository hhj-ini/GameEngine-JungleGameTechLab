#pragma once

#include "NavigationData.h"
#include "RecastNavMesh.generated.h"

class FPImplRecastNavMesh;
class FRecastDebugRenderer;
struct FRecastBuildConfig;

UENUM()
enum class ERecastDebugDrawMode : uint8
{
	None,
	NavMesh,
	NavMeshBVTree,
	PolyMesh,
	PolyMeshDetail,
	Contours,
	RawContours,
	RegionConnections,
	CompactHeightfieldSolid,
	CompactHeightfieldDistance,
	CompactHeightfieldRegions,
	HeightfieldWalkable,
	HeightfieldSolid,
};

UCLASS()
class ARecastNavMesh : public ANavigationData
{
	GENERATED_BODY()

public:
	ARecastNavMesh();
	virtual ~ARecastNavMesh() override;

	UPROPERTY(EditAnywhere)
	float CellSize;

	UPROPERTY(EditAnywhere)
	float CellHeight;

	UPROPERTY(EditAnywhere)
	float AgentRadius;

	UPROPERTY(EditAnywhere)
	float AgentHeight;

	UPROPERTY(EditAnywhere)
	float AgentMaxSlope;

	UPROPERTY(EditAnywhere)
	float AgentMaxStepHeight;

	UPROPERTY(EditAnywhere)
	float MinRegionArea;

	UPROPERTY(EditAnywhere)
	float MergeRegionSize;

	UPROPERTY(EditAnywhere)
	float MaxSimplificationError;

	// 타일 한 변의 복셀 수 (월드 크기 = TileSize * CellSize). 128 * 0.25m = 32m
	UPROPERTY(EditAnywhere)
	int32 TileSize = 128;

	UPROPERTY(EditAnywhere)
	ERecastDebugDrawMode DebugDrawMode = ERecastDebugDrawMode::NavMesh;

private:
	FPImplRecastNavMesh* RecastNavMeshImpl = nullptr;
	TUniquePtr<FRecastDebugRenderer> DebugRenderer;
	uint32 BuildGeneration = 0;

public:
	virtual void ConditionalConstructGenerator() override;
	virtual void RebuildAll() override;
	bool CopyNavMeshFrom(const ARecastNavMesh& Source);

	virtual FBox GetBounds() const override;
	virtual FPathFindingResult FindPath(const FNavAgentProperties& AgentProperties, const FPathFindingQuery& Query) const override;
	virtual bool ProjectPoint(const FVector& Point, FNavLocation& OutLocation, const FVector& Extent) const override;
	virtual bool Raycast(const FVector& RayStart, const FVector& RayEnd, FVector& HitLocation) const override;
	virtual bool FindMoveAlongSurface(const FNavLocation& StartLocation, const FVector& TargetPosition, FNavLocation& OutLocation) const override;
	virtual bool GetRandomReachablePointInRadius(const FVector& Origin, float Radius, FNavLocation& OutResult) const override;

	virtual void CleanUp() override;

	const FPImplRecastNavMesh* GetRecastNavMeshImpl() const { return RecastNavMeshImpl; }
	uint32 GetBuildGeneration() const { return BuildGeneration; }

	void GetDebugEdges(TArray<FVector>& OutInteriorVerts, TArray<FVector>& OutExteriorVerts) const;
	void RenderDebug(const FMatrix& ViewProjection);

private:
	FRecastBuildConfig MakeBuildConfig() const;
};