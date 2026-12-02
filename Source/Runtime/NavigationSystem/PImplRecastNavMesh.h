#pragma once

#include "NavigationTypes.h"
#include "NavMeshPath.h"
#include "RecastNavMeshGenerator.h"

class ARecastNavMesh;

class FPImplRecastNavMesh
{
public:
	FPImplRecastNavMesh(ARecastNavMesh* Owner);
	~FPImplRecastNavMesh();

	FPImplRecastNavMesh(const FPImplRecastNavMesh&) = delete;
	FPImplRecastNavMesh& operator=(const FPImplRecastNavMesh&) = delete;

	FBox GetNavMeshBounds() const;

	dtNavMesh const* GetRecastMesh() const { return DetourNavMesh; };
	dtNavMesh* GetRecastMesh() { return DetourNavMesh; };
	void ReleaseDetourNavMesh();

	void SetRecastMesh(dtNavMesh* NavMesh);
	bool CloneFrom(const FPImplRecastNavMesh& Source);

	// 살아 있는 dtNavMesh 수. 레벨 전환 누수 확인용
	static int32 GetLiveDetourCount() { return LiveDetourCount; }

	void GetAllPolyEdges(bool bGatherInteriorPolyEdges, bool bGatherExteriorNavMeshEdges, TArray<FVector>& OutInteriorPolyEdgeVerts, TArray<FVector>& OutExteriorNavMeshEdgeVerts) const;
	void GetTilePolyEdges(const dtMeshTile& Tile, bool bGatherInteriorPolyEdges, bool bGatherExteriorNavMeshEdges, TArray<FVector>& OutInteriorPolyEdgeVerts, TArray<FVector>& OutExteriorNavMeshEdgeVerts) const;

	ARecastNavMesh* NavMeshOwner = nullptr;
	dtNavMesh* DetourNavMesh = nullptr;

	mutable dtNavMeshQuery SharedNavQuery;

	bool ProjectPointToNavMesh(const FVector& Point, FNavLocation& OutLocation, const FVector& Extent = FVector::ZeroVector) const;

	ENavigationQueryResult::Type FindPath(const FVector& StartLoc, const FVector& EndLoc, FNavMeshPath& Path, bool bAllowPartialPaths = true) const;

	bool Raycast(const FVector& RayStart, const FVector& RayEnd, FVector& HitLocation) const;

	bool FindMoveAlongSurface(const FNavLocation& StartLocation, const FVector& TargetPosition, FNavLocation& OutLocation) const;

	bool GetRandomReachablePointInRadius(const FVector& Origin, float Radius, FNavLocation& OutLocation) const;

private:
	static inline int32 LiveDetourCount{ 0 };

};