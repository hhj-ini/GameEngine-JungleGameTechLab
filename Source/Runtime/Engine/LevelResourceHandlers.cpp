#include "EnginePCH.h"
#include "LevelResourceHandlers.h"
#include "LevelLifecycle.h"
#include "World.h"
#include "Level.h"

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
}

void LevelResourceHandlers::RegisterDefaults()
{

}
