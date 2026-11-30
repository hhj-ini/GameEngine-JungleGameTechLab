#pragma once

#include "NavigationTypes.h"
#include "Math/Transform.h"

struct FNavigableGeometryExport
{
	virtual ~FNavigableGeometryExport() = default;

	virtual void ExportCustomMesh(const FVector* VertexBuffer, int32 NumVerts, const int32* IndexBuffer, int32 NumIndices, const FTransform& LocalToWorld) = 0;
	virtual void ExportCustomMesh(const FVector* VertexBuffer, int32 NumVerts, const int32* IndexBuffer, int32 NumIndices, const FMatrix& LocalToWorld) = 0;

	// TODO
	//virtual void ExportHeightField() = 0;
};