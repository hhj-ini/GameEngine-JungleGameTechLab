#include "EnginePCH.h"
#include "Landscape/LandscapeRender.h"
#include "Landscape/LandscapeActor.h"
#include "Landscape/LandscapeComponent.h"
#include "Landscape/LandscapeSharedBuffers.h"
#include "Landscape/LandscapeHeightmapAtlas.h"
#include "Landscape/LandscapeStats.h"
#include "Landscape/LandscapeRenderSystem.h"
#include "Render/Texture2D.h"
#include "Render/RenderCommand.h"
#include "Render/Buffer.h"
#include "Render/RenderDevice.h"
#include "Render/Material.h"
#include "Asset/AssetManager.h"
#include <algorithm>
#include <cmath>

FLandscapeComponentSceneProxy::FLandscapeComponentSceneProxy(ULandscapeComponent* InComponent)
	: FPrimitiveSceneProxy(InComponent)
{
	++LiveCount;
	FLandscapeStats::AddProxy();
}

FLandscapeComponentSceneProxy::~FLandscapeComponentSceneProxy()
{
	--LiveCount;
	FLandscapeStats::RemoveProxy();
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
	// 법선이 월드 비율로 구워져 있으므로 CellSize·HeightScale이 바뀌어도 다시 굽는다
	const FTerrainData& Data = LandscapeActor->GetTerrainData();
	// Blend Range(UE LODBlendRange)의 역수. 셰이더는 가장자리 이 비율의 띠에서만 이웃 LOD와 섞는다 (0.1 → 10)
	const float InvLODBlendRange = 1.0f / (std::max)(LandscapeActor->LODBlendRange, 0.01f);
	if (VertexFactory.IsValid() && SharedBuffers == LandscapeActor->GetSharedBuffers()
		&& HeightmapAtlas == LandscapeActor->GetHeightmapAtlas()
		&& RenderSystem == LandscapeActor->GetRenderSystem()
		&& BuiltBaseX == Component->SectionBaseX && BuiltBaseY == Component->SectionBaseY
		&& BuiltCellSize == Data.CellSize && BuiltHeightScale == Data.HeightScale
		&& BuiltNormalMapRevision == LandscapeActor->GetNormalMapRevision())
	{
		// 굽은 것은 그대로다. Blend Range만 바뀌었으면 cbuffer만 다시 올린다
		if (ComponentConstants && BuiltConstants.InvLODBlendRange != InvLODBlendRange)
		{
			BuiltConstants.InvLODBlendRange = InvLODBlendRange;
			RenderCommand::UpdateBufferData(ComponentConstants.get(), &BuiltConstants);
		}
		return;
	}

	RenderSystem = LandscapeActor->GetRenderSystem();
	SharedBuffers = LandscapeActor->GetSharedBuffers();
	HeightmapAtlas = LandscapeActor->GetHeightmapAtlas();
	VertexFactory.Init(nullptr, nullptr, nullptr, nullptr, nullptr);   // 굽기에 실패하면 그리지 않도록 먼저 비운다
	if (!SharedBuffers || !SharedBuffers->IsValid() || !HeightmapAtlas || !HeightmapAtlas->IsValid()
		|| !RenderSystem || !RenderSystem->IsValid())
		return;

	// SectionBase는 정점 번호, 조각 번호 = SectionBase / 섹션 칸 수.  (441, 252) / 63 → (7, 4) → 0번 장 (448, 256) 칸
	const int32 Quads = SharedBuffers->GetComponentQuads();
	const int32 CX = Component->SectionBaseX / Quads;
	const int32 CY = Component->SectionBaseY / Quads;
	const FLandscapeHeightmapSlot Slot = HeightmapAtlas->GetSlot(CX, CY);
	if (!Slot.Texture)
		return;

	if (!BakeHeightmap(*Component, *LandscapeActor, Data, CX, CY))
		return;

	// 4단계: UE HeightmapScaleBias와 같은 값 (LandscapeEdit.cpp: 1/SizeU, 1/SizeV, OffsetX/SizeU, OffsetY/SizeV)
	// (7, 4) → (1/512, 1/512, 448/512, 256/512) = (0.00195, 0.00195, 0.875, 0.5)
	if (!ComponentConstants)
		ComponentConstants = RenderCommand::CreateConstantBuffer(sizeof(FLandscapeComponentConstants));
	if (!ComponentConstants)
		return;
	const float AtlasSize = static_cast<float>(LandscapeMaxHeightmapTextureSize);
	FLandscapeComponentConstants Constants;
	Constants.HeightmapScaleBias = FVector4(1.0f / AtlasSize, 1.0f / AtlasSize,
		static_cast<float>(Slot.OffsetX) / AtlasSize, static_cast<float>(Slot.OffsetY) / AtlasSize);
	// 7-3. LOD 표에서 나와 이웃을 찾을 좌표 (InvLODBlendRange는 기본값 10)
	Constants.ComponentX = CX;
	Constants.ComponentY = CY;
	Constants.NumComponentsX = RenderSystem->GetNumComponentsX();
	Constants.NumComponentsY = RenderSystem->GetNumComponentsY();
	// 섹션 크기. 셰이더가 LOD m 격자를 펴고 마지막 LOD를 알 수 있도록 (63칸 → 64, 5)
	Constants.ComponentVerts = SharedBuffers->GetComponentVerts();
	Constants.LastLOD = SharedBuffers->GetNumLODs() - 1;
	Constants.InvLODBlendRange = InvLODBlendRange;
	RenderCommand::UpdateBufferData(ComponentConstants.get(), &Constants);
	BuiltConstants = Constants;

	FLandscapeComponentParams Params;	// Splat용 Parameter 세팅
	Params.SectionBase = FVector2(Component->SectionBaseX, Component->SectionBaseY);
	Params.InvTerrainQuads = FVector2(1.0f / (Data.SizeX - 1), 1.0f / (Data.SizeY - 1));

	VertexFactory.Init(SharedBuffers->GetVertexBuffer(), SharedBuffers->GetIndexBuffer(), Slot.Texture, ComponentConstants.get(),
		RenderSystem->GetLODBuffer(), Params);
	BuiltBaseX = Component->SectionBaseX;
	BuiltBaseY = Component->SectionBaseY;
	BuiltCellSize = Data.CellSize;
	BuiltHeightScale = Data.HeightScale;
	BuiltNormalMapRevision = LandscapeActor->GetNormalMapRevision();
}

