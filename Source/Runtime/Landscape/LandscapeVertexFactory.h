#pragma once

#include "Render/VertexFactory.h"
#include "Math/Vector4.h"

class FTexture2D;
class FConstantBuffer;
class FStructuredBuffer;

// 조각마다 다른 상수 (VF_Landscape.hlsli의 LandscapeComponent, b5). 다른 셰이더는 b0~b3만 쓴다
inline constexpr uint32 LandscapeComponentConstantsSlot = 5;
// 모든 조각의 LOD 표 (FLandscapeRenderSystem::LODBuffer, VF_Landscape.hlsli의 t18)
inline constexpr uint32 LandscapeLODValuesSlot = 18;

// UE ULandscapeComponent::HeightmapScaleBias와 같은 값 (LandscapeEdit.cpp에서 아틀라스 칸을 정할 때 만든다).
// 7단계에서 조각 좌표 등을 여기에 더한다
struct FLandscapeComponentConstants
{
	// (1/장 폭, 1/장 높이, 오프셋X/폭, 오프셋Y/높이). 셰이더가 이것으로 아틀라스 안 자기 칸을 찾는다
	FVector4 HeightmapScaleBias;
	// 7-3. 셰이더가 LOD 표에서 나와 이웃을 찾는다: 이웃 = 표[(CY+dy) * NumX + (CX+dx)]
	int32 ComponentX = 0;           // 내 칸 (7, 4)
	int32 ComponentY = 0;
	int32 NumComponentsX = 0;       // 표 한 줄 폭, 가장자리 검사 (16, 16)
	int32 NumComponentsY = 0;
	float InvLODBlendRange = 10.0f; // UE LODBlendRange 0.1의 역수. 가장자리 10% 띠에서만 이웃 LOD와 섞는다
	float Pad[3] = {};
};
static_assert(sizeof(FLandscapeComponentConstants) % 16 == 0);

// 공유 격자(정점·인덱스) + 하이트맵 아틀라스(BGRA8, 밉 6단계) + 조각 상수. UE FLandscapeVertexFactory 대응.
// 컴포넌트마다 하나씩 가진다 (버퍼는 모두 같고, 아틀라스는 64조각이 같이 쓰고, 상수만 조각마다 다르다).
class FLandscapeVertexFactory : public FVertexFactory
{
public:
	void Init(FVertexBuffer* VB, FIndexBuffer* IB, FTexture2D* InHeightmap, FConstantBuffer* InComponentConstants,
		FStructuredBuffer* InLODValues)
	{
		VertexBuffer = VB;
		IndexBuffer = IB;
		HeightmapTexture = InHeightmap;
		ComponentConstants = InComponentConstants;
		LODValues = InLODValues;
	}
	EVertexFactoryType GetType() const override { return EVertexFactoryType::Landscape; }
	void Bind() const override;

private:
	FTexture2D* HeightmapTexture = nullptr;        // 이 조각이 들어 있는 아틀라스 장 (소유는 액터의 FLandscapeHeightmapAtlas)
	FConstantBuffer* ComponentConstants = nullptr; // 아틀라스 안 위치 (ScaleBias). 소유는 프록시
	FStructuredBuffer* LODValues = nullptr;        // 모든 조각의 LOD 표. 소유는 액터의 FLandscapeRenderSystem
};
