#include "EnginePCH.h"
#include "Engine/LevelLifecycle.h"

namespace
{
	// 다른 파일의 static 객체 생성자에서 등록해도 안전하도록 함수 안 static으로 둔다.
	TArray<ILevelResourceHandler*>& GetHandlers()
	{
		static TArray<ILevelResourceHandler*> Handlers;
		return Handlers;
	}
}

void FLevelLifecycle::RegisterHandler(ILevelResourceHandler* Handler)
{
	if (Handler) GetHandlers().AddUnique(Handler);
}

void FLevelLifecycle::UnregisterHandler(ILevelResourceHandler* Handler)
{
	GetHandlers().Remove(Handler);
}

void FLevelLifecycle::BroadcastLevelLoad(UWorld* World)
{
	// 콜백 안에서 등록, 해제가 일어나도 순회가 깨지지 않도록 복사본을 만듦
	const TArray<ILevelResourceHandler*> Snapshot = GetHandlers();

	for (ILevelResourceHandler* Handler : Snapshot)
	{
		if (GetHandlers().Contains(Handler))
		{
			Handler->OnLevelLoad(World);
		}
	}
}

void FLevelLifecycle::BroadcastLevelUnload(UWorld* World)
{
	// 만든 순서의 반대로 해제한다.
	const TArray<ILevelResourceHandler*> Snapshot = GetHandlers();
	for (int32 i = Snapshot.Num() - 1; i >= 0; --i)
	{
		if (GetHandlers().Contains(Snapshot[i]))
		{
			Snapshot[i]->OnLevelUnload(World);
		}
	}
}