namespace
{
	// 격자 좌표 (GX, GY)의 높이 (0~1). 정수가 아니면 그 칸의 삼각형 평면으로 보간한다.
	// 대각선(V00-V11)이 FTerrainData::GetHeight·공유 인덱스 버퍼와 같아야
	// 거친 밉의 점이 LOD0 메시 표면 위에 정확히 놓인다
	float SampleHeight01(const FTerrainData& Data, float GX, float GY)
	{
		GX = std::clamp(GX, 0.0f, static_cast<float>(Data.SizeX - 1));
		GY = std::clamp(GY, 0.0f, static_cast<float>(Data.SizeY - 1));

		const int32 IX = (std::min)(static_cast<int32>(GX), Data.SizeX - 2);
		const int32 IY = (std::min)(static_cast<int32>(GY), Data.SizeY - 2);
		const float FX = GX - IX;
		const float FY = GY - IY;

		auto H = [&](int32 X, int32 Y) { return Data.Heights[Y * Data.SizeX + X] / 65535.0f; };
		const float H00 = H(IX, IY);
		const float H10 = H(IX + 1, IY);
		const float H01 = H(IX, IY + 1);
		const float H11 = H(IX + 1, IY + 1);

		if (FX >= FY)
			return H00 + FX * (H10 - H00) + FY * (H11 - H10);   // 삼각형 A (V00, V10, V11)
		return H00 + FY * (H01 - H00) + FX * (H11 - H01);       // 삼각형 B (V00, V11, V01)
	}

	uint8 EncodeUNorm8(float Value01)
	{
		return static_cast<uint8>(std::clamp(Value01, 0.0f, 1.0f) * 255.0f + 0.5f);
	}

	// LOD 번호(0 ~ LandscapeMaxNumLODs-1) → 디버그 색. UE GEngine->LODColorationColors 대응
	FVector4 GetLandscapeLODColor(int32 LOD)
	{
		// UE BaseEngine.ini LODColorationColors 순서: 흰, 빨강, 초록, 파랑, 노랑, 자홍
		// 127·255칸 섹션은 LOD가 7·8단계라 청록, 주황을 더한다
		static const FVector4 Colors[LandscapeMaxNumLODs] =
		{
			FVector4(1.0f, 1.0f, 1.0f, 1.0f),
			FVector4(1.0f, 0.0f, 0.0f, 1.0f),
			FVector4(0.0f, 1.0f, 0.0f, 1.0f),
			FVector4(0.0f, 0.0f, 1.0f, 1.0f),
			FVector4(1.0f, 1.0f, 0.0f, 1.0f),
			FVector4(1.0f, 0.0f, 1.0f, 1.0f),
			FVector4(0.0f, 1.0f, 1.0f, 1.0f),
			FVector4(1.0f, 0.5f, 0.0f, 1.0f),
		};
		return Colors[std::clamp(LOD, 0, LandscapeMaxNumLODs - 1)];
	}

