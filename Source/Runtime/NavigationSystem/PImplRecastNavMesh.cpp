#include "EnginePCH.h"
#include "PImplRecastNavMesh.h"
#include "RecastNavMesh.h"
#include "RecastHelpers.h"
#include <cstring>
#include <random>

namespace
{
	float DetourRand()
	{
		thread_local std::mt19937 Generator(std::random_device{}());
		thread_local std::uniform_real_distribution<float> Dist(0.0f, 1.0f);
		return Dist(Generator);
	}
}

FPImplRecastNavMesh::FPImplRecastNavMesh(ARecastNavMesh* Owner)
	:NavMeshOwner(Owner)
	, DetourNavMesh(nullptr)
{
}

FPImplRecastNavMesh::~FPImplRecastNavMesh()
{
	ReleaseDetourNavMesh();
}

FBox FPImplRecastNavMesh::GetNavMeshBounds() const
{
	FBox Bbox{ FVector::ZeroVector, FVector::ZeroVector };
	bool bHasBounds = false;

	if (DetourNavMesh)
	{
		const dtNavMesh* ConstNavMesh = DetourNavMesh;
		for (int32 TileIdx = 0; TileIdx < ConstNavMesh->getMaxTiles(); ++TileIdx)
		{
			const dtMeshTile* Tile = ConstNavMesh->getTile(TileIdx);
			if (Tile && Tile->header)
			{
				const FBox TileBox = Recast2KurisuBox(Tile->header->bmin, Tile->header->bmax);
				if (!bHasBounds)
				{
					Bbox = TileBox;
					bHasBounds = true;
				}
				else
				{
					Bbox.Expand(TileBox);
				}
			}
		}
	}

	return Bbox;
}

void FPImplRecastNavMesh::ReleaseDetourNavMesh()
{
	if(DetourNavMesh != nullptr)
	{
		dtFreeNavMesh(DetourNavMesh);
		--LiveDetourCount;
	}
	DetourNavMesh = nullptr;
}

void FPImplRecastNavMesh::SetRecastMesh(dtNavMesh* NavMesh)
{
	if(NavMesh == DetourNavMesh)
	{
		return;
	}

	ReleaseDetourNavMesh(); 
	DetourNavMesh = NavMesh;

	if(DetourNavMesh != nullptr)
	{
		++LiveDetourCount;
		SharedNavQuery.init(DetourNavMesh, 2048);
	}
}

bool FPImplRecastNavMesh::CloneFrom(const FPImplRecastNavMesh& Source)
{
	const dtNavMesh* SrcNavMesh = Source.DetourNavMesh;
	if (!SrcNavMesh || !SrcNavMesh->getParams())
	{
		return false;
	}

	dtNavMesh* Cloned = dtAllocNavMesh();
	if (!Cloned)
	{
		return false;
	}

	if (dtStatusFailed(Cloned->init(SrcNavMesh->getParams())))
	{
		dtFreeNavMesh(Cloned);
		return false;
	}

	int32 CopiedTiles = 0;
	for (int32 TileIdx = 0; TileIdx < SrcNavMesh->getMaxTiles(); ++TileIdx)
	{
		const dtMeshTile* SrcTile = SrcNavMesh->getTile(TileIdx);
		if (!SrcTile || !SrcTile->header || !SrcTile->data || SrcTile->dataSize <= 0)
		{
			continue;
		}

		unsigned char* TileCopy = static_cast<unsigned char*>(dtAlloc(SrcTile->dataSize, DT_ALLOC_PERM));
		if (!TileCopy)
		{
			continue;
		}

		std::memcpy(TileCopy, SrcTile->data, static_cast<size_t>(SrcTile->dataSize));
		if (dtStatusFailed(Cloned->addTile(TileCopy, SrcTile->dataSize, DT_TILE_FREE_DATA, 0, nullptr)))
		{
			dtFree(TileCopy);
		}
		else
		{
			++CopiedTiles;
		}
	}

	if (CopiedTiles <= 0)
	{
		dtFreeNavMesh(Cloned);
		return false;
	}

	SetRecastMesh(Cloned);
	return true;
}

void FPImplRecastNavMesh::GetAllPolyEdges(bool bGatherInteriorPolyEdges, bool bGatherExteriorNavMeshEdges, TArray<FVector>& OutInteriorPolyEdgeVerts, TArray<FVector>& OutExteriorNavMeshEdgeVerts) const
{
	if (!DetourNavMesh || (!bGatherInteriorPolyEdges && !bGatherExteriorNavMeshEdges))
	{
		return;
	}

	const dtNavMesh* ConstNavMesh = DetourNavMesh;
	for (int32 TileIdx = 0; TileIdx < ConstNavMesh->getMaxTiles(); ++TileIdx)
	{
		const dtMeshTile* Tile = ConstNavMesh->getTile(TileIdx);
		if (Tile && Tile->header)
		{
			GetTilePolyEdges(*Tile, bGatherInteriorPolyEdges, bGatherExteriorNavMeshEdges, OutInteriorPolyEdgeVerts, OutExteriorNavMeshEdgeVerts);
		}
	}
}

