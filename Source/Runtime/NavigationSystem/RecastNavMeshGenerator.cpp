#include "EnginePCH.h"
#include "RecastNavMeshGenerator.h"
#include "NavigationOctree.h"
#include "NavRelevantInterface.h"
#include "RecastGeometryExport.h"
#include "RecastHelpers.h"

#include <algorithm>
#include <cmath>

void FDetourNavMeshDeleter::operator()(dtNavMesh* Mesh) const
{
	if (Mesh)
	{
		dtFreeNavMesh(Mesh);
	}
}

void FRecastHeightfieldDeleter::operator()(rcHeightfield* Ptr) const
{
	if (Ptr)
	{
		rcFreeHeightField(Ptr);
	}
}

void FRecastCompactHeightfieldDeleter::operator()(rcCompactHeightfield* Ptr) const
{
	if (Ptr)
	{
		rcFreeCompactHeightfield(Ptr);
	}
}

void FRecastContourSetDeleter::operator()(rcContourSet* Ptr) const
{
	if (Ptr)
	{
		rcFreeContourSet(Ptr);
	}
}

void FRecastPolyMeshDeleter::operator()(rcPolyMesh* Ptr) const
{
	if (Ptr)
	{
		rcFreePolyMesh(Ptr);
	}
}

void FRecastPolyMeshDetailDeleter::operator()(rcPolyMeshDetail* Ptr) const
{
	if (Ptr)
	{
		rcFreePolyMeshDetail(Ptr);
	}
}

void FRecastNavMeshGenerator::ClearDebugBuildData()
{
	DebugPolyMeshDetail.reset();
	DebugPolyMesh.reset();
	DebugContourSet.reset();
	DebugCompactHeightfield.reset();
	DebugSolid.reset();
}

void FRecastNavMeshGenerator::CancelBuild()
{
	BuiltNavMesh.reset();
	ClearDebugBuildData();
}

void FRecastNavMeshGenerator::SetBuildBounds(const FBox& InBounds)
{
	BuildBounds = InBounds;
	bUseBuildBounds = true;
}

void FRecastNavMeshGenerator::ClearBuildBounds()
{
	BuildBounds = { FVector::ZeroVector, FVector::ZeroVector };
	bUseBuildBounds = false;
}

