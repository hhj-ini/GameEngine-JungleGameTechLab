#include "EnginePCH.h"
#include "Landscape/LandscapeVertexFactory.h"
#include "Render/RenderCommand.h"
#include "Render/Texture2D.h"
#include "Render/Buffer.h"

void FLandscapeVertexFactory::Init(FVertexBuffer* VB, FIndexBuffer* IB, FTexture2D* InHeightmap, FConstantBuffer* InComponentConstants,
	FStructuredBuffer* InLODValues, const FLandscapeComponentParams& Params)
{
	VertexBuffer = VB;
	IndexBuffer = IB;
	HeightmapTexture = InHeightmap;
	ComponentConstants = InComponentConstants;
	LODValues = InLODValues;

	if (!ParamsBuffer)
		ParamsBuffer = RenderCommand::CreateConstantBuffer(sizeof(FLandscapeComponentParams));
	if (ParamsBuffer)
		RenderCommand::UpdateBufferData(ParamsBuffer.get(), &Params);
}

void FLandscapeVertexFactory::Bind() const
{
	FVertexFactory::Bind();
	// 정점 셰이더: 아틀라스(t17), 조각 상수(b5), LOD 표(t28), Splat 파라미터(b4)
	RenderCommand::BindShaderResource(LandscapeHeightmapSlot, HeightmapTexture, EShaderBindFlagBits::Vertex);
	RenderCommand::BindConstantBuffer(LandscapeComponentConstantsSlot, ComponentConstants, EShaderBindFlagBits::Vertex);
	RenderCommand::BindShaderResource(LandscapeLODValuesSlot, LODValues, EShaderBindFlagBits::Vertex);
	RenderCommand::BindConstantBuffer(LandscapeParamsSlot, ParamsBuffer.get(), EShaderBindFlagBits::Vertex);
	// 픽셀 셰이더: SplatMap(t18), 샘플러(s1)
	RenderCommand::BindShaderResource(LandscapeSplatMapSlot, SplatmapTexture, EShaderBindFlagBits::Pixel);
	RenderCommand::BindShaderResource(LandscapeSplatMap2Slot, Splatmap2Texture, EShaderBindFlagBits::Pixel);
	for (int32 i = 0; i < LandscapeExtraLayerCount; ++i)
	{
		RenderCommand::BindShaderResource(LandscapeExtraLayerSlotBase + i, ExtraLayerTextures[i], EShaderBindFlagBits::Pixel);	// SplatMap2에 대한 바인딩, 슬롯 한계로 뒤에 적용
	}
	RenderCommand::BindSamplerState(LandscapeSplatSamplerSlot, ESamplerState::LinearClamp, EShaderBindFlagBits::Pixel);
}

void FLandscapeVertexFactory::SetSplatMap(FTexture2D* InSplatmapTexture, int32 Index)
{
	if (Index == 1) SplatmapTexture = InSplatmapTexture;
	else Splatmap2Texture = InSplatmapTexture;
}

void FLandscapeVertexFactory::SetExtraLayer(int32 Index, FTexture2D* InTexture)
{
	if (Index >= 0 && Index < LandscapeExtraLayerCount)
		ExtraLayerTextures[Index] = InTexture;
}

