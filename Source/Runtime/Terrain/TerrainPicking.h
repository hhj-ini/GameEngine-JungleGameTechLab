#pragma once

#include "Collision/Ray.h"

struct FTerrainData;

bool RayIntersectsTerrain(const FTerrainData& Data, const FRay& Ray, float MaxDistance, FVector& OutLocation);