bool FRecastNavMeshGenerator::RebuildAll()
{
	ClearDebugBuildData();

	if (!NavigationOctree)
	{
		return false;
	}

	if (Config.cs <= 0.0f || Config.ch <= 0.0f)
	{
		return false;
	}

	// 1. 옥트리에서 빌드 영역과 겹치는 요소들을 조회해 지오메트리 수집
	const FBox QueryBox = bUseBuildBounds ? BuildBounds : NavigationOctree->GetRootBounds();
	TArray<INavRelevantInterface*> RelevantElements;
	NavigationOctree->FindElementsWithBoundsTest(QueryBox, RelevantElements);

	if (RelevantElements.IsEmpty())
	{
		return false;
	}

	FRecastGeometryExport GeomExport;
	for (INavRelevantInterface* Element : RelevantElements)
	{
		if (!Element || !Element->IsNavigationRelevant())
		{
			continue;
		}

		if (Element->SupportsGatheringGeometrySlices())
		{
			Element->GatherGeometrySlice(GeomExport, QueryBox);
		}
		else
		{
			Element->DoCustomNavigableGeometryExport(GeomExport);
		}
	}

	GeomExport.ConvertVertexBufferToRecast();

	const int32 NumVerts = static_cast<int32>(GeomExport.VertexBuffer.Num()) / 3;
	const int32 NumTris = static_cast<int32>(GeomExport.IndexBuffer.Num()) / 3;
	if (NumVerts <= 0 || NumTris <= 0)
	{
		return false;
	}

	const float* Verts = GeomExport.VertexBuffer.GetData();
	const int* Tris = GeomExport.IndexBuffer.GetData();

	// 2. rcConfig 준비 (월드 단위 에이전트 규격 → 복셀 정수 단위 환산)
	rcConfig Cfg = static_cast<const rcConfig&>(Config);
	Cfg.walkableHeight = static_cast<int>(std::ceil(Config.AgentHeight / Cfg.ch));
	Cfg.walkableClimb = static_cast<int>(std::floor(Config.AgentMaxClimb / Cfg.ch));
	Cfg.walkableRadius = static_cast<int>(std::ceil(Config.AgentRadius / Cfg.cs));
	Cfg.maxVertsPerPoly = std::clamp(Cfg.maxVertsPerPoly, 3, DT_VERTS_PER_POLYGON);

	if (bUseBuildBounds)
	{
		const FBox RecastBox = Kurisu2RecastBox(BuildBounds);
		Cfg.bmin[0] = RecastBox.Min.X;
		Cfg.bmin[1] = RecastBox.Min.Y;
		Cfg.bmin[2] = RecastBox.Min.Z;
		Cfg.bmax[0] = RecastBox.Max.X;
		Cfg.bmax[1] = RecastBox.Max.Y;
		Cfg.bmax[2] = RecastBox.Max.Z;
	}
	else
	{
		rcCalcBounds(Verts, NumVerts, Cfg.bmin, Cfg.bmax);
	}

	rcCalcGridSize(Cfg.bmin, Cfg.bmax, Cfg.cs, &Cfg.width, &Cfg.height);
	if (Cfg.width <= 0 || Cfg.height <= 0)
	{
		return false;
	}

	// 3. Heightfield 생성 및 삼각형 래스터화 (Solid Span)
	rcContext Ctx(false);
	FHeightfieldPtr Solid(rcAllocHeightfield());
	if (!Solid)
	{
		return false;
	}

	if (!rcCreateHeightfield(&Ctx, *Solid, Cfg.width, Cfg.height, Cfg.bmin, Cfg.bmax, Cfg.cs, Cfg.ch))
	{
		return false;
	}

	TArray<unsigned char> TriAreas;
	TriAreas.Init(RC_NULL_AREA, static_cast<uint32>(NumTris));

	rcMarkWalkableTriangles(&Ctx, Cfg.walkableSlopeAngle, Verts, NumVerts, Tris, NumTris, TriAreas.GetData());
	if (!rcRasterizeTriangles(&Ctx, Verts, NumVerts, Tris, TriAreas.GetData(), NumTris, *Solid, Cfg.walkableClimb))
	{
		return false;
	}

	// 4. 보행 불가 스팬 필터링
	if (Config.bPerformVoxelFiltering)
	{
		rcFilterLowHangingWalkableObstacles(&Ctx, Cfg.walkableClimb, *Solid);
		rcFilterLedgeSpans(&Ctx, Cfg.walkableHeight, Cfg.walkableClimb, *Solid);
		rcFilterWalkableLowHeightSpans(&Ctx, Cfg.walkableHeight, *Solid);
	}

	// 5. CompactHeightfield 생성 (Open Span + 4방향 이웃 연결) 및 반지름 침식
	FCompactHeightfieldPtr Chf(rcAllocCompactHeightfield());
	if (!Chf)
	{
		return false;
	}

	if (!rcBuildCompactHeightfield(&Ctx, Cfg.walkableHeight, Cfg.walkableClimb, *Solid, *Chf))
	{
		if (bKeepIntermediateBuildData)
		{
			DebugSolid = std::move(Solid);
		}
		return false;
	}

	if (bKeepIntermediateBuildData)
	{
		DebugSolid = std::move(Solid);
	}
	else
	{
		Solid.reset();
	}

	if (!rcErodeWalkableArea(&Ctx, Cfg.walkableRadius, *Chf))
	{
		if (bKeepIntermediateBuildData)
		{
			DebugCompactHeightfield = std::move(Chf);
		}
		return false;
	}

	// 6. 거리장 계산 및 Watershed 영역 분할
	if (!rcBuildDistanceField(&Ctx, *Chf))
	{
		if (bKeepIntermediateBuildData)
		{
			DebugCompactHeightfield = std::move(Chf);
		}
		return false;
	}

	if (!rcBuildRegions(&Ctx, *Chf, 0, Cfg.minRegionArea, Cfg.mergeRegionArea))
	{
		if (bKeepIntermediateBuildData)
		{
			DebugCompactHeightfield = std::move(Chf);
		}
		return false;
	}

	// 7. 외곽선(Contour), 볼록 다각형 메시(PolyMesh), 상세 높이 메시(PolyMeshDetail) 생성
	FContourSetPtr Cset(rcAllocContourSet());
	if (!Cset)
	{
		if (bKeepIntermediateBuildData)
		{
			DebugCompactHeightfield = std::move(Chf);
		}
		return false;
	}

	if (!rcBuildContours(&Ctx, *Chf, Cfg.maxSimplificationError, Cfg.maxEdgeLen, *Cset))
	{
		if (bKeepIntermediateBuildData)
		{
			DebugCompactHeightfield = std::move(Chf);
		}
		return false;
	}

	FPolyMeshPtr Pmesh(rcAllocPolyMesh());
	if (!Pmesh)
	{
		if (bKeepIntermediateBuildData)
		{
			DebugCompactHeightfield = std::move(Chf);
			DebugContourSet = std::move(Cset);
		}
		return false;
	}

	if (!rcBuildPolyMesh(&Ctx, *Cset, Cfg.maxVertsPerPoly, *Pmesh))
	{
		if (bKeepIntermediateBuildData)
		{
			DebugCompactHeightfield = std::move(Chf);
			DebugContourSet = std::move(Cset);
		}
		return false;
	}

	if (Pmesh->npolys <= 0)
	{
		if (bKeepIntermediateBuildData)
		{
			DebugCompactHeightfield = std::move(Chf);
			DebugContourSet = std::move(Cset);
			DebugPolyMesh = std::move(Pmesh);
		}
		return false;
	}

	FPolyMeshDetailPtr Dmesh;
	if (Config.bGenerateDetailedMesh)
	{
		Dmesh.reset(rcAllocPolyMeshDetail());
		if (!Dmesh)
		{
			if (bKeepIntermediateBuildData)
			{
				DebugCompactHeightfield = std::move(Chf);
				DebugContourSet = std::move(Cset);
				DebugPolyMesh = std::move(Pmesh);
			}
			return false;
		}

		if (!rcBuildPolyMeshDetail(&Ctx, *Pmesh, *Chf, Cfg.detailSampleDist, Cfg.detailSampleMaxError, *Dmesh))
		{
			if (bKeepIntermediateBuildData)
			{
				DebugCompactHeightfield = std::move(Chf);
				DebugContourSet = std::move(Cset);
				DebugPolyMesh = std::move(Pmesh);
			}
			return false;
		}
	}

	// 8. 폴리곤 플래그 설정 (0이면 Detour 기본 필터에서 모두 차단됨)
	for (int i = 0; i < Pmesh->npolys; ++i)
	{
		if (Pmesh->areas[i] == RC_WALKABLE_AREA)
		{
			Pmesh->flags[i] = 1;
		}
	}

	// 9. Detour 런타임 바이너리 패키징 및 dtNavMesh 초기화
	dtNavMeshCreateParams Params{};
	Params.verts = Pmesh->verts;
	Params.vertCount = Pmesh->nverts;
	Params.polys = Pmesh->polys;
	Params.polyAreas = Pmesh->areas;
	Params.polyFlags = Pmesh->flags;
	Params.polyCount = Pmesh->npolys;
	Params.nvp = Pmesh->nvp;

	if (Dmesh)
	{
		Params.detailMeshes = Dmesh->meshes;
		Params.detailVerts = Dmesh->verts;
		Params.detailVertsCount = Dmesh->nverts;
		Params.detailTris = Dmesh->tris;
		Params.detailTriCount = Dmesh->ntris;
	}

	Params.walkableHeight = Config.AgentHeight;
	Params.walkableRadius = Config.AgentRadius;
	Params.walkableClimb = Config.AgentMaxClimb;
	rcVcopy(Params.bmin, Pmesh->bmin);
	rcVcopy(Params.bmax, Pmesh->bmax);
	Params.cs = Pmesh->cs;
	Params.ch = Pmesh->ch;
	Params.buildBvTree = Config.bGenerateBVTree;

	if (bKeepIntermediateBuildData)
	{
		DebugCompactHeightfield = std::move(Chf);
		DebugContourSet = std::move(Cset);
		DebugPolyMesh = std::move(Pmesh);
		DebugPolyMeshDetail = std::move(Dmesh);
	}

	unsigned char* NavData = nullptr;
	int NavDataSize = 0;
	if (!dtCreateNavMeshData(&Params, &NavData, &NavDataSize))
	{
		return false;
	}

	FDetourNavMeshPtr NewNavMesh(dtAllocNavMesh());
	if (!NewNavMesh)
	{
		dtFree(NavData);
		return false;
	}

	const dtStatus Status = NewNavMesh->init(NavData, NavDataSize, DT_TILE_FREE_DATA);
	if (dtStatusFailed(Status))
	{
		dtFree(NavData);
		return false;
	}

	BuiltNavMesh = std::move(NewNavMesh);
	return true;
}
