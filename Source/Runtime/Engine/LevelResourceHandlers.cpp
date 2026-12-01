#include "EnginePCH.h"
#include "LevelResourceHandlers.h"
#include "LevelLifecycle.h"
#include "World.h"
#include "Level.h"
#include "Landscape/LandscapeActor.h"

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
}

void LevelResourceHandlers::RegisterDefaults()
{
	FLevelLifecycle::RegisterHandler(&GLandscapeLevelHandler);
}
