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
#include "Components/ActorComponent.h"

#include <unordered_set>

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

FLevelResourceSnapshot LevelResourceStats::Gather()
{
	FLevelResourceSnapshot S;
	S.SharedBuffers = FLandscapeSharedBuffers::GetLiveCount();
	S.LandscapeProxies = FLandscapeComponentSceneProxy::GetLiveCount();
	if (physx::PxPhysics* Physics = FPhysicsCore::Get().GetPhysics())
	{
		S.PxHeightFields = static_cast<int32>(Physics->getNbHeightFields());
		S.PxTriangleMeshes = static_cast<int32>(Physics->getNbTriangleMeshes());
		S.PxScenes = static_cast<int32>(Physics->getNbScenes());
	}
	S.DetourNavMeshes = FPImplRecastNavMesh::GetLiveDetourCount();
	S.LiveObjects = GUObjectArray.Num();
	return S;
}

void LevelResourceStats::LogSnapshot(const FString& Tag, const FLevelResourceSnapshot& S)
{
	KRS_LOG(Info, "[LevelStats:{}] Global SharedBuffers={} LandscapeProxies={} PxHeightFields={} PxTriMeshes={} PxScenes={} DetourNavMeshes={} Objects={}",
		Tag, S.SharedBuffers, S.LandscapeProxies, S.PxHeightFields, S.PxTriangleMeshes, S.PxScenes, S.DetourNavMeshes, S.LiveObjects);
}

void LevelResourceStats::LogDiff(const FString& Tag, const FLevelResourceSnapshot& E, const FLevelResourceSnapshot& A)
{
	auto Check = [&Tag](const char* Name, int32 Expected, int32 Actual)
		{
			if (Expected != Actual)
				KRS_LOG(Error, "[RoundTrip:{}] {} expected {} got {} ({:+})", Tag, Name, Expected, Actual, Actual - Expected);
		};
	Check("SharedBuffers", E.SharedBuffers, A.SharedBuffers);
	Check("LandscapeProxies", E.LandscapeProxies, A.LandscapeProxies);
	Check("PxHeightFields", E.PxHeightFields, A.PxHeightFields);
	Check("PxTriangleMeshes", E.PxTriangleMeshes, A.PxTriangleMeshes);
	Check("PxScenes", E.PxScenes, A.PxScenes);
	Check("DetourNavMeshes", E.DetourNavMeshes, A.DetourNavMeshes);
	Check("LiveObjects", E.LiveObjects, A.LiveObjects);
}

void LevelResourceStats::Dump(UWorld* World, const char* Tag)
{
	// --- 전역 (월드가 지워져도 남아 있으면 누수) ---
	LogSnapshot(Tag, Gather());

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

int32 LevelResourceStats::CheckOrphanComponents(const char* Tag)
{
	// 살아 있는 객체 주소 집합. 지워진 Owner를 역참조하면 그 자리에서 터지므로 주소 비교만 한다
	std::unordered_set<const UObject*> Alive;
	Alive.reserve(GUObjectArray.Num());
	for (UObject* Obj : GUObjectArray)
		Alive.insert(Obj);

	int32 Orphans = 0;
	for (UObject* Obj : GUObjectArray)
	{
		UActorComponent* Comp = Cast<UActorComponent>(Obj);
		if (!Comp) continue;

		AActor* Owner = Comp->GetOwner();
		if (Owner && !Alive.contains(Owner))
		{
			++Orphans;
			KRS_LOG(Error, "[Orphan:{}] {} ({}) Owner={} (deleted) Outer={}",
				Tag, Comp->GetName(), Comp->GetClass()->GetName(),
				static_cast<void*>(Owner), static_cast<void*>(Comp->GetOuter()));
		}
	}
	if (Orphans == 0)
		KRS_LOG(Info, "[Orphan:{}] none", Tag);
	return Orphans;
}
