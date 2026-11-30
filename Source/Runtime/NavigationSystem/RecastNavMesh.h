#pragma once

#include "NavigationData.h"
#include "RecastNavMesh.generated.h"

class FPImplRecastNavMesh;
struct FRecastBuildConfig;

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

private:
	FPImplRecastNavMesh* RecastNavMeshImpl = nullptr;

public:
	virtual void ConditionalConstructGenerator() override;
	virtual void RebuildAll() override;

	virtual FBox GetBounds() const override;

	virtual void CleanUp() override;

	void GetDebugEdges(TArray<FVector>& OutInteriorVerts, TArray<FVector>& OutExteriorVerts) const;

private:
	FRecastBuildConfig MakeBuildConfig() const;
};