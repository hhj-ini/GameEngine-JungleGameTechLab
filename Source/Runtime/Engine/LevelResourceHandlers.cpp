#include "EnginePCH.h"
#include "LevelResourceHandlers.h"
#include "LevelLifecycle.h"
#include "World.h"
#include "Level.h"
#include "Landscape/LandscapeActor.h"

#include "NavigationSystem/NavigationSystem.h"
#include "NavigationSystem/NavigationData.h"
#include "NavigationSystem/RecastNavMesh.h"

namespace
{
	template <typename T, typename FFunc>
	void ForEachActorOfClass(UWorld* World, FFunc&& Func)
	{
		for (ULevel* Level : World->GetLevels())
		{
			if (!Level) continue;
			for (AActor* Actor : Level->GetActors())
				if (T* Typed = Cast<T>(Actor))
					Func(Typed);
		}
	}

	class FLandscapeLevelHandler final : public ILevelResourceHandler
	{
	public:
		void OnLevelLoad(UWorld* World) override
		{
			int32 Count = 0;
			ForEachActorOfClass<ALandscapeActor>(World, [&Count](ALandscapeActor* Landscape)
				{
					if (!Landscape->GetSharedBuffers())
						Landscape->BuildLandscape();
					++Count;
				});
			// 지형 없는 던전이면 0. 그래도 정상
			KRS_LOG(Info, "[LevelLifecycle] Landscape load: {} actor(s)", Count);
		}

		void OnLevelUnload(UWorld* World) override
		{
			// 액터 delete를 기다리지 않고 해제
			int32 Count = 0;
			ForEachActorOfClass<ALandscapeActor>(World, [&Count](ALandscapeActor* Landscape)
				{
					Landscape->ReleaseLandscape();
					++Count;
				});
			KRS_LOG(Info, "[LevelLifecycle] Landscape unload: {} actor(s) released", Count);
		}
	};

	FLandscapeLevelHandler GLandscapeLevelHandler;

	class FNavMeshLevelHandler final : public ILevelResourceHandler
	{
	public:
		void OnLevelLoad(UWorld* World) override
		{
			UNavigationSystemV1* NavSys = World->GetNavigationSystem();
			if (!NavSys) return;

			FBox Bounds;
			if (!NavSys->GatherNavBounds(Bounds))
			{
				KRS_LOG(Info, "[LevelLifecycle] NavMesh: no NavMeshBoundsVolume, skip");
				return;
			}

			// NavMesh 데이터는 씬에 저장되지도 PIE 복제에 따라가지도 않는다.
			// 새 레벨의 지오메트리(지형 + 스태틱 메시)로 다시 굽는다
			NavSys->Build();

			ARecastNavMesh* Recast = NavSys->GetMainRecastNavMesh();
			KRS_LOG(Info, "[LevelLifecycle] NavMesh built (generation {})",
				Recast ? Recast->GetBuildGeneration() : 0);
		}

		void OnLevelUnload(UWorld* World) override
		{
			UNavigationSystemV1* NavSys = World->GetNavigationSystem();
			if (!NavSys) return;

			// dtNavMesh, 생성기, 디버그 렌더러를 놓는다. 등록 해제 중 NavDataSet이 바뀌므로 복사본을 돈다
			const TArray<ANavigationData*> NavDatas = NavSys->GetNavDataSet();
			for (ANavigationData* NavData : NavDatas)
				if (NavData)
					NavData->UnregisterAndCleanUp();

			// 옥트리는 지형·메시 컴포넌트 포인터를 쥐고 있으므로 그 컴포넌트들이 지워지기 전에 비운다
			NavSys->CleanUp();
			KRS_LOG(Info, "[LevelLifecycle] NavMesh unload: {} nav data cleaned", NavDatas.Num());
		}
	};

	FNavMeshLevelHandler GNavMeshLevelHandler;
}

void LevelResourceHandlers::RegisterDefaults()
{
	FLevelLifecycle::RegisterHandler(&GLandscapeLevelHandler);
	FLevelLifecycle::RegisterHandler(&GNavMeshLevelHandler);
}
