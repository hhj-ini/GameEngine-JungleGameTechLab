#pragma once

#include "UObject/Object.h"
#include "UObject/Class.h"
#include "Containers/Array.h"
#include "NavigationTypes.h"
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
	void RebuildOctree();
	bool GatherNavBounds(FBox& OutBounds) const;

	ANavigationData* GetDefaultNavDataInstance() const { return MainNavData; }
	ARecastNavMesh* GetMainRecastNavMesh() const;
	const TArray<ANavigationData*>& GetNavDataSet() const { return NavDataSet; }

	FNavigationOctree& GetNavOctree() { return NavOctree; }
	const FNavigationOctree& GetNavOctree() const { return NavOctree; }

private:
	ANavigationData* EnsureMainNavData();

private:
	UWorld* World = nullptr;
	FNavigationOctree NavOctree;
	TArray<ANavigationData*> NavDataSet;
	ANavigationData* MainNavData = nullptr;
};
