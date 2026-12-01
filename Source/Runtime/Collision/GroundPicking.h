#pragma once

#include "Math/Vector.h"

class UWorld;
class AActor;
struct FRay;

// 밟은것
enum class EGroundSurface : uint8
{
	Terrain,   // 랜드스케이프 (높이맵 직접 계산)
	Mesh,      // 충돌 있는 스태틱 메시 등 (PhysX 레이캐스트)
};

// 클릭 이동 목적지로 쓰는 바닥 피킹 결과
struct FGroundHit
{
	FVector Location;
	FVector Normal;
	float SlopeDegrees = 0.0f;
	bool bWalkable = false;
	EGroundSurface Surface = EGroundSurface::Terrain;
	AActor* HitActor = nullptr;
};

bool PickGround(UWorld* World, const FRay& Ray, FGroundHit& OutHit, const AActor* IgnoreActor = nullptr);
bool PickGroundUnderCursor(UWorld* World, FGroundHit& OutHit, const AActor* IgnoreActor = nullptr);