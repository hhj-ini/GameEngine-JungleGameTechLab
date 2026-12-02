#include "EnginePCH.h"
#include "Landscape/LandscapeVertexFactory.h"
#include "Render/RenderCommand.h"
#include "Render/Texture2D.h"

void FLandscapeVertexFactory::Init(FVertexBuffer* VB, FIndexBuffer* IB, FTexture2D* InHeightmap, const FLandscapeComponentParams& Parameter)
{
	VertexBuffer = VB;
	IndexBuffer = IB;
	HeightmapTexture = InHeightmap;

	if (!ParamsBuffer)
		ParamsBuffer = RenderCommand::CreateConstantBuffer(sizeof(FLandscapeComponentParams));
	if (ParamsBuffer)
		RenderCommand::UpdateBufferData(ParamsBuffer.get(), &Parameter);
}

void FLandscapeVertexFactory::Bind() const
{
	FVertexFactory::Bind();
	RenderCommand::BindShaderResource(LandscapeHeightmapSlot, HeightmapTexture, EShaderBindFlagBits::Vertex);
	RenderCommand::BindShaderResource(LandscapeSplatMapSlot, SplatmapTexture, EShaderBindFlagBits::Pixel);
	RenderCommand::BindShaderResource(LandscapeSplatMap2Slot, Splatmap2Texture, EShaderBindFlagBits::Pixel);
	for (int32 i = 0; i < LandscapeExtraLayerCount; ++i)
	{
		RenderCommand::BindShaderResource(LandscapeExtraLayerSlotBase + i, ExtraLayerTextures[i], EShaderBindFlagBits::Pixel);	// SplatMap2에 대한 바인딩, 슬롯 한계로 뒤에 적용
	}
	RenderCommand::BindSamplerState(LandscapeSplatSamplerSlot, ESamplerState::LinearClamp, EShaderBindFlagBits::Pixel);
	RenderCommand::BindConstantBuffer(LandscapeParamsSlot, ParamsBuffer.get(), EShaderBindFlagBits::Vertex);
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

