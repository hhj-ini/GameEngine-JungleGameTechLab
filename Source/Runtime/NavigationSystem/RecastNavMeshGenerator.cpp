#include "EnginePCH.h"
#include "RecastNavMeshGenerator.h"
#include "NavigationOctree.h"
#include "NavRelevantInterface.h"
#include "RecastGeometryExport.h"
#include "RecastHelpers.h"
#include "Core/Async/TaskPool.h"
#include "Core/EngineLog.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr int64 MaxAllowedTiles = 16384;

	struct FTileBuildJob
	{
		int32 TileX = 0;
		int32 TileY = 0;
		rcConfig TileCfg{};
		FRecastGeometryExport Geom;

		bool bCaptureDebugData = false;
		FHeightfieldPtr DebugSolid;
		FCompactHeightfieldPtr DebugChf;
		FContourSetPtr DebugCset;
		FPolyMeshPtr DebugPmesh;
		FPolyMeshDetailPtr DebugDmesh;

		unsigned char* NavData = nullptr;
		int NavDataSize = 0;
		int PolyCount = 0;
	};

	void ExecuteTileBuild(FTileBuildJob& Job, const FRecastBuildConfig& BuildConfig)
	{
		const int32 NumVerts = static_cast<int32>(Job.Geom.VertexBuffer.Num()) / 3;
		const int32 NumTris = static_cast<int32>(Job.Geom.IndexBuffer.Num()) / 3;
		if (NumVerts <= 0 || NumTris <= 0)
		{
			Job.Geom.Reset();
			return;
		}

		const float* Verts = Job.Geom.VertexBuffer.GetData();
		const int* Tris = Job.Geom.IndexBuffer.GetData();
		const rcConfig& Cfg = Job.TileCfg;

		rcContext Ctx(false);

		// 3. Heightfield 생성 및 삼각형 래스터화 (Solid Span)
		FHeightfieldPtr Solid(rcAllocHeightfield());
		if (!Solid || !rcCreateHeightfield(&Ctx, *Solid, Cfg.width, Cfg.height, Cfg.bmin, Cfg.bmax, Cfg.cs, Cfg.ch))
		{
			Job.Geom.Reset();
			return;
		}

		TArray<unsigned char> TriAreas;
		TriAreas.Init(RC_NULL_AREA, static_cast<uint32>(NumTris));

		rcMarkWalkableTriangles(&Ctx, Cfg.walkableSlopeAngle, Verts, NumVerts, Tris, NumTris, TriAreas.GetData());
		const bool bRasterized = rcRasterizeTriangles(&Ctx, Verts, NumVerts, Tris, TriAreas.GetData(), NumTris, *Solid, Cfg.walkableClimb);

		// 래스터화 직후 원본 삼각형 버퍼 해제 (메모리 절감)
		Job.Geom.Reset();
		TriAreas.Reset();

		if (!bRasterized)
		{
			return;
		}

		// 4. 보행 불가 스팬 필터링
		if (BuildConfig.bPerformVoxelFiltering)
		{
			rcFilterLowHangingWalkableObstacles(&Ctx, Cfg.walkableClimb, *Solid);
			rcFilterLedgeSpans(&Ctx, Cfg.walkableHeight, Cfg.walkableClimb, *Solid);
			rcFilterWalkableLowHeightSpans(&Ctx, Cfg.walkableHeight, *Solid);
		}

		// 5. CompactHeightfield 생성 및 에이전트 반지름 침식
		FCompactHeightfieldPtr Chf(rcAllocCompactHeightfield());
		if (!Chf || !rcBuildCompactHeightfield(&Ctx, Cfg.walkableHeight, Cfg.walkableClimb, *Solid, *Chf))
		{
			if (Job.bCaptureDebugData) Job.DebugSolid = std::move(Solid);
			return;
		}

		if (Job.bCaptureDebugData)
		{
			Job.DebugSolid = std::move(Solid);
		}
		else
		{
			Solid.reset();
		}

		if (!rcErodeWalkableArea(&Ctx, Cfg.walkableRadius, *Chf))
		{
			if (Job.bCaptureDebugData) Job.DebugChf = std::move(Chf);
			return;
		}

		// 6. 거리장 계산 및 Watershed 영역 분할 (타일 경계 borderSize 전달 필수)
		if (!rcBuildDistanceField(&Ctx, *Chf))
		{
			if (Job.bCaptureDebugData) Job.DebugChf = std::move(Chf);
			return;
		}

		if (!rcBuildRegions(&Ctx, *Chf, Cfg.borderSize, Cfg.minRegionArea, Cfg.mergeRegionArea))
		{
			if (Job.bCaptureDebugData) Job.DebugChf = std::move(Chf);
			return;
		}

		// 7. 외곽선(Contour), 볼록 다각형 메시(PolyMesh), 상세 높이 메시(PolyMeshDetail) 생성
		FContourSetPtr Cset(rcAllocContourSet());
		if (!Cset || !rcBuildContours(&Ctx, *Chf, Cfg.maxSimplificationError, Cfg.maxEdgeLen, *Cset))
		{
			if (Job.bCaptureDebugData) Job.DebugChf = std::move(Chf);
			return;
		}

		FPolyMeshPtr Pmesh(rcAllocPolyMesh());
		if (!Pmesh || !rcBuildPolyMesh(&Ctx, *Cset, Cfg.maxVertsPerPoly, *Pmesh))
		{
			if (Job.bCaptureDebugData)
			{
				Job.DebugChf = std::move(Chf);
				Job.DebugCset = std::move(Cset);
			}
			return;
		}

		if (Pmesh->npolys <= 0)
		{
			if (Job.bCaptureDebugData)
			{
				Job.DebugChf = std::move(Chf);
				Job.DebugCset = std::move(Cset);
				Job.DebugPmesh = std::move(Pmesh);
			}
			return;
		}

		FPolyMeshDetailPtr Dmesh;
		if (BuildConfig.bGenerateDetailedMesh)
		{
			Dmesh.reset(rcAllocPolyMeshDetail());
			if (!Dmesh || !rcBuildPolyMeshDetail(&Ctx, *Pmesh, *Chf, Cfg.detailSampleDist, Cfg.detailSampleMaxError, *Dmesh))
			{
				if (Job.bCaptureDebugData)
				{
					Job.DebugChf = std::move(Chf);
					Job.DebugCset = std::move(Cset);
					Job.DebugPmesh = std::move(Pmesh);
				}
				return;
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

		// 9. 타일 Detour 바이너리 패키징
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

		Params.walkableHeight = BuildConfig.AgentHeight;
		Params.walkableRadius = BuildConfig.AgentRadius;
		Params.walkableClimb = BuildConfig.AgentMaxClimb;
		Params.tileX = Job.TileX;
		Params.tileY = Job.TileY;
		Params.tileLayer = 0;
		rcVcopy(Params.bmin, Pmesh->bmin);
		rcVcopy(Params.bmax, Pmesh->bmax);
		Params.cs = Cfg.cs;
		Params.ch = Cfg.ch;
		Params.buildBvTree = BuildConfig.bGenerateBVTree;

		unsigned char* TileData = nullptr;
		int TileDataSize = 0;
		if (dtCreateNavMeshData(&Params, &TileData, &TileDataSize))
		{
			Job.NavData = TileData;
			Job.NavDataSize = TileDataSize;
			Job.PolyCount = Pmesh->npolys;
		}

		if (Job.bCaptureDebugData)
		{
			Job.DebugChf = std::move(Chf);
			Job.DebugCset = std::move(Cset);
			Job.DebugPmesh = std::move(Pmesh);
			Job.DebugDmesh = std::move(Dmesh);
		}
	}
}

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
	BuiltNavMesh.reset();
	ClearDebugBuildData();

	if (!NavigationOctree)
	{
		return false;
	}

	if (Config.cs <= 0.0f || Config.ch <= 0.0f)
	{
		return false;
	}

	// 1. 전체 빌드 영역 결정
	FBox TotalKurisuBounds = BuildBounds;
	if (!bUseBuildBounds)
	{
		bool bHasAnyBounds = false;
		NavigationOctree->FindElementsWithBoundsTest(
			NavigationOctree->GetRootBounds(),
			[&](const FNavigationOctreeElement& Elem)
			{
				if (!bHasAnyBounds)
				{
					TotalKurisuBounds = Elem.Bounds;
					bHasAnyBounds = true;
				}
				else
				{
					TotalKurisuBounds.Expand(Elem.Bounds);
				}
			});

		if (!bHasAnyBounds)
		{
			return false;
		}
	}

	// 2. 공통 rcConfig 준비 (월드 단위 -> 복셀 정수 단위)
	rcConfig BaseCfg = static_cast<const rcConfig&>(Config);
	BaseCfg.tileSize = std::max(BaseCfg.tileSize, 16);
	BaseCfg.walkableHeight = static_cast<int>(std::ceil(Config.AgentHeight / BaseCfg.ch));
	BaseCfg.walkableClimb = static_cast<int>(std::floor(Config.AgentMaxClimb / BaseCfg.ch));
	BaseCfg.walkableRadius = static_cast<int>(std::ceil(Config.AgentRadius / BaseCfg.cs));
	BaseCfg.maxVertsPerPoly = std::clamp(BaseCfg.maxVertsPerPoly, 3, DT_VERTS_PER_POLYGON);
	BaseCfg.borderSize = BaseCfg.walkableRadius + 3;
	BaseCfg.width = BaseCfg.tileSize + BaseCfg.borderSize * 2;
	BaseCfg.height = BaseCfg.tileSize + BaseCfg.borderSize * 2;

	const FBox TotalRecastBox = Kurisu2RecastBox(TotalKurisuBounds);
	const float TotalBMin[3] = { TotalRecastBox.Min.X, TotalRecastBox.Min.Y, TotalRecastBox.Min.Z };
	const float TotalBMax[3] = { TotalRecastBox.Max.X, TotalRecastBox.Max.Y, TotalRecastBox.Max.Z };

	int GridWidth = 0;
	int GridHeight = 0;
	rcCalcGridSize(TotalBMin, TotalBMax, BaseCfg.cs, &GridWidth, &GridHeight);
	if (GridWidth <= 0 || GridHeight <= 0)
	{
		return false;
	}

	const int32 TileSizeVoxels = BaseCfg.tileSize;
	const int32 TileCountX = (GridWidth + TileSizeVoxels - 1) / TileSizeVoxels;
	const int32 TileCountY = (GridHeight + TileSizeVoxels - 1) / TileSizeVoxels;
	const int64 TotalTileCount = static_cast<int64>(TileCountX) * static_cast<int64>(TileCountY);

	if (TotalTileCount <= 0 || TotalTileCount > MaxAllowedTiles)
	{
		KRS_LOG(Warning,
			"[Navigation] Tiled build aborted: {}x{} ({} tiles) exceeds max limit {} (CellSize={}, TileSize={}).",
			TileCountX, TileCountY, TotalTileCount, MaxAllowedTiles, BaseCfg.cs, TileSizeVoxels);
		return false;
	}

	// 3. 멀티 타일 Detour NavMesh 초기화 (tileBits + polyBits = 22)
	int TileBits = static_cast<int>(dtIlog2(dtNextPow2(static_cast<unsigned int>(TotalTileCount))));
	TileBits = std::clamp(TileBits, 1, 14);
	const int PolyBits = 22 - TileBits;
	const int MaxTiles = 1 << TileBits;
	const int MaxPolys = 1 << PolyBits;

	const float TileWorldSize = TileSizeVoxels * BaseCfg.cs;
	const float BorderWorldSize = BaseCfg.borderSize * BaseCfg.cs;

	dtNavMeshParams NavParams{};
	rcVcopy(NavParams.orig, TotalBMin);
	NavParams.tileWidth = TileWorldSize;
	NavParams.tileHeight = TileWorldSize;
	NavParams.maxTiles = MaxTiles;
	NavParams.maxPolys = MaxPolys;

	FDetourNavMeshPtr NewNavMesh(dtAllocNavMesh());
	if (!NewNavMesh || dtStatusFailed(NewNavMesh->init(&NavParams)))
	{
		return false;
	}

	// 4. 메인 스레드에서 타일별 지오메트리 수집 (UObject/Octree 안전 접근 + Terrain LOD0 슬라이싱)
	TArray<FTileBuildJob> Jobs;
	Jobs.Reserve(static_cast<int32>(TotalTileCount));

	const int32 DebugTileX = TileCountX / 2;
	const int32 DebugTileY = TileCountY / 2;
	int32 DebugJobIndex = -1;

	TArray<INavRelevantInterface*> RelevantElements;
	for (int32 ty = 0; ty < TileCountY; ++ty)
	{
		for (int32 tx = 0; tx < TileCountX; ++tx)
		{
			rcConfig TileCfg = BaseCfg;
			TileCfg.bmin[0] = TotalBMin[0] + tx * TileWorldSize - BorderWorldSize;
			TileCfg.bmin[1] = TotalBMin[1];
			TileCfg.bmin[2] = TotalBMin[2] + ty * TileWorldSize - BorderWorldSize;
			TileCfg.bmax[0] = TotalBMin[0] + (tx + 1) * TileWorldSize + BorderWorldSize;
			TileCfg.bmax[1] = TotalBMax[1];
			TileCfg.bmax[2] = TotalBMin[2] + (ty + 1) * TileWorldSize + BorderWorldSize;

			const FBox TileQueryBox = Recast2KurisuBox(TileCfg.bmin, TileCfg.bmax);

			RelevantElements.Reset();
			NavigationOctree->FindElementsWithBoundsTest(TileQueryBox, RelevantElements);
			if (RelevantElements.IsEmpty())
			{
				continue;
			}

			FTileBuildJob Job;
			Job.TileX = tx;
			Job.TileY = ty;
			Job.TileCfg = TileCfg;

			for (INavRelevantInterface* Element : RelevantElements)
			{
				if (!Element || !Element->IsNavigationRelevant())
				{
					continue;
				}

				if (Element->SupportsGatheringGeometrySlices())
				{
					Element->GatherGeometrySlice(Job.Geom, TileQueryBox);
				}
				else
				{
					Element->DoCustomNavigableGeometryExport(Job.Geom);
				}
			}

			if (Job.Geom.VertexBuffer.IsEmpty() || Job.Geom.IndexBuffer.IsEmpty())
			{
				continue;
			}

			Job.Geom.ConvertVertexBufferToRecast();

			const int32 JobIdx = static_cast<int32>(Jobs.Num());
			if (bKeepIntermediateBuildData && tx == DebugTileX && ty == DebugTileY)
			{
				Job.bCaptureDebugData = true;
				DebugJobIndex = JobIdx;
			}

			Jobs.Add(std::move(Job));
		}
	}

	if (Jobs.IsEmpty())
	{
		return false;
	}

	if (bKeepIntermediateBuildData && DebugJobIndex < 0)
	{
		DebugJobIndex = static_cast<int32>(Jobs.Num()) / 2;
		Jobs[DebugJobIndex].bCaptureDebugData = true;
	}

	// 5. 순수 Recast/Detour 타일 빌드 병렬 실행 (UObject 무접근)
	const uint32 JobCount = static_cast<uint32>(Jobs.Num());
	FTaskPool::Get().ParallelFor(JobCount, JobCount, [&](uint32 Begin, uint32 End, uint32 /*Chunk*/)
	{
		for (uint32 i = Begin; i < End; ++i)
		{
			ExecuteTileBuild(Jobs[static_cast<int32>(i)], Config);
		}
	});

	// 6. 메인 스레드에서 완성된 타일을 dtNavMesh에 등록
	int32 BuiltTiles = 0;
	int32 TotalPolys = 0;

	for (int32 i = 0; i < Jobs.Num(); ++i)
	{
		FTileBuildJob& Job = Jobs[i];
		if (Job.NavData)
		{
			const dtStatus AddStatus = NewNavMesh->addTile(Job.NavData, Job.NavDataSize, DT_TILE_FREE_DATA, 0, nullptr);
			if (dtStatusFailed(AddStatus))
			{
				dtFree(Job.NavData);
			}
			else
			{
				++BuiltTiles;
				TotalPolys += Job.PolyCount;
			}
			Job.NavData = nullptr;
		}
	}

	if (DebugJobIndex >= 0 && DebugJobIndex < Jobs.Num())
	{
		FTileBuildJob& DebugJob = Jobs[DebugJobIndex];
		DebugSolid = std::move(DebugJob.DebugSolid);
		DebugCompactHeightfield = std::move(DebugJob.DebugChf);
		DebugContourSet = std::move(DebugJob.DebugCset);
		DebugPolyMesh = std::move(DebugJob.DebugPmesh);
		DebugPolyMeshDetail = std::move(DebugJob.DebugDmesh);
	}

	KRS_LOG(Info, "[Navigation] Tiled NavMesh built: {}/{} tiles ({}x{} grid, TileSize={}), {} polys",
		BuiltTiles, Jobs.Num(), TileCountX, TileCountY, TileSizeVoxels, TotalPolys);

	if (BuiltTiles <= 0)
	{
		return false;
	}

	BuiltNavMesh = std::move(NewNavMesh);
	return true;
}