void FPImplRecastNavMesh::GetTilePolyEdges(const dtMeshTile& Tile, bool bGatherInteriorPolyEdges, bool bGatherExteriorNavMeshEdges, TArray<FVector>& OutInteriorPolyEdgeVerts, TArray<FVector>& OutExteriorNavMeshEdgeVerts) const
{
	if (!Tile.header || (!bGatherInteriorPolyEdges && !bGatherExteriorNavMeshEdges))
	{
		return;
	}

	static const float thr = 0.01f * 0.01f;

	const bool bExportAllEdges = bGatherInteriorPolyEdges && !bGatherExteriorNavMeshEdges;

	for (int i = 0; i < Tile.header->polyCount; ++i)
	{
		const dtPoly* Poly = &Tile.polys[i];

		if (Poly->getType() != DT_POLYTYPE_GROUND)
		{
			continue;
		}

		const dtPolyDetail* pd = Tile.detailMeshes ? &Tile.detailMeshes[i] : nullptr;
		for (int j = 0, nj = (int)Poly->vertCount; j < nj; ++j)
		{
			bool bIsExternal = !bExportAllEdges && (Poly->neis[j] == 0 || (Poly->neis[j] & DT_EXT_LINK));
			bool bIsConnected = !bIsExternal;

			if (Poly->getArea() == RC_NULL_AREA)
			{
				if (Poly->neis[j] && !(Poly->neis[j] & DT_EXT_LINK) &&
					Poly->neis[j] <= Tile.header->offMeshBase &&
					Tile.polys[Poly->neis[j] - 1].getArea() != RC_NULL_AREA)
				{
					bIsExternal = true;
					bIsConnected = false;
				}
				else if (Poly->neis[j] == 0)
				{
					bIsExternal = true;
					bIsConnected = false;
				}
			}
			else if (bIsExternal)
			{
				unsigned int k = Poly->firstLink;
				while (k != DT_NULL_LINK)
				{
					const dtLink& link = Tile.links[k];
					k = link.next;

					if (link.edge == j)
					{
						bIsConnected = true;
						break;
					}
				}
			}

			TArray<FVector>* EdgeVerts = bGatherInteriorPolyEdges && bIsConnected ? &OutInteriorPolyEdgeVerts
				: (bGatherExteriorNavMeshEdges && bIsExternal && !bIsConnected ? &OutExteriorNavMeshEdgeVerts : nullptr);
			if (EdgeVerts == nullptr)
			{
				continue;
			}

			const float* V0 = &Tile.verts[Poly->verts[j] * 3];
			const float* V1 = &Tile.verts[Poly->verts[(j + 1) % nj] * 3];

			if (!pd || pd->triCount == 0)
			{
				EdgeVerts->Add(Recast2KurisuPoint(V0));
				EdgeVerts->Add(Recast2KurisuPoint(V1));
				continue;
			}

			for (unsigned int k = 0; k < pd->triCount; ++k)
			{
				const unsigned char* t = &(Tile.detailTris[(pd->triBase + k) * 4]);
				const float* tv[3];

				for (int32 m = 0; m < 3; ++m)
				{
					if (t[m] < Poly->vertCount)
					{
						tv[m] = &Tile.verts[Poly->verts[t[m]] * 3];
					}
					else
					{
						tv[m] = &Tile.detailVerts[(pd->vertBase + (t[m] - Poly->vertCount)) * 3];
					}
				}
				for (int32 m = 0, n = 2; m < 3; n = m++)
				{
					if (dtGetDetailTriEdgeFlags(t[3], n) == 0)
					{
						continue;
					}

					float SegT = 0.0f;

					if (dtDistancePtSegSqr2D(tv[n], V0, V1, SegT) < thr && dtDistancePtSegSqr2D(tv[m], V0, V1, SegT) < thr)
					{
						EdgeVerts->Add(Recast2KurisuPoint(tv[n]));
						EdgeVerts->Add(Recast2KurisuPoint(tv[m]));
					}
				}
			}
		}
	}
}

