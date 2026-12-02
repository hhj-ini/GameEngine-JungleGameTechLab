#pragma once

#include "NavigationTypes.h"
#include "NavDataGenerator.h"
#include "RecastIncludes.h"
#include "Math/EngineMath.h"
#include "Math/Box.h"

#include "Core/HAL/UnrealMemory.h"

#include <memory>

class FNavigationOctree;
class dtNavMesh;

#define MAX_VERTS_PER_POLY	6

struct FRecastBuildConfig : public rcConfig
{
	bool bPerformVoxelFiltering;
	bool bGenerateDetailedMesh;
	bool bGenerateBVTree;
	bool bMarkLowHeightAreas;
	bool bUseExtraTopCellWhenMarkingAreas;
	bool bFilterLowSpanSequences;
	bool bFilterLowSpanFromTileCache;
	bool bGenerateLinks;
	bool bMinimizeLinkPoolSize;

	int32 TileCachePartitionType;
	int32 TileCacheChunkSize;

	int32 MaxPolysPerTile;

	float AgentHeight;
	float AgentMaxClimb;
	float AgentRadius;
	int32 AgentIndex;

	float AverageLayersPerTile;

	bool bIsTileSetupConfigCompleted;
	float LinkSpillDistance;

	FRecastBuildConfig()
	{
		Reset();
	}

	void Reset()
	{
		FMemory::Memzero(static_cast<rcConfig*>(this), sizeof(rcConfig));

		// 미터(m) 단위 기본 빌드 파라미터
		cs = 0.25f;
		ch = 0.1f;
		tileSize = 128;
		walkableSlopeAngle = 45.0f;
		maxEdgeLen = static_cast<int>(12.0f / cs);
		maxSimplificationError = 1.3f;
		minRegionArea = 8 * 8;
		mergeRegionArea = 20 * 20;
		maxVertsPerPoly = MAX_VERTS_PER_POLY;
		detailSampleDist = cs * 6.0f;
		detailSampleMaxError = ch * 1.0f;

		AgentRadius = 0.4f;
		AgentHeight = 1.8f;
		AgentMaxClimb = 0.45f;

		bPerformVoxelFiltering = true;
		bGenerateDetailedMesh = true;
		bGenerateBVTree = true;
		bMarkLowHeightAreas = false;
		bUseExtraTopCellWhenMarkingAreas = true;
		bFilterLowSpanSequences = false;
		bFilterLowSpanFromTileCache = false;
		bGenerateLinks = false;
		bMinimizeLinkPoolSize = true;
		TileCachePartitionType = 0;
		TileCacheChunkSize = 0;
		MaxPolysPerTile = -1;
		AgentIndex = 0;
		AverageLayersPerTile = 3.0f;
		bIsTileSetupConfigCompleted = false;
		LinkSpillDistance = 0.0f;
	}
};

struct FDetourNavMeshDeleter
{
	void operator()(dtNavMesh* Mesh) const;
};

struct FRecastHeightfieldDeleter { void operator()(rcHeightfield* Ptr) const; };
struct FRecastCompactHeightfieldDeleter { void operator()(rcCompactHeightfield* Ptr) const; };
struct FRecastContourSetDeleter { void operator()(rcContourSet* Ptr) const; };
struct FRecastPolyMeshDeleter { void operator()(rcPolyMesh* Ptr) const; };
struct FRecastPolyMeshDetailDeleter { void operator()(rcPolyMeshDetail* Ptr) const; };

using FDetourNavMeshPtr = std::unique_ptr<dtNavMesh, FDetourNavMeshDeleter>;
using FHeightfieldPtr = std::unique_ptr<rcHeightfield, FRecastHeightfieldDeleter>;
using FCompactHeightfieldPtr = std::unique_ptr<rcCompactHeightfield, FRecastCompactHeightfieldDeleter>;
using FContourSetPtr = std::unique_ptr<rcContourSet, FRecastContourSetDeleter>;
using FPolyMeshPtr = std::unique_ptr<rcPolyMesh, FRecastPolyMeshDeleter>;
using FPolyMeshDetailPtr = std::unique_ptr<rcPolyMeshDetail, FRecastPolyMeshDetailDeleter>;

class FRecastNavMeshGenerator : public FNavDataGenerator
{
public:
	void SetConfig(const FRecastBuildConfig& InConfig) { Config = InConfig; }
	const FRecastBuildConfig& GetConfig() const { return Config; }

	void SetOctree(FNavigationOctree* InOctree) { NavigationOctree = InOctree; }
	void SetBuildBounds(const FBox& InBounds);
	void ClearBuildBounds();

	dtNavMesh* GetNavMesh() const { return BuiltNavMesh.get(); }
	FDetourNavMeshPtr ReleaseNavMesh() { return std::move(BuiltNavMesh); }

	void SetKeepIntermediateBuildData(bool bKeep) { bKeepIntermediateBuildData = bKeep; }
	bool ShouldKeepIntermediateBuildData() const { return bKeepIntermediateBuildData; }
	void ClearDebugBuildData();

	const rcHeightfield* GetDebugHeightfield() const { return DebugSolid.get(); }
	const rcCompactHeightfield* GetDebugCompactHeightfield() const { return DebugCompactHeightfield.get(); }
	const rcContourSet* GetDebugContourSet() const { return DebugContourSet.get(); }
	const rcPolyMesh* GetDebugPolyMesh() const { return DebugPolyMesh.get(); }
	const rcPolyMeshDetail* GetDebugPolyMeshDetail() const { return DebugPolyMeshDetail.get(); }

	virtual bool RebuildAll() override;
	virtual void CancelBuild() override;

protected:
	FRecastBuildConfig Config;

	FBox BuildBounds{ FVector::ZeroVector, FVector::ZeroVector };

	bool bUseBuildBounds = false;
	bool bKeepIntermediateBuildData = true;

	FNavigationOctree* NavigationOctree = nullptr;

	FDetourNavMeshPtr BuiltNavMesh;

	FHeightfieldPtr DebugSolid;
	FCompactHeightfieldPtr DebugCompactHeightfield;
	FContourSetPtr DebugContourSet;
	FPolyMeshPtr DebugPolyMesh;
	FPolyMeshDetailPtr DebugPolyMeshDetail;
};