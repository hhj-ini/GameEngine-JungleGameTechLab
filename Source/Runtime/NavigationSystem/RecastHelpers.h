#pragma once

#include "Math/Box.h"
#include "Math/Matrix.h"
#include "Math/Vector.h"
#include "Math/Color.h"

// Coord system utilities
// Translate between Kurisu and Recast (like unreal)
// Kurisu : x, y, z
// Recast : -x, z , -y

extern FVector Kurisu2RecastPoint(const FVector& KurisuPoint);
extern FVector Kurisu2RecastPoint(const float* KurisuPoint);
extern FBox Kurisu2RecastBox(const FBox& KurisuBox);
extern FMatrix Kurisu2RecastMatrix();

extern FVector Recast2KurisuPoint(const FVector& RecastPoint);
extern FVector Recast2KurisuPoint(const float* RecastPoint);
extern FBox Recast2KurisuBox(const FBox& RecastBox);
extern FBox Recast2KurisuBox(const FVector& RecastMin, const FVector& RecastMax);
extern FBox Recast2KurisuBox(const float* RecastMin, const float* RecastMax);
extern FMatrix Recast2KurisuMatrix();

extern FColor Recast2KurisuColor(const unsigned int RecastColor);