bool FPImplRecastNavMesh::ProjectPointToNavMesh(const FVector& Point, FNavLocation& OutLocation, const FVector& Extent) const
{
	if (DetourNavMesh == nullptr)
	{
		return false;
	}

	FVector QueryExtent = Extent;
	if (QueryExtent == FVector::ZeroVector)
	{
		QueryExtent = (NavMeshOwner && NavMeshOwner->GetDefaultQueryExtent() != FVector::ZeroVector)
			? NavMeshOwner->GetDefaultQueryExtent()
			: FVector(0.5f, 0.5f, 2.5f);
	}

	const FVector RecastCenter = Kurisu2RecastPoint(Point);
	const float Center[3] = { RecastCenter.X, RecastCenter.Y, RecastCenter.Z };
	const float HalfExtents[3] = { fabsf(QueryExtent.X), fabsf(QueryExtent.Z), fabsf(QueryExtent.Y) };

	dtQueryFilter Filter;
	dtPolyRef NearestRef = 0;
	float NearestPt[3] = { 0.0f, 0.0f, 0.0f };
	const dtStatus Status = SharedNavQuery.findNearestPoly(Center, HalfExtents, &Filter, &NearestRef, NearestPt);

	if (dtStatusSucceed(Status) && NearestRef != 0)
	{
		OutLocation.Location = Recast2KurisuPoint(NearestPt);
		OutLocation.NodeRef = static_cast<NavNodeRef>(NearestRef);
		return true;
	}

	return false;
}

ENavigationQueryResult::Type FPImplRecastNavMesh::FindPath(const FVector& StartLoc, const FVector& EndLoc, FNavMeshPath& Path, bool bAllowPartialPaths) const
{
	if (DetourNavMesh == nullptr)
	{
		return ENavigationQueryResult::Type::Error;
	}

	Path.ResetForRepath();

	FVector Extent = FVector(0.5f, 0.5f, 2.5f);
	if (NavMeshOwner && NavMeshOwner->GetDefaultQueryExtent() != FVector::ZeroVector)
	{
		Extent = NavMeshOwner->GetDefaultQueryExtent();
	}

	FNavLocation StartNavLoc;
	if (!ProjectPointToNavMesh(StartLoc, StartNavLoc, Extent))
	{
		Path.SetErrorStartLocationNonNavigable(true);
		return ENavigationQueryResult::Type::Fail;
	}

	FNavLocation EndNavLoc;
	if (!ProjectPointToNavMesh(EndLoc, EndNavLoc, Extent))
	{
		Path.SetErrorEndLocationNonNavigable(true);
		return ENavigationQueryResult::Type::Fail;
	}

	const FVector RecastStart = Kurisu2RecastPoint(StartNavLoc.Location);
	const FVector RecastEnd = Kurisu2RecastPoint(EndNavLoc.Location);
	const float StartPos[3] = { RecastStart.X, RecastStart.Y, RecastStart.Z };
	const float EndPos[3] = { RecastEnd.X, RecastEnd.Y, RecastEnd.Z };

	const dtPolyRef StartRef = static_cast<dtPolyRef>(StartNavLoc.NodeRef);
	const dtPolyRef EndRef = static_cast<dtPolyRef>(EndNavLoc.NodeRef);

	constexpr int32 MaxPolys = 256;
	dtPolyRef Polys[MaxPolys];
	int32 PolyCount = 0;

	dtQueryFilter Filter;
	dtStatus Status = SharedNavQuery.findPath(StartRef, EndRef, StartPos, EndPos, &Filter, Polys, &PolyCount, MaxPolys);
	if (dtStatusFailed(Status) || PolyCount <= 0)
	{
		return ENavigationQueryResult::Type::Fail;
	}

	if (dtStatusDetail(Status, DT_OUT_OF_NODES))
	{
		Path.SetSearchReachedLimit(true);
	}

	const bool bPartial = dtStatusDetail(Status, DT_PARTIAL_RESULT) || (Polys[PolyCount - 1] != EndRef);
	float ActualEndPos[3] = { EndPos[0], EndPos[1], EndPos[2] };
	if (bPartial)
	{
		if (!bAllowPartialPaths)
		{
			return ENavigationQueryResult::Type::Fail;
		}
		Path.SetIsPartial(true);
		SharedNavQuery.closestPointOnPoly(Polys[PolyCount - 1], EndPos, ActualEndPos, nullptr);
	}

	for (int32 Index = 0; Index < PolyCount; ++Index)
	{
		Path.PathCorridor.Add(static_cast<NavNodeRef>(Polys[Index]));
	}

	float StraightPath[MaxPolys * 3];
	unsigned char StraightPathFlags[MaxPolys];
	dtPolyRef StraightRefs[MaxPolys];
	int StraightPathCount = 0;

	Status = SharedNavQuery.findStraightPath(StartPos, ActualEndPos, Polys, PolyCount, StraightPath, StraightPathFlags, StraightRefs, &StraightPathCount, MaxPolys, DT_STRAIGHTPATH_AREA_CROSSINGS);

	if (dtStatusFailed(Status) || StraightPathCount <= 0)
	{
		return ENavigationQueryResult::Type::Fail;
	}

	for (int32 Index = 0; Index < StraightPathCount; ++Index)
	{
		FNavPathPoint PathPoint;
		PathPoint.Location = Recast2KurisuPoint(&StraightPath[Index * 3]);
		PathPoint.NodeRef = static_cast<NavNodeRef>(StraightRefs[Index]);
		PathPoint.Flags = StraightPathFlags[Index];
		Path.GetPathPoints().Add(PathPoint);
	}

	Path.SetIsStringPulled(true);
	Path.MarkReady();

	return ENavigationQueryResult::Type::Success;
}

