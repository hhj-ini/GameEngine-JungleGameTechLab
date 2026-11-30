#pragma once

#include "NavigationTypes.h"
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

	void GetAllPolyEdges(bool bGatherInteriorPolyEdges, bool bGatherExteriorNavMeshEdges, TArray<FVector>& OutInteriorPolyEdgeVerts, TArray<FVector>& OutExteriorNavMeshEdgeVerts) const;
	void GetTilePolyEdges(const dtMeshTile& Tile, bool bGatherInteriorPolyEdges, bool bGatherExteriorNavMeshEdges, TArray<FVector>& OutInteriorPolyEdgeVerts, TArray<FVector>& OutExteriorNavMeshEdgeVerts) const;

	ARecastNavMesh* NavMeshOwner = nullptr;
	dtNavMesh* DetourNavMesh = nullptr;

	mutable dtNavMeshQuery SharedNavQuery;
};