#include "EnginePCH.h"
#include "RecastGeometryExport.h"
#include "RecastHelpers.h"

void FRecastGeometryExport::ExportCustomMesh(const FVector* InVertices, int32 NumVerts, const int32* InIndices, int32 NumIndices, const FTransform& LocalToWorld)
{
	ExportCustomMesh(InVertices, NumVerts, InIndices, NumIndices, LocalToWorld.GetLocalMatrix());
}

void FRecastGeometryExport::ExportCustomMesh(const FVector* InVertices, int32 NumVerts, const int32* InIndices, int32 NumIndices, const FMatrix& LocalToWorld)
{
	if (NumIndices % 3 != 0)
	{
		return;
	}

	if (NumVerts <= 0 || NumIndices <= 0)
	{
		return;
	}

	if (InVertices == nullptr || InIndices == nullptr)
	{
		return;
	}

	const int32 VertOffset = VertexBuffer.Num() / 3;
	VertexBuffer.Reserve(VertexBuffer.Num() + NumVerts * 3);
	IndexBuffer.Reserve(IndexBuffer.Num() + NumIndices);

	const bool bFlipCullMode = (LocalToWorld.Determinant() < 0.0f);
	const int32 IndexOrder[3] = { bFlipCullMode ? 2 : 0, 1, bFlipCullMode ? 0 : 2 };

	for (int32 i = 0; i < NumVerts; ++i)
	{
		const FVector KurisuCoords = LocalToWorld.TransformPosition(InVertices[i]);

		VertexBuffer.Add(KurisuCoords.X);
		VertexBuffer.Add(KurisuCoords.Y);
		VertexBuffer.Add(KurisuCoords.Z);
	}

	for (int32 i = 0; i < NumIndices; i += 3)
	{
		IndexBuffer.Add(InIndices[i + IndexOrder[0]] + VertOffset);
		IndexBuffer.Add(InIndices[i + IndexOrder[1]] + VertOffset);
		IndexBuffer.Add(InIndices[i + IndexOrder[2]] + VertOffset);
	}
}

void FRecastGeometryExport::ConvertVertexBufferToRecast()
{
	const int32 NumCoords = VertexBuffer.Num();
	for (int32 i = 0; i + 2 < NumCoords; i += 3)
	{
		const FVector RecastCoords = Kurisu2RecastPoint(&VertexBuffer[i]);
		VertexBuffer[i] = RecastCoords.X;
		VertexBuffer[i + 1] = RecastCoords.Y;
		VertexBuffer[i + 2] = RecastCoords.Z;
	}
}

void FRecastGeometryExport::Reset()
{
	VertexBuffer.Reset();
	IndexBuffer.Reset();
}
