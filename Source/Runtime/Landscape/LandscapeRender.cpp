#include "EnginePCH.h"
#include "Landscape/LandscapeRender.h"
#include "Landscape/LandscapeActor.h"
#include "Landscape/LandscapeComponent.h"
#include "Landscape/LandscapeSharedBuffers.h"
#include "Render/Texture2D.h"
#include "Render/RenderCommand.h"
#include "Render/Material.h"
#include "Asset/AssetManager.h"
#include <algorithm>

FLandscapeComponentSceneProxy::FLandscapeComponentSceneProxy(ULandscapeComponent* InComponent)
	: FPrimitiveSceneProxy(InComponent)
{
	++LiveCount;
}

FLandscapeComponentSceneProxy::~FLandscapeComponentSceneProxy()
{
	--LiveCount;
}

void FLandscapeComponentSceneProxy::UpdateRenderState()
{
	// 부모는 StaticMesh 렌더 상태를 만들므로 부르지 않는다 (ParticleSystemSceneProxy와 같다)
	UpdateCommonFlags();

	// 그림자 패스는 RenderState가 있는 프록시만 본다. 섹션은 비워 두고 GetDynamicMeshElements로 그린다
	RenderState = std::make_shared<FMeshRenderState>();

	const ULandscapeComponent* Component = static_cast<const ULandscapeComponent*>(GetComponent());
	Material = Component->GetLandscapeMaterial();	// Component 기준으로 Material 세팅

	const ALandscapeActor* LandscapeActor = Component->GetLandscapeActor();
	if (!LandscapeActor || Component->SectionBaseX < 0 || Component->SectionBaseY < 0)
		return;   // AddComponent 직후, 아직 배치 전

	FTexture2D* SplatResource1 = LandscapeActor->SplatMap ? LandscapeActor->SplatMap->GetResource() : nullptr;	// Splat 첫번째 맵 Factory에 세팅
	FTexture2D* SplatResource2 = LandscapeActor->SplatMap2 ? LandscapeActor->SplatMap2->GetResource() : nullptr;	// Splat 두번째 맵 Factory에 세팅
	VertexFactory.SetSplatMap(SplatResource1,1);
	VertexFactory.SetSplatMap(SplatResource2,2);

	// 머티리얼 Textures[8~15] = 레이어 4~7 (albedo 4장, normal 4장). 범위 밖이면 GetTexture가 nullptr
	for (int32 i = 0; i < LandscapeExtraLayerCount; ++i)
	{
		UTexture2D* Tex = Material ? Material->GetTexture(8 + i) : nullptr;
		VertexFactory.SetExtraLayer(i, Tex ? Tex->GetResource() : nullptr);
	}

	// 같은 조각을 이미 만들었으면 다시 만들지 않는다
	if (HeightTexture && SharedBuffers == LandscapeActor->GetSharedBuffers()
		&& BuiltBaseX == Component->SectionBaseX && BuiltBaseY == Component->SectionBaseY)
		return;

	SharedBuffers = LandscapeActor->GetSharedBuffers();
	if (!SharedBuffers || !SharedBuffers->IsValid())
		return;

	BuildHeightTexture(*Component, LandscapeActor->GetTerrainData());
	if (!HeightTexture)
		return;

	const FTerrainData& Data = LandscapeActor->GetTerrainData();

	FLandscapeComponentParams Params;	// Splat용 Parameter 세팅
	Params.SectionBase = FVector2(Component->SectionBaseX, Component->SectionBaseY);
	Params.InvTerrainQuads = FVector2(1.0f / (Data.SizeX - 1), 1.0f / (Data.SizeY - 1));

	VertexFactory.Init(SharedBuffers->GetVertexBuffer(), SharedBuffers->GetIndexBuffer(), HeightTexture.get(), Params);
	BuiltBaseX = Component->SectionBaseX;
	BuiltBaseY = Component->SectionBaseY;
}

void FLandscapeComponentSceneProxy::BuildHeightTexture(const ULandscapeComponent& Component, const FTerrainData& Data)
{
	// 정점 65x65에 테두리 1칸씩 붙여 67x67.
	// 셰이더가 법선을 구할 때 옆 조각의 높이까지 봐야 조각 경계에서 조명이 끊기지 않는다
	const int32 Size = LandscapeComponentQuads + 3;

	TArray<uint16> Texels;
	Texels.SetNum(Size * Size);
	for (int32 TY = 0; TY < Size; ++TY)
	{
		for (int32 TX = 0; TX < Size; ++TX)
		{
			// 텍셀 (1,1)이 이 조각의 정점 (0,0). 맵 바깥은 가장자리 값으로 채운다
			const int32 IX = std::clamp(Component.SectionBaseX + TX - 1, 0, Data.SizeX - 1);
			const int32 IY = std::clamp(Component.SectionBaseY + TY - 1, 0, Data.SizeY - 1);
			Texels[TY * Size + TX] = Data.Heights[IY * Data.SizeX + IX];
		}
	}

	FTextureDesc Desc;
	Desc.Width = Size;
	Desc.Height = Size;
	Desc.MipLevels = 1;
	Desc.Format = ETextureFormat::R16_UNorm;          // 셰이더에서 0~1 실수로 읽힌다
	Desc.BindFlags = ETextureBindFlags::ShaderResource;
	Desc.Usage = ETextureUsage::Immutable;            // 만든 뒤 바꾸지 않는다
	HeightTexture = RenderCommand::CreateTexture2D(Desc, Texels.GetData());
}

void FLandscapeComponentSceneProxy::GetDynamicMeshElements(FRenderQueue& Queue, const FViewContext& View)
{
	if (!VertexFactory.IsValid() || !HeightTexture || !Material || !SharedBuffers)
		return;

	// 조각 하나 = 드로우 1개. 4단계는 LOD0 전체(64x64칸 = 8192 삼각형)를 그린다
	FRenderPacket& Packet = Queue.AddDefaulted_GetRef();
	Packet.Proxy = this;                 // 월드 행렬은 MeshPassProcessor가 Proxy->GetLocalToWorld()로 읽는다
	Packet.VertexFactory = &VertexFactory;
	Packet.Material = Material;
	Packet.StartIndex = 0;
	Packet.IndexCount = SharedBuffers->GetIndexCount();
}
