#pragma once

#include "UObject/Object.h"
#include "UObject/Class.h"
#include "GameFramework/Actor.h"
#include "Components/PrimitiveComponent.h"
#include "Components/MovementComponent.h"
#include "Components/TextRenderComponent.h"
#include "Math/Transform.h"
#include "Render/Renderer.h"
#include "Math/Frustum.h"
#include "Math/BVH.h"
#include "Engine/Scene.h"
#include "Camera/CameraActor.h"
#include "Engine/EngineTypes.h"
#include "Render/SceneRenderData.h"
#include "Script/CoroutineScheduler.h"
#include <functional>
#include "World.generated.h"

class ULevel;
class FLineBatcher;
class UBillboardComponent;
class APawn;
class APlayerController;
class FPhysScene;
class UNavigationSystemV1;
class APlayerStart;

struct FViewContext;

UCLASS()
class UWorld : public UObject
{
	GENERATED_BODY()

public:
	UWorld();
	virtual ~UWorld();

	bool Init();

	// 이 월드의 디버그 선(충돌 도형, 라이트 범위, 본 등)을 모아 그리는 도구. Init에서 만든다.
	// UE의 UWorld::LineBatcher와 같은 자리이고 UE에서도 public 멤버다.
	// UE는 선을 쌓아 두면 씬과 함께 그려지지만, 이 엔진은 쓰는 쪽이 BeginFrame, Add..., OnRender 순서로 직접 그린다.
	TUniquePtr<FLineBatcher> LineBatcher;
	/*UPrimitiveComponent* SpawnPrimitive(FClass* Class);*/
	AActor* DuplicateActor(AActor* Source);
	AActor* SpawnActor(UClass* Class, FName InName = NAME_None, const FTransform* Transform = nullptr);

	static bool AreAABBsOverlapping(const FBox& A, const FBox& B)
	{
		return
			A.Min.X <= B.Max.X && A.Max.X >= B.Min.X &&
			A.Min.Y <= B.Max.Y && A.Max.Y >= B.Min.Y &&
			A.Min.Z <= B.Max.Z && A.Max.Z >= B.Min.Z;
	}

	template <class T>
	T* SpawnActor(FName InName = NAME_None, const FTransform* Transform = nullptr)
	{
		return CastChecked<T>(SpawnActor(T::StaticClass(), InName, Transform));
	}

	void Tick(float RealDeltaTime);

	void ClearWorld();


	void CreateMainCamera();

	// 카메라 Get/Set
	void SetMainCamera(ACameraActor* Camera);
	ACameraActor* GetMainCamera() const { return MainCamera; }

	// Level
	ULevel* GetPersistentLevel() const { return PersistentLevel; }
	const TArray<ULevel*>& GetLevels() const { return Levels; }
	void SetPersistentLevel(ULevel* InLevel) { PersistentLevel = InLevel; }

	ULevel* GetCurrentLevel() const { return CurrentLevel; }
	void SetCurrentLevel(ULevel* InLevel) { CurrentLevel = InLevel; }

	int32 GetActorNum();

	// Tick 도중이면 정리(EndPlay, 컴포넌트/틱 해제)만 즉시 하고 메모리 해제는 Tick 끝으로 미룬다.
	bool DestroyActor(AActor* Actor);
	bool IsPendingDestroy(const AActor* Actor) const;

	using FOnWorldActorDestroyed = std::function<void(UWorld*, AActor*)>;
	static void SetOnActorDestroyedCallback(FOnWorldActorDestroyed InCallback);

	// View별 Billboard 행렬 공급자는 이 동기 호출 동안만 사용하며 저장하지 않는다.
	using FBillboardTraceTransform = FMatrix(*)(const UBillboardComponent&, const void*);
	// 에디터 피킹용. 화면에 보이는 Component(충돌 없는 메시·빌보드 포함)에 Ray를 전달하고 가장 가까운 교차를 반환한다.
	// 게임플레이 충돌 판정은 물리 씬(GetPhysicsScene)의 Raycast·Sweep을 쓴다.
	// bIncludeBillboards: 에디터 피킹은 아이콘도 맞아야 하지만, 게임 쿼리(자동 초점 등)는 아이콘 쿼드를 건너뛴다.
	bool LineTraceSingle(const FRay& WorldRay, FHitResult& OutHit,
		FBillboardTraceTransform ResolveBillboard = nullptr, const void* ViewContext = nullptr,
		bool bIncludeBillboards = true);

	void BeginPlay();
	void EndPlay();
	bool HasBegunPlay() const { return bBegunPlay; }
	APawn* GetPlayerPawn() const { return PlayerPawn; }
	APlayerController* GetPlayerController() const { return PlayerController; }
	bool IsPaused() const { return bIsPaused; }
	void SetPaused(bool bPaused) { bIsPaused = bPaused; }

