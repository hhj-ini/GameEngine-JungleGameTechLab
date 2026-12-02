#include "EnginePCH.h"
#include "Landscape/LandscapeSharedBuffers.h"
#include "Render/Buffer.h"
#include "Render/RenderCommand.h"

FLandscapeSharedBuffers::FLandscapeSharedBuffers(int32 InComponentQuads)
	: ComponentQuads(InComponentQuads)
	, NumLODs(GetLandscapeNumLODs(InComponentQuads))   // 63칸 → 6, 31칸 → 5
{
	++LiveCount;

	int32 Strides = ComponentQuads + 1;

	TArray<FLandscapeVertex> Vertices;
	Vertices.SetNum(Strides * Strides);
	for (int i = 0;i < Strides;++i)
	{
		for (int j = 0;j < Strides;++j)
		{
			Vertices[j * Strides + i] = { static_cast<float>(i), static_cast<float>(j) };
		}
	}

	VertexBuffer = RenderCommand::CreateStaticVertexBuffer(Vertices.GetData(), static_cast<uint32>(sizeof(FLandscapeVertex) * Vertices.Num()), sizeof(FLandscapeVertex));

	CreateIndexBuffers();

}

FLandscapeSharedBuffers::~FLandscapeSharedBuffers()
{
	--LiveCount;
}

void FLandscapeSharedBuffers::CreateIndexBuffers()
{
	// 밉0~5까지 인덱스 버퍼를 만든다. 밉이 하나 내려가면 장도 512 → 256 → 128로 줄어드니 칸 시작과 크기를 같이 반으로 나눈다
	const int32 Stride = ComponentQuads + 1;   // 한 변 정점 수
	TArray<uint32> AllIndices;
	for (int32 Level = 0; Level < NumLODs; ++Level)
	{
		const int32 Q = ComponentQuads >> Level;   // 한 변 칸 수
		LODStartIndex[Level] = static_cast<uint32>(AllIndices.Num());
		for (int32 IY = 0; IY < Q; ++IY)
		{
			for (int32 IX = 0; IX < Q; ++IX)
			{
				const uint32 V00 = IY * Stride + IX;
				const uint32 V10 = V00 + 1;
				const uint32 V01 = V00 + Stride;
				const uint32 V11 = V01 + 1;
				AllIndices.Add(V00); AllIndices.Add(V10); AllIndices.Add(V11);   // 삼각형 A
				AllIndices.Add(V00); AllIndices.Add(V11); AllIndices.Add(V01);   // 삼각형 B
			}
		}
		LODIndexCount[Level] = static_cast<uint32>(AllIndices.Num()) - LODStartIndex[Level];
	}
	IndexBuffer = RenderCommand::CreateStaticIndexBuffer(AllIndices.GetData(), static_cast<uint32>(AllIndices.Num()));


}
