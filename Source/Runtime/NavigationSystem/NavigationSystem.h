#pragma once

#include "UObject/Object.h"
#include "UObject/Class.h"
#include "Containers/Array.h"
#include "NavigationTypes.h"
#include "NavigationData.h"
#include "NavigationOctree.h"
#include "NavigationSystem.generated.h"

class UWorld;
class FLineBatcher;
class ANavigationData;
class ARecastNavMesh;
class ANavMeshBoundsVolume;

void DrawNavigationDebug(UWorld* World, FLineBatcher* LineBatcher);
void RenderNavigationDebug(UWorld* World, const FMatrix& ViewProjection);

UCLASS()
class UNavigationSystemV1 : public UObject
{
	GENERATED_BODY()

public:
	UNavigationSystemV1() = default;
	virtual ~UNavigationSystemV1() override;

	void InitializeForWorld(UWorld* InWorld);
	void CleanUp();

	UWorld* GetWorld() const { return World; }

	void RegisterNavData(ANavigationData* NavData);
	void UnregisterNavData(ANavigationData* NavData);

	void Build();
	bool CopyNavMeshFrom(const UNavigationSystemV1* SourceNavSys);
	void RebuildOctree();
	bool GatherNavBounds(FBox& OutBounds) const;

	ANavigationData* GetDefaultNavDataInstance() const { return MainNavData; }
	ARecastNavMesh* GetMainRecastNavMesh() const;
	const TArray<ANavigationData*>& GetNavDataSet() const { return NavDataSet; }

	FNavigationOctree& GetNavOctree() { return NavOctree; }
	const FNavigationOctree& GetNavOctree() const { return NavOctree; }

	// Query Interfaces
	FPathFindingResult FindPathSync(const FPathFindingQuery& Query) const;
	FPathFindingResult FindPathToLocationSynchronously(const FVector& PathStart, const FVector& PathEnd, bool bAllowPartialPaths = true) const;
	bool ProjectPointToNavigation(const FVector& Point, FNavLocation& OutLocation, const FVector& Extent = FVector::ZeroVector) const;
	bool NavigationRaycast(const FVector& RayStart, const FVector& RayEnd, FVector& HitLocation) const;
	bool GetRandomReachablePointInRadius(const FVector& Origin, float Radius, FNavLocation& OutResult) const;

	// Debug Path Visualization
	const TArray<FVector>& GetLastDebugPathPoints() const { return LastDebugPathPoints; }
	void ClearDebugPath() { LastDebugPathPoints.Reset(); }

private:
	ANavigationData* EnsureMainNavData();

private:
	UWorld* World = nullptr;
	FNavigationOctree NavOctree;
	TArray<ANavigationData*> NavDataSet;
	ANavigationData* MainNavData = nullptr;
	mutable TArray<FVector> LastDebugPathPoints;
};
