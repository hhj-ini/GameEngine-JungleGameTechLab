#pragma once

#include "Core/Types.h"

class FVertexBuffer;
class FIndexBuffer;

// 컴포넌트 한 변 칸 수로 고를 수 있는 값 (UE SectionSizes와 같다).
// 2^n - 1칸이어야 정점 수가 2의 거듭제곱이라 밉을 반씩 줄일 때 끝 정점이 정확히 맞는다 (64→32→…→2)
inline constexpr int32 LandscapeSectionSizes[] = { 7, 15, 31, 63, 127, 255 };
// 기본값. 1009 = 16x63+1
inline constexpr int32 LandscapeDefaultSectionSize = 63;
// 한 축 컴포넌트 수 상한 (UE import와 같은 32). 컴포넌트마다 CPU 비용이 붙는다
inline constexpr int32 LandscapeMaxComponentsPerAxis = 32;
// LOD 수의 최댓값 = log2(255 + 1). 고정 배열 크기에만 쓴다
inline constexpr int32 LandscapeMaxNumLODs = 8;

// 칸 수 → LOD(밉) 수. 정점 64개면 64, 32, 16, 8, 4, 2로 6단계 (정점 2개 = 칸 1개가 마지막)
inline int32 GetLandscapeNumLODs(int32 ComponentQuads)
{
	int32 NumLODs = 0;
	for (int32 Verts = ComponentQuads + 1; Verts > 1; Verts >>= 1)
		++NumLODs;
	return NumLODs;
}

// 공유 격자의 정점. 컴포넌트 안 격자 좌표(0~63)만 가진다.
// 높이·기울기는 컴포넌트마다 다른 하이트맵 텍스처에서 VF_Landscape.hlsli가 읽는다.
struct FLandscapeVertex
{
	float X;
	float Y;
};

// 모든 ULandscapeComponent가 같이 쓰는 평평한 격자 (UE FLandscapeSharedBuffers 대응).
// 256개 컴포넌트가 정점·인덱스 버퍼 한 벌을 돌려 쓴다. 5단계는 LOD0 한 벌만 만든다
class FLandscapeSharedBuffers
{
public:
	explicit FLandscapeSharedBuffers(int32 InComponentQuads);
	~FLandscapeSharedBuffers();

	bool IsValid() const { return VertexBuffer && IndexBuffer; }
	FVertexBuffer* GetVertexBuffer() const { return VertexBuffer.get(); }
	FIndexBuffer* GetIndexBuffer() const { return IndexBuffer.get(); }
	uint32 GetLODStartIndex(int32 LOD) const { return LODStartIndex[LOD]; }
	uint32 GetLODIndexCount(int32 LOD) const { return LODIndexCount[LOD]; }
	int32 GetComponentQuads() const { return ComponentQuads; }
	int32 GetComponentVerts() const { return ComponentQuads + 1; }   // = 하이트맵 칸 한 변 텍셀 수
	int32 GetNumLODs() const { return NumLODs; }

	static int32 GetLiveCount() { return LiveCount; }

private:
	void CreateIndexBuffers();
	int32 ComponentQuads = 0;
	int32 NumLODs = 0;
	uint32 LODStartIndex[LandscapeMaxNumLODs] = {};
	uint32 LODIndexCount[LandscapeMaxNumLODs] = {};
	TUniquePtr<FVertexBuffer> VertexBuffer;
	TUniquePtr<FIndexBuffer> IndexBuffer;

	static inline int32 LiveCount{ 0 };
};