	// UE LevelColorationUnlitMaterial + FColoredMaterialRenderProxy 대응.
	// 색만 다른 Unlit 머티리얼을 LOD마다 한 번 만들어 둔다
	UMaterial* GetLandscapeLODMaterial(int32 LOD)
	{
		static UMaterial* Materials[LandscapeMaxNumLODs] = {};
		UMaterial*& LODMaterial = Materials[std::clamp(LOD, 0, LandscapeMaxNumLODs - 1)];
		if (!LODMaterial)
		{
			LODMaterial = UMaterial::CreateInstance(UAssetManager::GetAssetByPath<UMaterial>("DefaultMaterial"));
			if (!LODMaterial)
				return nullptr;
			LODMaterial->ShadingModel = EMaterialShadingModel::Unlit;
			LODMaterial->BaseColor = GetLandscapeLODColor(LOD);
			// 지형 분기는 t0~t3을 레이어 색으로 섞는다. 넷 다 흰색이면 결과가 BaseColor 그대로다
			UTexture2D* White = UAssetManager::GetAssetByPath<UTexture2D>("WhiteTexture");
			LODMaterial->Textures.Reset();
			for (int32 Layer = 0; Layer < 4; ++Layer)
				LODMaterial->Textures.Add(White);
		}
		return LODMaterial;
	}
}

bool FLandscapeComponentSceneProxy::BakeHeightmap(const ULandscapeComponent& Component, const ALandscapeActor& LandscapeActor, const FTerrainData& Data, int32 CX, int32 CY)
{
	// CellSize 드래그 중 다시 굽기가 얼마나 드는지 stat landscape에서 본다
	SCOPE_CYCLE_COUNTER(LandscapeCycleStats::STAT_LandscapeBakeHeightmap);

	// 정점 64x64 = 텍셀 64x64. 테두리가 없다: 법선을 CPU에서 옆 조각까지 보고 구워 넣기 때문이다.
	// 아틀라스 안에서 조각 칸끼리 맞닿아 있지만, 셰이더가 필터 없이 Load로 자기 칸만 읽으므로 섞이지 않는다.
	// UE와 같은 BGRA8 배치 (셰이더에서 .r .g .b .a로 읽는 이름 기준)
	//   R = 높이 상위 8bit
	//   G = 높이 하위 8bit      → 셰이더가 R*256 + G로 16bit 높이를 되살린다
	//   B = 월드 법선 X * 0.5 + 0.5
	//   A = 월드 법선 Y * 0.5 + 0.5  (Z는 셰이더가 sqrt(1 - X² - Y²)로 구한다)
	// 법선은 월드 비율(CellSize, HeightScale)로 굽는다. 그래서 두 값이 바뀌면 다시 구워야 한다
	// 섹션 크기는 공유 버퍼가 알고 있다 (63칸 → 정점 64, 밉 6장)
	const int32 Size0 = SharedBuffers->GetComponentVerts();
	const int32 NumMips = SharedBuffers->GetNumLODs();
	const float Quads = static_cast<float>(SharedBuffers->GetComponentQuads());
	// 높이(0~1) 기울기 → 월드 기울기. 칸 1개(CellSize cm) 갈 때 몇 cm 오르는가
	const float SlopeScale = Data.HeightScale / Data.CellSize;

	TArray<TArray<uint8>> Mips;
	Mips.SetNum(NumMips);

	for (int32 Mip = 0; Mip < NumMips; ++Mip)
	{
		const int32 Size = Size0 >> Mip;                 // 64, 32, 16, 8, 4, 2
		const float Step = Quads / (Size - 1);           // 이 밉 텍셀 사이 = LOD0 칸 1, 2.03, 4.2, 9, 21, 63
		TArray<uint8>& Texels = Mips[Mip];
		Texels.SetNum(Size * Size * 4);

		for (int32 TY = 0; TY < Size; ++TY)
		{
			for (int32 TX = 0; TX < Size; ++TX)
			{
				// 이 텍셀이 맡는 정점의 맵 전체 격자 좌표. 7단계 LOD k 격자의 정점 위치와 같다
				const float GX = Component.SectionBaseX + TX * Step;
				const float GY = Component.SectionBaseY + TY * Step;

				const float H = SampleHeight01(Data, GX, GY);
				const float MaxX = static_cast<float>(Data.SizeX - 1);
				const float MaxY = static_cast<float>(Data.SizeY - 1);

				// 노말맵이 있으면 그 값을 그대로 굽는다 (정점 위치의 UV에서 쌍선형)
				float UnitNX = 0.0f;
				float UnitNY = 0.0f;
				if (!LandscapeActor.SampleNormalMap(GX / MaxX, GY / MaxY, UnitNX, UnitNY))
				{
					// 중앙 차분. 간격 = 이 밉의 텍셀 간격 (거친 LOD일수록 넓게 보아 평균 경사가 된다).
					// 맵 끝에서는 안쪽 한쪽만 보도록 실제 거리로 나눈다
					const float XL = (std::max)(GX - Step, 0.0f), XR = (std::min)(GX + Step, MaxX);
					const float YD = (std::max)(GY - Step, 0.0f), YU = (std::min)(GY + Step, MaxY);
					const float DhDx = (SampleHeight01(Data, XR, GY) - SampleHeight01(Data, XL, GY)) / (std::max)(XR - XL, 1e-4f);
					const float DhDy = (SampleHeight01(Data, GX, YU) - SampleHeight01(Data, GX, YD)) / (std::max)(YU - YD, 1e-4f);

					// 월드 법선 (액터 회전 0 기준). (-dZ/dX, -dZ/dY, 1)을 정규화
					const float NX = -DhDx * SlopeScale;
					const float NY = -DhDy * SlopeScale;
					const float InvLen = 1.0f / std::sqrt(NX * NX + NY * NY + 1.0f);
					UnitNX = NX * InvLen;
					UnitNY = NY * InvLen;
				}

				const uint32 H16 = static_cast<uint32>(std::clamp(H, 0.0f, 1.0f) * 65535.0f + 0.5f);

				// B8G8R8A8은 메모리 순서가 B, G, R, A다
				uint8* Out = &Texels[(TY * Size + TX) * 4];
				Out[0] = EncodeUNorm8(UnitNX * 0.5f + 0.5f);        // B
				Out[1] = static_cast<uint8>(H16 & 0xFF);             // G = 높이 하위
				Out[2] = static_cast<uint8>(H16 >> 8);               // R = 높이 상위
				Out[3] = EncodeUNorm8(UnitNY * 0.5f + 0.5f);        // A
			}
		}
	}

	// 3단계: 아틀라스의 자기 칸에 밉마다 쓴다 (장 텍스처는 2단계에서 비워서 Default로 만들어 두었다)
	if (!HeightmapAtlas->UploadComponent(CX, CY, Mips))
	{
		KRS_LOG(Warning, "Landscape: atlas upload failed for component ({},{})", CX, CY);
		return false;
	}
	return true;
}

