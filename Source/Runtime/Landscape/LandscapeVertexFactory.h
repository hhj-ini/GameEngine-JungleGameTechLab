#pragma once

#include "Render/VertexFactory.h"
#include "Math/Vector4.h"

class FTexture2D;
class FConstantBuffer;

// 조각마다 다른 상수 (VF_Landscape.hlsli의 LandscapeComponent, b5). 다른 셰이더는 b0~b3만 쓴다
inline constexpr uint32 LandscapeComponentConstantsSlot = 5;

// UE ULandscapeComponent::HeightmapScaleBias와 같은 값 (LandscapeEdit.cpp에서 아틀라스 칸을 정할 때 만든다).
// 7단계에서 조각 좌표 등을 여기에 더한다
struct FLandscapeComponentConstants
{
	// (1/장 폭, 1/장 높이, 오프셋X/폭, 오프셋Y/높이). 셰이더가 이것으로 아틀라스 안 자기 칸을 찾는다
	FVector4 HeightmapScaleBias;
};
static_assert(sizeof(FLandscapeComponentConstants) % 16 == 0);

// 공유 격자(정점·인덱스) + 하이트맵 아틀라스(BGRA8, 밉 6단계) + 조각 상수. UE FLandscapeVertexFactory 대응.
// 컴포넌트마다 하나씩 가진다 (버퍼는 모두 같고, 아틀라스는 64조각이 같이 쓰고, 상수만 조각마다 다르다).
class FLandscapeVertexFactory : public FVertexFactory
{
public:
	void Init(FVertexBuffer* VB, FIndexBuffer* IB, FTexture2D* InHeightmap, FConstantBuffer* InComponentConstants)
	{
		VertexBuffer = VB;
		IndexBuffer = IB;
		HeightmapTexture = InHeightmap;
		ComponentConstants = InComponentConstants;
	}
	EVertexFactoryType GetType() const override { return EVertexFactoryType::Landscape; }
	void Bind() const override;

private:
	FTexture2D* HeightmapTexture = nullptr;        // 이 조각이 들어 있는 아틀라스 장 (소유는 액터의 FLandscapeHeightmapAtlas)
	FConstantBuffer* ComponentConstants = nullptr; // 아틀라스 안 위치 (ScaleBias). 소유는 프록시
};
