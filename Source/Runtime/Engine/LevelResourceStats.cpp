#include "EnginePCH.h"
#include "LevelResourceStats.h"

#include "World.h"
#include "Level.h"
#include "Landscape/LandscapeActor.h"
#include "Landscape/LandscapeSharedBuffers.h"
#include "Landscape/LandscapeRender.h"
#include "Physics/PhysScene.h"
#include "Physics/PhysicsCore.h"
#include "Physics/PhysXIncludes.h"
#include "NavigationSystem/NavigationSystem.h"
#include "NavigationSystem/RecastNavMesh.h"
#include "NavigationSystem/PImplRecastNavMesh.h"
#include "NavigationSystem/RecastIncludes.h"

namespace
{
	struct FNavStats
	{
		int32 NavDataCount = 0;
		int32 TileCount = 0;
		int32 PolyCount = 0;
		bool bHasNavSys = false;
	};

	FNavStats GatherNavStats(UWorld* World)
	{
		FNavStats Stats;
		UNavigationSystemV1* NavSys = World->GetNavigationSystem();
		if (!NavSys) return Stats;

		Stats.bHasNavSys = true;
		Stats.NavDataCount = NavSys->GetNavDataSet().Num();

		ARecastNavMesh* Recast = NavSys->GetMainRecastNavMesh();
		const FPImplRecastNavMesh* Impl = Recast ? Recast->GetRecastNavMeshImpl() : nullptr;
		const dtNavMesh* Mesh = Impl ? Impl->GetRecastMesh() : nullptr;
		if (!Mesh) return Stats;

		for (int32 i = 0; i < Mesh->getMaxTiles(); ++i)
		{
			const dtMeshTile* Tile = Mesh->getTile(i);
			if (Tile && Tile->header)
			{
				++Stats.TileCount;
				Stats.PolyCount += Tile->header->polyCount;
			}
		}
		return Stats;
	}
}

void LevelResourceStats::Dump(UWorld* World, const char* Tag)
{
	// --- 전역 (월드가 지워져도 남아 있으면 누수) ---
	const int32 LiveSharedBuffers = FLandscapeSharedBuffers::GetLiveCount();
	const int32 LiveLandscapeProxies = FLandscapeComponentSceneProxy::GetLiveCount();
	physx::PxPhysics* Physics = FPhysicsCore::Get().GetPhysics();
	const uint32 LiveHeightFields = Physics ? Physics->getNbHeightFields() : 0;

	KRS_LOG(Info, "[LevelStats:{}] Global  SharedBuffers={} LandscapeProxies={} PxHeightFields={}",
		Tag, LiveSharedBuffers, LiveLandscapeProxies, LiveHeightFields);

	if (!World) return;

	// --- 이 월드 ---
	int32 LandscapeActors = 0;
	int32 LandscapeWithBuffers = 0;
	for (ULevel* Level : World->GetLevels())
	{
		if (!Level) continue;
		for (AActor* Actor : Level->GetActors())
		{
			if (ALandscapeActor* Landscape = Cast<ALandscapeActor>(Actor))
			{
				++LandscapeActors;
				if (Landscape->GetSharedBuffers()) ++LandscapeWithBuffers;
			}
		}
	}

	uint32 PxActors = 0;
	if (FPhysScene* PhysScene = World->GetPhysicsScene())
	{
		if (physx::PxScene* PxScene = PhysScene->GetPxScene())
		{
			PxActors = PxScene->getNbActors(
				physx::PxActorTypeFlag::eRIGID_STATIC | physx::PxActorTypeFlag::eRIGID_DYNAMIC);
		}
	}

	const FNavStats Nav = GatherNavStats(World);

	KRS_LOG(Info, "[LevelStats:{}] World={} Landscape={} (withBuffers={}) PxActors={} NavSys={} NavData={} Tiles={} Polys={}",
		Tag, static_cast<void*>(World), LandscapeActors, LandscapeWithBuffers, PxActors,
		Nav.bHasNavSys ? "yes" : "no", Nav.NavDataCount, Nav.TileCount, Nav.PolyCount);
}