	FScene& GetScene() { return Scene; }
	FTickTaskManager& GetTickTaskManager() { return TickTaskManager; }
	FCoroutineScheduler& GetCoroutineScheduler() { return CoroutineScheduler; }


	void SetWorldType(EWorldType InType) { WorldType = InType; }
	EWorldType GetWorldType() const { return WorldType; }

	static UWorld* CreateWorld(const EWorldType InWorldType, bool bInformEngineOfWorld, FName WorldName = NAME_None); /*, UPackage* InWorldPackage = NULL, bool bAddToRoot = true, ERHIFeatureLevel::Type InFeatureLevel = ERHIFeatureLevel::Num, const InitializationValues* InIVS = nullptr, bool bInSkipInitWorld = false);*/

	bool IsPlayInEditor() const { return WorldType == EWorldType::PIE; }
	bool IsGameWorld() const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

	static UWorld* GetDuplicatedWorldForPIE(UWorld* InWorld);

	virtual void PostDuplicate(bool bDuplicateForPIE) override;


	using Super::Serialize;
	virtual void Serialize(FStructuredArchive::FRecord Record) override;

	// Slomo-hitstop
	float GetEffectiveTimeDilation() const;
	void StartHitStop(float Duration, float Dilation);

	// 렌더러가 이 월드를 그릴 때 뷰마다 카메라 위치를 남긴다.
	// Tick은 렌더보다 먼저 돌므로, Tick 안에서 읽으면 직전 프레임에 그린 카메라들이다
	void AddRenderedViewLocation(const FVector& ViewLocation);
	const TArray<FVector>& GetViewLocationsRenderedLastFrame() const { return ViewLocationsRenderedLastFrame; }

	FPhysScene* GetPhysicsScene() const { return PhysicsScene.get(); }
	UNavigationSystemV1* GetNavigationSystem() const { return NavigationSystem; }
	void ClearNavigationSystem(UNavigationSystemV1* InNavSys);

	APlayerStart* FindPlayerStart(const FString& Tag) const;

	void SetPendingPlayerStartTag(const FString& Tag)
	{
		PendingPlayerStartTag = Tag;
	}

private:

	void GameWorldTick(float DeltaTime);
	void EditorWorldTick(float DeltaTime);
	void PreviewWorldTick(float DeltaTime);

	// 월드가 들고 있는 플레이어/카메라 포인터가 사라질 액터를 가리키지 않게 끊는다.
	void ReleaseWorldReferences(AActor* Actor);
	// Tick 중 Destroy된 액터들의 메모리를 실제로 해제한다.
	void FlushPendingDestroyActors();

	EWorldType WorldType = EWorldType::None;

	// 등록된 Tick 함수만 실행한다. Actor보다 먼저 사라져도 남은 함수와의 연결을 스스로 끊는다.
	FTickTaskManager TickTaskManager;
	FCoroutineScheduler CoroutineScheduler;

	TQueue<AActor*> BeginPlayList;

	// Tick 도중 Destroy된 액터. 콜백/이터레이터가 해제된 메모리를 밟지 않도록 Tick 끝에서 delete한다.
	TArray<AActor*> PendingDestroyActors;
	bool bIsTicking = false;

	//메인 카메라 
	ACameraActor* MainCamera = nullptr;
	APawn* PlayerPawn = nullptr;
	APlayerController* PlayerController = nullptr;
	bool bIsPaused = false;
	bool bBegunPlay = false;

	ULevel* PersistentLevel = nullptr;
	ULevel* CurrentLevel = nullptr;
	TArray<ULevel*> Levels;

	FScene Scene;

	// Slomo-hitstop
	float GlobalTimeDilation = 1.0f;
	float HitStopTimeRemaining = 0.0f;	// 실제 시간 (초)
	float HitStopDilation = 1.0f;
	float TimeSeconds = 0.0f;			// 게임 시간 (dilated 누적)
	float RealTimeSeconds = 0.0f;		// 실제 시간 누적

	// Tick이 돌 때마다 증가. 기록이 어느 Tick 뒤에 그려진 것인지 구분한다
	uint32 TickCount = 0;
	uint32 ViewLocationsTickCount = 0;
	TArray<FVector> ViewLocationsRenderedLastFrame;
	// Tick 없이 렌더만 계속되는 월드(PIE 중 에디터 월드 등)에서 목록이 끝없이 늘지 않게 막는다
	static constexpr int32 MaxRenderedViewLocations = 16;

	static constexpr float MinTimeDilation = 0.0001f;
	static constexpr float MaxTimeDilation = 20.0f;

	TUniquePtr<FPhysScene> PhysicsScene;

	UNavigationSystemV1* NavigationSystem = nullptr;

	FString PendingPlayerStartTag;
};
