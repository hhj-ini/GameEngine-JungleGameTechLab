#include "EnginePCH.h"
#include "Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Level.h"
#include "Camera/CameraActor.h"
#include "Audio/AudioDevice.h"

#include "Serialization/JsonArchive.h"

#include "LevelResourceStats.h"

#include "LevelResourceHandlers.h"

#include "Core/Misc/Paths.h"
#include <filesystem>

UEngine* GEngine = nullptr;

bool UEngine::Init()
{
	// 모든 엔진 모드가 공통으로 쓰는 것만 여기서 준비한다. 월드와 뷰포트는 서브클래스의 Init이 만든다.
	InitializeAudioDevice();          // 실패해도 엔진은 계속
	LevelResourceHandlers::RegisterDefaults();
	return true;
}

void UEngine::InitializeAudioDevice()
{
	MainAudioDevice = new FAudioDevice();
	if (!MainAudioDevice->Init())
	{
		KRS_LOG(Warning, "[Audio] No audio device. Sound disabled.");
		delete MainAudioDevice;
		MainAudioDevice = nullptr;
	}
}

void UEngine::ShutdownAudioDevice()
{
	if (!MainAudioDevice) return;
	MainAudioDevice->Teardown();      // 오디오 스레드 종료. 이후 USoundWave를 지워도 안전
	delete MainAudioDevice;
	MainAudioDevice = nullptr;
}

FWorldContext& UEngine::CreateNewWorldContext(EWorldType WorldType)
{
	FWorldContext* NewWorldContext = new FWorldContext();
	WorldContextlist.Add(NewWorldContext);
	NewWorldContext->WorldType = WorldType;
	NewWorldContext->ContextHandle = FName();

	return *NewWorldContext;
}

FWorldContext* UEngine::GetWorldContextFromWorld(const UWorld* InWorld)
{
	for (FWorldContext& WorldContext : WorldContextlist)
	{
		if (WorldContext.World() == InWorld)
		{
			return &WorldContext;
		}
	}
	return nullptr;
}

FWorldContext* UEngine::GetWorldContextFromType(EWorldType WorldType)
{
	for (FWorldContext& Context : WorldContextlist)
		if (Context.WorldType == WorldType) return &Context;
	return nullptr;
}

FWorldContext* UEngine::GetWorldContextFromPIEInstance(int32 PIEInstance)
{
	for (FWorldContext& Context : WorldContextlist)
		if (Context.WorldType == EWorldType::PIE && Context.PIEInstance == PIEInstance) return &Context;
	return nullptr;
}

UWorld* UEngine::GetEditorWorld() const
{
	for (const FWorldContext& Context : WorldContextlist)
		if (Context.WorldType == EWorldType::Editor) return Context.World();
	return nullptr;
}

UWorld* UEngine::CreatePIEWorldByDuplication(FWorldContext& Context, UWorld* SourceWorld)
{
	UWorld* World = UWorld::GetDuplicatedWorldForPIE(SourceWorld);
	if (World) Context.SetCurrentWorld(World);
	return World;
}

void UEngine::DestroyWorldContext(UWorld* InWorld)
{
	for (int32 idx = 0; idx < WorldContextlist.Num(); ++idx)
	{
		if (WorldContextlist[idx].World() == InWorld)
		{
			const EWorldType ContextType = WorldContextlist[idx].WorldType;
			if (WorldContextlist[idx].GameViewport)
			{
				WorldContextlist[idx].GameViewport->LostFocus();
				WorldContextlist[idx].GameViewport->Reset();
			}
			if (WorldContextlist[idx].OwningGameInstance)
			{
				UGameInstance* Instance = WorldContextlist[idx].OwningGameInstance;
				Instance->Shutdown();
				delete Instance;
			}
			WorldContextlist[idx].SetCurrentWorld(nullptr);
			WorldContextlist.RemoveAt(idx);
			if (
				ContextType == EWorldType::PIE ||
				ContextType == EWorldType::Game ||
				ContextType == EWorldType::EditorPreview
			)
			{
				if (MainAudioDevice) MainAudioDevice->Flush(InWorld);
				DestroyWorld(InWorld);
			}
			break;
		}
	}
}

void UEngine::DestroyWorld(UWorld* InWorld)
{
	if (!InWorld) return;
	ACameraActor* Camera = InWorld->GetMainCamera();
	const bool bOwnsCamera = Camera && !Camera->GetLevel();
	InWorld->SetMainCamera(nullptr);
	InWorld->ClearWorld();
	for (ULevel* Level : InWorld->GetLevels()) delete Level;
	if (bOwnsCamera) delete Camera;
	delete InWorld;
}

void UEngine::SetClientTravel(UWorld* InWorld, const FString& MapPath, const FString& PlayerStartTag)
{
	if (FWorldContext* Context = GetWorldContextFromWorld(InWorld))
	{
		Context->TravelURL = MapPath;
		Context->TravelPlayerStartTag = PlayerStartTag;
	}
}

void UEngine::TickWorldTravel(FWorldContext& Context)
{
	if (Context.TravelURL.empty()) return;
	const FString MapPath = Context.TravelURL;
	const FString Tag = Context.TravelPlayerStartTag;
	Context.TravelURL.clear();
	Context.TravelPlayerStartTag.clear();
	LoadMap(Context, MapPath, Tag);
}

bool UEngine::LoadMap(FWorldContext& Context, const FString& MapPath, const FString& PlayerStartTag)
{
	LevelResourceStats::Dump(Context.World(), "1.Before");

	// 파일이 없으면 지금 월드를 그대로 둔다 (기존 '실패 시 유지' 동작의 대부분을 지킨다)
	if (!std::filesystem::exists(FPaths::FromUtf8(MapPath)))
	{
		KRS_LOG(Error, "Map not found: {}", MapPath);
		return false;
	}

	PreLoadMap(Context);
	if (Context.GameViewport)
	{
		Context.GameViewport->ClearViewportWidgets();
		Context.GameViewport->SetWorld(nullptr);
	}
	DestroyWorld(Context.World());           // 이전 월드를 먼저 정리
	Context.SetCurrentWorld(nullptr);
	LevelResourceStats::Dump(nullptr, "2.OldDestroyed");
	if (LevelResourceStats::CheckOrphanComponents("AfterDestroyWorld") > 0) __debugbreak();

	UWorld* NewWorld = UWorld::CreateWorld(Context.WorldType, true);
	if (!NewWorld || !FJsonArchive::LoadWorld(NewWorld, MapPath))
	{
		KRS_LOG(Error, "Failed to load map: {}", MapPath);
		if (NewWorld) DestroyWorld(NewWorld);
		return false;
	}
	LevelResourceStats::Dump(NewWorld, "3.NewLoaded");

	Context.SetCurrentWorld(NewWorld);
	if (Context.GameViewport)
		Context.GameViewport->SetWorld(NewWorld);
	NewWorld->SetPendingPlayerStartTag(PlayerStartTag);
	NewWorld->BeginPlay();
	PostLoadMap(Context);

	LevelResourceStats::Dump(NewWorld, "4.AfterBeginPlay");
	LevelResourceStats::RecordVisit(MapPath);   // stat level의 방문 기록

	KRS_LOG(Info, "Map loaded: {}", MapPath);
	return true;
}

void FWorldContext::SetCurrentWorld(UWorld* World)
{
	ThisCurrentWorld = World;
}
