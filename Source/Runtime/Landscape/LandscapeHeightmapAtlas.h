#pragma once

#include "Core/Types.h"

class FTexture2D;

// 장 한 변 크기 (UE MAX_HEIGHTMAP_TEXTURE_SIZE). 장당 조각 수 = 512 / 조각 정점 수
inline constexpr int32 LandscapeMaxHeightmapTextureSize = 512;

struct FLandscapeHeightmapSlot
{
	FTexture2D* Texture = nullptr;   // 이 조각이 들어 있는 장
	int32 OffsetX = 0;               // 장 안 칸의 시작 텍셀 (밉 0 기준, 64의 배수)
	int32 OffsetY = 0;
};
class FLandscapeHeightmapAtlas
{
public:
	// 조각 수는 하이트맵에서 나온 값을 그대로 받는다. 어떤 하이트맵이 와도 장 수는 여기서 계산된다
	// InComponentVerts = 조각 한 변 정점 수 (= 칸 한 변 텍셀 수, 64), InNumLODs = 밉 수 (6)
	FLandscapeHeightmapAtlas(int32 InNumComponentsX, int32 InNumComponentsY, int32 InComponentVerts, int32 InNumLODs);
	~FLandscapeHeightmapAtlas();

	bool IsValid() const { return !Textures.IsEmpty(); }
	int32 GetNumHeightmapsX() const { return NumHeightmapsX; }
	int32 GetNumHeightmapsY() const { return NumHeightmapsY; }

	// 1번 규칙의 "몫": 조각이 들어가는 장 번호 (Textures 인덱스).  (7,4) → 0,  (10,4) → 1
	int32 GetAtlasNumber(int32 CX, int32 CY) const;
	// 몫 + "나머지 × 64": 장 텍스처와 칸 시작 텍셀.  (7,4) → 0번 장 (448,256),  (10,4) → 1번 장 (128,256)
	FLandscapeHeightmapSlot GetSlot(int32 CX, int32 CY) const;

	// 3단계: 조각 (CX, CY)의 밉 배열을 자기 칸에 쓴다. Mips[k] = (64>>k)² 텍셀 BGRA8 (프록시가 굽는 배열 그대로)
	// UE: LandscapeEdit.cpp Import에서 HeightmapOffsetX/Y 자리에 밉별로 쓰는 것과 같다
	bool UploadComponent(int32 CX, int32 CY, const TArray<TArray<uint8>>& Mips) const;

private:
	int32 NumComponentsX = 0;
	int32 NumComponentsY = 0;
	int32 ComponentVerts = 0;            // 칸 한 변 텍셀 수 (64)
	int32 NumLODs = 0;                   // 장의 밉 수 (칸이 2텍셀이 될 때까지)
	int32 ComponentsPerHeightmap = 0;    // 장 한 변에 들어가는 조각 수 (512 / 64 = 8)
	int32 NumHeightmapsX = 0;
	int32 NumHeightmapsY = 0;
	TArray<TUniquePtr<FTexture2D>> Textures;   // [HmY * NumHeightmapsX + HmX], 모두 512x512
};
