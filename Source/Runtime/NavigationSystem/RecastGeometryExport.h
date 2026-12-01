#pragma once

#include "NavigationSystemHelpers.h"

struct FRecastGeometryExport : public FNavigableGeometryExport
{
	TArray<float> VertexBuffer;
	TArray<int32> IndexBuffer;

	virtual void ExportCustomMesh(const FVector* InVertices, int32 NumVerts, const int32* InIndices, int32 NumIndices, const FTransform& LocalToWorld) override;
	virtual void ExportCustomMesh(const FVector* InVertices, int32 NumVerts, const int32* InIndices, int32 NumIndices, const FMatrix& LocalToWorld) override;

	void ConvertVertexBufferToRecast();
	void Reset();
};