void FLandscapeComponentSceneProxy::GetDynamicMeshElements(FRenderQueue& Queue, const FViewContext& View)
{
	if (!VertexFactory.IsValid() || !Material || !SharedBuffers)
		return;

	// 메인 뷰와 그림자 패스가 둘 다 여기로 온다. 그림자 패스(MeshPassProcessor)는 빈 FViewContext()를 넘긴다
	const bool bMainView = View.Width > 0 && View.Height > 0;

	// 7-3. 이 조각의 정수 LOD → 공유 IB 안 구간 선택 (UE: IndexBuffers[LOD] 대신 한 IB의 구간)
	int32 LOD = 0;
	if (RenderSystem && RenderSystem->IsValid())
	{
		// 256개 프록시가 다 부르지만 카메라가 그대로면 첫 번째 이후는 바로 돌아온다.
		// 그림자 패스는 직전 메인 뷰의 결과를 그대로 쓴다
		if (bMainView)
			RenderSystem->UpdateForView(View);

		const int32 CX = BuiltBaseX / SharedBuffers->GetComponentQuads();
		const int32 CY = BuiltBaseY / SharedBuffers->GetComponentQuads();
		const float LODValue = RenderSystem->GetLOD(CX, CY);   // 소수부는 7-5에서 셰이더가 morph로 쓴다
		LOD = std::clamp(static_cast<int32>(LODValue), 0, SharedBuffers->GetNumLODs() - 1);
	}

	// 조각 하나 = 드로우 1개
	FRenderPacket& Packet = Queue.AddDefaulted_GetRef();
	Packet.Proxy = this;                 // 월드 행렬은 MeshPassProcessor가 Proxy->GetLocalToWorld()로 읽는다
	Packet.VertexFactory = &VertexFactory;
	Packet.Material = Material;
	// 랜드스케이프 LOD 뷰 모드: 메인 뷰만 LOD 색 머티리얼로 바꾼다 (그림자 패스는 원래 머티리얼)
	if (bMainView && View.bVisualizeLandscapeLOD)
	{
		if (UMaterial* LODMaterial = GetLandscapeLODMaterial(LOD))
			Packet.Material = LODMaterial;
	}
	Packet.StartIndex = SharedBuffers->GetLODStartIndex(LOD);
	Packet.IndexCount = SharedBuffers->GetLODIndexCount(LOD);

	if (bMainView)
		FLandscapeStats::AddMainDraw(LOD, Packet.IndexCount / 3);
	else
		FLandscapeStats::AddShadowDraw();
}
