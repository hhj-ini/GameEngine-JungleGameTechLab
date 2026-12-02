#pragma once

#include "Render/VertexFactory.h"
#include "Math/Vector4.h"
#include "Render/Buffer.h"

class FTexture2D;
class FConstantBuffer;
class FStructuredBuffer;

// 조각마다 다른 상수 (VF_Landscape.hlsli의 LandscapeComponent, b5). 다른 셰이더는 b0~b3만 쓴다
inline constexpr uint32 LandscapeComponentConstantsSlot = 5;
// 모든 조각의 LOD 표 (FLandscapeRenderSystem::LODBuffer, VF_Landscape.hlsli의 t28).
// t18·t19는 SplatMap 1·2, t20~t27은 SplatMap2 레이어가 쓴다
inline constexpr uint32 LandscapeLODValuesSlot = 28;

// Splat용 (VF_Landscape.hlsli의 LandscapeParams, b4)
inline constexpr uint32 LandscapeParamsSlot = 4;
inline constexpr uint32 LandscapeSplatMapSlot = 18;
inline constexpr uint32 LandscapeSplatSamplerSlot = 1;
inline constexpr uint32 LandscapeSplatMap2Slot = 19;
inline constexpr uint32 LandscapeExtraLayerSlotBase = 20;   // t20~t23 albedo, t24~t27 normal
inline constexpr int32  LandscapeExtraLayerCount = 8;

// UE ULandscapeComponent::HeightmapScaleBias와 같은 값 + 7단계 LOD용 조각 좌표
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
	int32 ComponentVerts = 64;      // 섹션 한 변 정점 수 (= 칸 + 1). 셰이더가 LOD m 칸 수 (Verts >> m) - 1을 구한다
	int32 LastLOD = 5;             // 마지막 LOD 번호 (= LOD 수 - 1)
	float Pad = 0.0f;
};
static_assert(sizeof(FLandscapeComponentConstants) % 16 == 0);

struct FLandscapeComponentParams
{
	FVector2 SectionBase;		//	LandScape 전체 기준일때의 현재 위치, 조각 단위로 위치를 계산하므로 Splat을 위해 누적한 값이 필요함 ex) 1024*1024 일때 (192,320)
	FVector2 InvTerrainQuads;	//  SectionBase와 곱해 전체 기준 UV를 구할때 사용, 전체 텍스쳐 크기의 역수
};
static_assert(sizeof(FLandscapeComponentParams) == 16, "FLandscapeComponentParams must match LandscapeParams (b4)");

// 공유 격자(정점·인덱스) + 하이트맵 아틀라스(BGRA8, 밉 6단계) + 조각 상수 + SplatMap. UE FLandscapeVertexFactory 대응.
// 컴포넌트마다 하나씩 가진다 (버퍼는 모두 같고, 아틀라스는 64조각이 같이 쓰고, 상수만 조각마다 다르다).
class FLandscapeVertexFactory : public FVertexFactory
{
public:
	void Init(FVertexBuffer* VB, FIndexBuffer* IB, FTexture2D* InHeightmap, FConstantBuffer* InComponentConstants,
		FStructuredBuffer* InLODValues, const FLandscapeComponentParams& Params = {});
	EVertexFactoryType GetType() const override { return EVertexFactoryType::Landscape; }
	void Bind() const override;

	void SetSplatMap(FTexture2D* InSplatmapTexture, int32 Index);

	void SetExtraLayer(int32 Index, FTexture2D* InTexture);

private:
	FTexture2D* HeightmapTexture = nullptr;        // 이 조각이 들어 있는 아틀라스 장 (소유는 액터의 FLandscapeHeightmapAtlas)
	FTexture2D* SplatmapTexture = nullptr;
	FTexture2D* Splatmap2Texture = nullptr;
	FTexture2D* ExtraLayerTextures[LandscapeExtraLayerCount] = {};
	FConstantBuffer* ComponentConstants = nullptr; // 아틀라스 안 위치 (ScaleBias) + LOD용 좌표 (b5). 소유는 프록시
	FStructuredBuffer* LODValues = nullptr;        // 모든 조각의 LOD 표 (t28). 소유는 액터의 FLandscapeRenderSystem
	TUniquePtr<FConstantBuffer> ParamsBuffer;      // Splat용 (b4)
};
