#include "EnginePCH.h"
#include "Landscape/LandscapeVertexFactory.h"
#include "Render/RenderCommand.h"
#include "Render/Texture2D.h"
#include "Render/Buffer.h"

void FLandscapeVertexFactory::Bind() const
{
	FVertexFactory::Bind();
	// VF_Landscape.hlsli의 LandscapeHeightmap(t17)과 LandscapeComponent(b5). 정점 셰이더만 읽는다.
	// 같은 장을 쓰는 조각끼리는 t17이 같고 b5만 바뀐다
	RenderCommand::BindShaderResource(LandscapeHeightmapSlot, HeightmapTexture, EShaderBindFlagBits::Vertex);
	RenderCommand::BindConstantBuffer(LandscapeComponentConstantsSlot, ComponentConstants, EShaderBindFlagBits::Vertex);
	// 7-3. 256조각이 모두 같은 LOD 표(t18)를 본다
	RenderCommand::BindShaderResource(LandscapeLODValuesSlot, LODValues, EShaderBindFlagBits::Vertex);
}
