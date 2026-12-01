#pragma once

#include "Math/Vector.h"

class UWorld;
class ALandscapeActor;
class FLineBatcher;
struct FRay;

// 캐릭터가 걸을 수 있는 경사 기준
// UCharacterMovementComponent 의 WalkableFloorZ를 따름
constexpr float TerrainWalkableNormalZ = 0.71f;

struct FTerrainHit
{
	FVector Location;
	FVector Normal;
	float SlopeDegrees = 0.0f;
	bool bWalkable = false;
	ALandscapeActor* Landscape = nullptr;
};

bool PickTerrain(UWorld* World, const FRay& Ray, FTerrainHit& OutHit);

bool PickTerrainUnderCursor(UWorld* World, FTerrainHit& OutHit);

void DrawTerrainHitDebug(FLineBatcher* LineBatcher, const FTerrainHit& Hit, float MarkerSize);