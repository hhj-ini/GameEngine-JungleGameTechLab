#include "EnginePCH.h"
#include "PImplRecastNavMesh.h"
#include "RecastNavMesh.h"
#include "RecastHelpers.h"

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
