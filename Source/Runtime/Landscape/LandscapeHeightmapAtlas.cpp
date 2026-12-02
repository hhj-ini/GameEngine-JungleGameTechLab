#include "EnginePCH.h"
#include "Landscape/LandscapeHeightmapAtlas.h"
#include "Render/Texture2D.h"
#include "Render/RenderCommand.h"
#include "Render/RenderDevice.h"

FLandscapeHeightmapAtlas::FLandscapeHeightmapAtlas(int32 InNumComponentsX, int32 InNumComponentsY, int32 InComponentVerts, int32 InNumLODs)
	: NumComponentsX(InNumComponentsX)
	, NumComponentsY(InNumComponentsY)
	, ComponentVerts(InComponentVerts)
	, NumLODs(InNumLODs)
	, ComponentsPerHeightmap(LandscapeMaxHeightmapTextureSize / InComponentVerts)   // 64 → 8, 256 → 2
{
	const int32 PerAtlas = ComponentsPerHeightmap;
	NumHeightmapsX = (NumComponentsX + PerAtlas - 1) / PerAtlas;
	NumHeightmapsY = (NumComponentsY + PerAtlas - 1) / PerAtlas;

	for (int32 i = 0;i < NumHeightmapsX * NumHeightmapsY;++i)
	{
		FTextureDesc Desc;
		Desc.Width = LandscapeMaxHeightmapTextureSize;
		Desc.Height = LandscapeMaxHeightmapTextureSize;
		Desc.MipLevels = NumLODs;   // 512 → 16 (조각 칸으로는 64 → 2). UE도 칸이 1칸 될 때까지만 만든다
		Desc.Format = ETextureFormat::B8G8R8A8_UNorm;
		Desc.BindFlags = ETextureBindFlags::ShaderResource;
		Desc.Usage = ETextureUsage::Default;

		TUniquePtr<FTexture2D> Texture = RenderCommand::CreateTexture2D(Desc, nullptr);
		if (!Texture || !Texture->GetRawPtr())
		{
			KRS_LOG(Warning, "Landscape: failed to create heightmap atlas page {}", i);
			Textures.Reset();   // IsValid() == false → 액터가 정리한다
			return;
		}
		Textures.Add(std::move(Texture));
	}
}

FLandscapeHeightmapAtlas::~FLandscapeHeightmapAtlas() = default;

int32 FLandscapeHeightmapAtlas::GetAtlasNumber(int32 CX, int32 CY) const
{
	const int32 HmX = CX / ComponentsPerHeightmap;
	const int32 HmY = CY / ComponentsPerHeightmap;
	return HmY * NumHeightmapsX + HmX;
}

FLandscapeHeightmapSlot FLandscapeHeightmapAtlas::GetSlot(int32 CX, int32 CY) const
{
	FLandscapeHeightmapSlot Slot;
	if (!IsValid() || CX < 0 || CY < 0 || CX >= NumComponentsX || CY >= NumComponentsY)
		return Slot;   // Texture == nullptr

	// UE: HeightmapOffsetX = (ComponentX - ComponentsPerHeightmap * HmX) * 조각 정점 수  (= 나머지 × 64)
	Slot.Texture = Textures[GetAtlasNumber(CX, CY)].get();
	Slot.OffsetX = (CX % ComponentsPerHeightmap) * ComponentVerts;
	Slot.OffsetY = (CY % ComponentsPerHeightmap) * ComponentVerts;
	return Slot;
}

bool FLandscapeHeightmapAtlas::UploadComponent(int32 CX, int32 CY, const TArray<TArray<uint8>>& Mips) const
{
	const FLandscapeHeightmapSlot Slot = GetSlot(CX, CY);
	if (!Slot.Texture || !Slot.Texture->GetRawPtr() || Mips.Num() != NumLODs)
		return false;

	ID3D11DeviceContext* Context = FRenderDevice::Get()->GetContext();
	for (int32 Mip = 0; Mip < NumLODs; ++Mip)
	{
		// 밉이 하나 내려가면 장도 512 → 256 → 128로 줄어드니 칸 시작과 크기를 같이 반으로 나눈다
		// (7,4) 밉0: (448,256) 64x64,  밉1: (224,128) 32x32,  밉2: (112,64) 16x16
		const int32 Size = ComponentVerts >> Mip;
		if (Mips[Mip].Num() != Size * Size * 4)
			return false;

		D3D11_BOX Box;
		Box.left   = static_cast<UINT>(Slot.OffsetX >> Mip);
		Box.top    = static_cast<UINT>(Slot.OffsetY >> Mip);
		Box.right  = Box.left + static_cast<UINT>(Size);   // 끝은 포함하지 않는다 (+64, +63 아님)
		Box.bottom = Box.top + static_cast<UINT>(Size);
		Box.front  = 0;
		Box.back   = 1;

		// 서브리소스 번호 = 밉 번호 (배열이 아닌 텍스처 1장이므로)
		// RowPitch = 올리는 데이터(조각 밉)의 한 줄 바이트. 장 폭(512)이 아니다
		Context->UpdateSubresource(Slot.Texture->GetRawPtr(), static_cast<UINT>(Mip), &Box,
			Mips[Mip].GetData(), static_cast<UINT>(Size * 4), 0);
	}
	return true;
}
