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

#include "Core/Misc/Paths.h"

#include <filesystem>
#include <unordered_map>
#include <unordered_set>

namespace
{
	// 레벨 방문 기록. 레벨 이름별 직전 스냅샷과 방문 횟수
	std::unordered_map<FString, FLevelResourceSnapshot> LastSnapshotByLevel;
	std::unordered_map<FString, int32> VisitCountByLevel;
	FLevelVisitInfo LastVisit;
	int32 TotalLoads = 0;

	// 클래스별 살아 있는 UObject 수. UObjects가 늘 때 어떤 클래스가 새는지 찾는다
	using FClassHistogram = std::unordered_map<FString, int32>;
	std::unordered_map<FString, FClassHistogram> LastHistogramByLevel;

	FClassHistogram CountObjectsByClass()
	{
		FClassHistogram Counts;
		for (UObject* Obj : GUObjectArray)
			if (Obj && Obj->GetClass())
				++Counts[Obj->GetClass()->Name];   // UClass::GetName()은 UObject 이름(None)이라 UStruct::Name을 쓴다
		return Counts;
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

FWorldResourceSnapshot LevelResourceStats::GatherWorld(UWorld* World)
{
	FWorldResourceSnapshot S;
	if (!World) return S;

	for (ULevel* Level : World->GetLevels())
	{
		if (!Level) continue;
		for (AActor* Actor : Level->GetActors())
		{
			if (ALandscapeActor* Landscape = Cast<ALandscapeActor>(Actor))
			{
				++S.LandscapeActors;
				if (Landscape->GetSharedBuffers()) ++S.LandscapeWithBuffers;
			}
		}
	}

	if (FPhysScene* PhysScene = World->GetPhysicsScene())
	{
		if (physx::PxScene* PxScene = PhysScene->GetPxScene())
		{
			S.PxActors = static_cast<int32>(PxScene->getNbActors(
				physx::PxActorTypeFlag::eRIGID_STATIC | physx::PxActorTypeFlag::eRIGID_DYNAMIC));
		}
	}

	if (UNavigationSystemV1* NavSys = World->GetNavigationSystem())
	{
		S.bHasNavSys = true;
		S.NavDataCount = NavSys->GetNavDataSet().Num();

		ARecastNavMesh* Recast = NavSys->GetMainRecastNavMesh();
		const FPImplRecastNavMesh* Impl = Recast ? Recast->GetRecastNavMeshImpl() : nullptr;
		if (const dtNavMesh* Mesh = Impl ? Impl->GetRecastMesh() : nullptr)
		{
			for (int32 i = 0; i < Mesh->getMaxTiles(); ++i)
			{
				const dtMeshTile* Tile = Mesh->getTile(i);
				if (Tile && Tile->header)
				{
					++S.NavTiles;
					S.NavPolys += Tile->header->polyCount;
				}
			}
		}
	}
	return S;
}

void LevelResourceStats::RecordVisit(const FString& MapPath)
{
	FLevelVisitInfo Visit;
	Visit.Level = FPaths::ToUtf8(FPaths::FromUtf8(MapPath).stem());
	Visit.VisitCount = ++VisitCountByLevel[Visit.Level];
	Visit.TotalLoads = ++TotalLoads;
	Visit.Snapshot = Gather();

	// 같은 레벨에 다시 왔으면 직전 방문과의 차이. 누수가 있으면 왕복할 때마다 커진다
	auto It = LastSnapshotByLevel.find(Visit.Level);
	if (It != LastSnapshotByLevel.end())
		for (const FLevelResourceField& F : LevelResourceFields)
			Visit.DeltaFromPrev.*F.Member = Visit.Snapshot.*F.Member - It->second.*F.Member;

	LastSnapshotByLevel[Visit.Level] = Visit.Snapshot;

	// 같은 레벨 직전 방문 대비 늘어난 클래스를 로그로 남긴다 (UObjects 누수 추적)
	FClassHistogram Now = CountObjectsByClass();
	auto Prev = LastHistogramByLevel.find(Visit.Level);
	if (Prev != LastHistogramByLevel.end())
	{
		for (const auto& [ClassName, Count] : Now)
		{
			auto Old = Prev->second.find(ClassName);
			const int32 Delta = Count - (Old != Prev->second.end() ? Old->second : 0);
			if (Delta > 0)
				KRS_LOG(Warning, "[LeakDiff:{} visit {}] {} +{}", Visit.Level, Visit.VisitCount, ClassName, Delta);
		}
	}
	LastHistogramByLevel[Visit.Level] = std::move(Now);

	LastVisit = Visit;
}

const FLevelVisitInfo& LevelResourceStats::GetLastVisit()
{
	return LastVisit;
}

void LevelResourceStats::ResetVisits()
{
	LastSnapshotByLevel.clear();
	VisitCountByLevel.clear();
	LastHistogramByLevel.clear();
	LastVisit = FLevelVisitInfo{};
	TotalLoads = 0;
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
	const FWorldResourceSnapshot W = GatherWorld(World);
	KRS_LOG(Info, "[LevelStats:{}] World={} Landscape={} (withBuffers={}) PxActors={} NavSys={} NavData={} Tiles={} Polys={}",
		Tag, static_cast<void*>(World), W.LandscapeActors, W.LandscapeWithBuffers, W.PxActors,
		W.bHasNavSys ? "yes" : "no", W.NavDataCount, W.NavTiles, W.NavPolys);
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
				Tag, Comp->GetName(), Comp->GetClass()->Name,
				static_cast<void*>(Owner), static_cast<void*>(Comp->GetOuter()));
		}
	}
	if (Orphans == 0)
		KRS_LOG(Info, "[Orphan:{}] none", Tag);
	return Orphans;
}