bool FPImplRecastNavMesh::Raycast(const FVector& RayStart, const FVector& RayEnd, FVector& HitLocation) const
{
	if (DetourNavMesh == nullptr)
	{
		return false;
	}

	FNavLocation StartNavLoc;
	if (!ProjectPointToNavMesh(RayStart, StartNavLoc))
	{
		HitLocation = RayStart;
		return true;
	}

	const FVector RecastStart = Kurisu2RecastPoint(StartNavLoc.Location);
	const FVector RecastEnd = Kurisu2RecastPoint(RayEnd);
	const float StartPos[3] = { RecastStart.X, RecastStart.Y, RecastStart.Z };
	const float EndPos[3] = { RecastEnd.X, RecastEnd.Y, RecastEnd.Z };

	float T = 0.0f;
	float HitNormal[3] = { 0.0f, 0.0f, 0.0f };

	dtQueryFilter Filter;
	const dtStatus Status = SharedNavQuery.raycast(static_cast<dtPolyRef>(StartNavLoc.NodeRef), StartPos, EndPos, &Filter, &T, HitNormal, nullptr, nullptr, 0);

	if (dtStatusSucceed(Status) && T < 1.0f)
	{
		HitLocation = StartNavLoc.Location + (RayEnd - StartNavLoc.Location) * T;
		return true;
	}

	HitLocation = RayEnd;
	return false;
}

bool FPImplRecastNavMesh::FindMoveAlongSurface(const FNavLocation& StartLocation, const FVector& TargetPosition, FNavLocation& OutLocation) const
{
	if (DetourNavMesh == nullptr)
	{
		return false;
	}

	FNavLocation ValidStart = StartLocation;
	if (ValidStart.NodeRef == 0)
	{
		if (!ProjectPointToNavMesh(StartLocation.Location, ValidStart))
		{
			return false;
		}
	}

	const FVector RecastStart = Kurisu2RecastPoint(ValidStart.Location);
	const FVector RecastTarget = Kurisu2RecastPoint(TargetPosition);
	const float StartPos[3] = { RecastStart.X, RecastStart.Y, RecastStart.Z };
	const float TargetPos[3] = { RecastTarget.X, RecastTarget.Y, RecastTarget.Z };

	dtQueryFilter Filter;
	float ResultPos[3] = { 0.0f, 0.0f, 0.0f };
	constexpr int MaxVisited = 16;
	dtPolyRef Visited[MaxVisited];
	int VisitedCount = 0;

	const dtStatus Status = SharedNavQuery.moveAlongSurface(static_cast<dtPolyRef>(ValidStart.NodeRef), StartPos, TargetPos, &Filter, ResultPos, Visited, &VisitedCount, MaxVisited);

	if (dtStatusSucceed(Status))
	{
		OutLocation.Location = Recast2KurisuPoint(ResultPos);
		OutLocation.NodeRef = (VisitedCount > 0) ? static_cast<NavNodeRef>(Visited[VisitedCount - 1]) : ValidStart.NodeRef;
		return true;
	}

	return false;
}

bool FPImplRecastNavMesh::GetRandomReachablePointInRadius(const FVector& Origin, float Radius, FNavLocation& OutLocation) const
{
	if (DetourNavMesh == nullptr || Radius <= 0.0f)
	{
		return false;
	}

	FNavLocation StartNavLoc;
	if (!ProjectPointToNavMesh(Origin, StartNavLoc))
	{
		return false;
	}

	const FVector RecastCenter = Kurisu2RecastPoint(StartNavLoc.Location);
	const float CenterPos[3] = { RecastCenter.X, RecastCenter.Y, RecastCenter.Z };

	dtQueryFilter Filter;
	dtPolyRef RandomRef = 0;
	float RandomPt[3] = { 0.0f, 0.0f, 0.0f };
	const dtStatus Status = SharedNavQuery.findRandomPointAroundCircle(static_cast<dtPolyRef>(StartNavLoc.NodeRef), CenterPos, Radius, &Filter, &DetourRand, &RandomRef, RandomPt);

	if (dtStatusSucceed(Status) && RandomRef != 0)
	{
		OutLocation.Location = Recast2KurisuPoint(RandomPt);
		OutLocation.NodeRef = static_cast<NavNodeRef>(RandomRef);
		return true;
	}

	return false;
}
