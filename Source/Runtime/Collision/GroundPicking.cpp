#include "EnginePCH.h"
#include "GroundPicking.h"
#include "Ray.h"
#include "HitResult.h"
#include "Landscape/LandscapePicking.h"
#include "Landscape/LandscapeActor.h"
#include "Physics/PhysScene.h"
#include "Physics/PhysicsQueryTypes.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Actor.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr float MaxGroundPickDistance = 100000.0f;   // 미터. 100km
	constexpr float RadToDeg = 57.2957795f;

	void FillSlope(FGroundHit& Hit)
	{
		const float NZ = (std::clamp)(Hit.Normal.Z, -1.0f, 1.0f);
		Hit.SlopeDegrees = std::acos(NZ) * RadToDeg;
		Hit.bWalkable = NZ >= TerrainWalkableNormalZ;
	}

	bool PickStaticMesh(UWorld* World, const FRay& Ray, const AActor* IgnoreActor, FGroundHit& OutHit, float& OutDistance)
	{
		FPhysScene* Physics = World->GetPhysicsScene();
		if (!Physics || !Physics->IsValid()) return false;

		FCollisionQueryParams Params;
		Params.ObjectTypesMask = CategoryBit(ECollisionCategory::WorldStatic);
		Params.IgnoreActor = IgnoreActor;

		const FVector Dir = Ray.Direction.GetSafeNormal();
		FHitResult Hit;
		if (!Physics->RaycastSingle(Ray.Origin, Ray.Origin + Dir * MaxGroundPickDistance, Hit, Params))
			return false;

		AActor* Owner = Hit.HitComponent ? Hit.HitComponent->GetOwner() : nullptr;
		if (Cast<ALandscapeActor>(Owner)) return false;   // 지형은 PickTerrain 결과를 쓴다

		OutHit.Location = Hit.ImpactPoint;
		OutHit.Normal = Hit.ImpactNormal;
		OutHit.Surface = EGroundSurface::Mesh;
		OutHit.HitActor = Owner;
		FillSlope(OutHit);
		OutDistance = Hit.Distance;
		return true;
	}
}


bool PickGround(UWorld* World, const FRay& Ray, FGroundHit& OutHit, const AActor* IgnoreActor)
{
	if (!World) return false;

	bool bHit = false;
	float BestDistance = MaxGroundPickDistance;

	// 1. 지형 (높이맵 직접 계산. GetHeight와 같은 삼각형 보간이라 높이 조회 결과와 일치한다)
	FTerrainHit TerrainHit;
	if (PickTerrain(World, Ray, TerrainHit))
	{
		OutHit.Location = TerrainHit.Location;
		OutHit.Normal = TerrainHit.Normal;
		OutHit.SlopeDegrees = TerrainHit.SlopeDegrees;
		OutHit.bWalkable = TerrainHit.bWalkable;
		OutHit.Surface = EGroundSurface::Terrain;
		OutHit.HitActor = TerrainHit.Landscape;
		BestDistance = (TerrainHit.Location - Ray.Origin).Length();
		bHit = true;
	}

	// 2. 스태틱 메시. 지형보다 카메라에 가까우면(다리, 바위, 건물 지붕) 이쪽을 쓴다
	FGroundHit MeshHit;
	float MeshDistance = 0.0f;
	if (PickStaticMesh(World, Ray, IgnoreActor, MeshHit, MeshDistance) && MeshDistance < BestDistance)
	{
		OutHit = MeshHit;
		bHit = true;
	}

	return bHit;
}

bool PickGroundUnderCursor(UWorld* World, FGroundHit& OutHit, const AActor* IgnoreActor)
{
	if (!GEngine || !World) return false;

	FWorldContext* Context = GEngine->GetWorldContextFromWorld(World);
	if (!Context || !Context->GameViewport) return false;

	FRay Ray;
	if (!Context->GameViewport->GetMouseWorldRay(&Ray)) return false;

	return PickGround(World, Ray, OutHit, IgnoreActor);
}
