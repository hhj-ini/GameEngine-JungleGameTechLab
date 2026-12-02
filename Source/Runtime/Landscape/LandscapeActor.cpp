#include "EnginePCH.h"
#include "Landscape/LandscapeActor.h"
#include "Landscape/LandscapeComponent.h"
#include "Landscape/LandscapeCollisionComponent.h"
#include "Landscape/LandscapeSharedBuffers.h"
#include "Landscape/LandscapeHeightmapAtlas.h"
#include "Landscape/LandscapeRenderSystem.h"
#include "Asset/AssetManager.h"
#include "Asset/LandscapeHeightmap.h"
#include "Asset/AssetUtils.h"
#include "stb_image.h"   // 구현(STB_IMAGE_IMPLEMENTATION)은 ImageLoader.cpp에 있다
#include "UObject/Property.h"
#include "Serialization/StructuredArchiveSlots.h"
#include <algorithm>
#include <cmath>
#include <memory>

namespace
{
	// 노말맵 PNG를 읽어 X·Y 두 채널만 남긴다.
	// 같은 경로는 한 번만 푼다: 에디터 액터와 PIE 복제본이 같은 메모리를 쓰고, 아무도 안 쓰면 풀린다 (weak_ptr)
	TSharedPtr<FLandscapeNormalMapPixels> LoadNormalMapPixels(const FString& Path)
	{
		static TMap<FString, std::weak_ptr<FLandscapeNormalMapPixels>> Cache;
		const FString Key = FAssetUtils::GetAssetKey(Path);
		if (std::weak_ptr<FLandscapeNormalMapPixels>* Found = Cache.Find(Key))
		{
			if (TSharedPtr<FLandscapeNormalMapPixels> Alive = Found->lock())
				return Alive;
		}

		const FString FilePath = FAssetUtils::ResolveAssetFilePath(Path);
		const FString& OpenPath = FilePath.empty() ? Path : FilePath;

		int W = 0, H = 0, Channels = 0;
		// 4채널로 펼쳐 받는다. 회색+알파(2채널) PNG는 R=G=B=회색, A=알파가 된다
		stbi_uc* Pixels = stbi_load(OpenPath.c_str(), &W, &H, &Channels, 4);
		if (!Pixels)
		{
			KRS_LOG(Warning, "Landscape: failed to load normal map {} ({})", Path, stbi_failure_reason());
			return nullptr;
		}
		if (Channels == 1)
		{
			KRS_LOG(Warning, "Landscape: normal map {} has 1 channel. X and Y will be the same value", Path);
		}

		const int32 YChannel = (Channels == 2) ? 3 : 1;   // 회색+알파면 Y = 알파, 아니면 Y = G
		TSharedPtr<FLandscapeNormalMapPixels> Data = std::make_shared<FLandscapeNormalMapPixels>();
		Data->Width = W;
		Data->Height = H;
		Data->XY.SetNum(W * H * 2);
		for (int32 Index = 0; Index < W * H; ++Index)
		{
			Data->XY[Index * 2 + 0] = Pixels[Index * 4 + 0];
			Data->XY[Index * 2 + 1] = Pixels[Index * 4 + YChannel];
		}
		stbi_image_free(Pixels);   // stb가 malloc한 메모리라 직접 해제

		KRS_LOG(Info, "Landscape normal map {}: {}x{} (ch {})", Path, W, H, Channels);
		Cache[Key] = Data;
		return Data;
	}

	constexpr int32 NumLandscapeSectionSizes = sizeof(LandscapeSectionSizes) / sizeof(LandscapeSectionSizes[0]);

	// 이 하이트맵에 쓸 수 있는 섹션 크기인가 (UE import 규칙)
	// 1. 허용 목록(2^n - 1)에 있다  2. (크기 - 1)이 나누어떨어진다  3. 한 축 컴포넌트 32개 이하
	bool IsValidSectionSize(int32 Quads, int32 SizeX, int32 SizeY)
	{
		bool bListed = false;
		for (int32 Index = 0; Index < NumLandscapeSectionSizes; ++Index)
			bListed |= (LandscapeSectionSizes[Index] == Quads);
		if (!bListed || SizeX < 2 || SizeY < 2)
			return false;

		const int32 QuadsX = SizeX - 1;
		const int32 QuadsY = SizeY - 1;
		return QuadsX % Quads == 0 && QuadsY % Quads == 0
			&& QuadsX / Quads <= LandscapeMaxComponentsPerAxis
			&& QuadsY / Quads <= LandscapeMaxComponentsPerAxis;
	}

	// 쓸 수 있는 값 중 가장 큰 섹션. 없으면 0 (UE ChooseBestComponentSizeForImport처럼 큰 값부터 본다)
	int32 ChooseSectionSize(int32 SizeX, int32 SizeY)
	{
		for (int32 Index = NumLandscapeSectionSizes - 1; Index >= 0; --Index)
		{
			if (IsValidSectionSize(LandscapeSectionSizes[Index], SizeX, SizeY))
				return LandscapeSectionSizes[Index];
		}
		return 0;
	}

	// 로그용. 이 하이트맵에 쓸 수 있는 값 목록 (1009 → "63")
	FString ListValidSectionSizes(int32 SizeX, int32 SizeY)
	{
		FString List;
		for (int32 Index = 0; Index < NumLandscapeSectionSizes; ++Index)
		{
			if (!IsValidSectionSize(LandscapeSectionSizes[Index], SizeX, SizeY))
				continue;
			if (!List.empty())
				List += ", ";
			List += std::to_string(LandscapeSectionSizes[Index]);
		}
		return List.empty() ? FString("none") : List;
	}
}

const FTerrainData& ALandscapeActor::GetTerrainData() const
{
	// 에디터에서 액터를 옮겨도 질의 결과가 따라가게 한다
	TerrainData.Origin = GetActorLocation();

	// FTerrainData는 위치만 안다. 액터를 돌리거나 늘리면 화면의 지형과 B/C/D가 묻는 높이가 어긋난다.
	// 엔진에 bAbsoluteRotation/Scale이 선언만 있고 쓰이지 않아 막을 수 없으므로 경고만 한 번 낸다
	const FRotator Rotation = GetActorRotation();
	const FVector Scale = GetActorScale3D();
	const bool bIdentity =
		std::abs(Rotation.Pitch) < 0.01f && std::abs(Rotation.Yaw) < 0.01f && std::abs(Rotation.Roll) < 0.01f &&
		std::abs(Scale.X - 1.0f) < 0.001f && std::abs(Scale.Y - 1.0f) < 0.001f && std::abs(Scale.Z - 1.0f) < 0.001f;
	if (!bIdentity && !bWarnedTransform)
	{
		KRS_LOG(Warning, "Landscape: actor rotation/scale is ignored by height queries. "
			"Keep rotation 0 and scale 1, use CellSize/HeightScale instead");
	}
	bWarnedTransform = !bIdentity;   // 다시 0·1로 돌려 놓으면 다음 번에 또 알린다
	return TerrainData;
}

void ALandscapeActor::BuildLandscape()
{
	if (!GetWorld())
		return;

	// 0. 0 이하 값은 쓸 수 없다 (스케일 0 행렬). 마지막 유효값으로 되돌린다
	if (CellSize <= 0.0f)
		CellSize = AppliedCellSize;
	if (HeightScale <= 0.0f)
		HeightScale = AppliedHeightScale;

	// 1. 에셋. 칸이 비었으면 지형도 없다
	if (!HeightmapTexture)
	{
		ReleaseLandscape();
		return;
	}
	// 칸의 텍스처는 8비트라 높이로 쓰지 않는다. 같은 PNG를 16비트로 다시 읽는다 (AssetManager가 캐시한다)
	const FString HeightmapFile = HeightmapTexture->GetPath();
	ULandscapeHeightmap* HeightmapAsset = UAssetManager::LoadLandscapeHeightmap(HeightmapFile);
	if (!HeightmapAsset)
	{
		ReleaseLandscape();
		return;
	}

	// 2. 이 액터의 FTerrainData
	TerrainData = HeightmapAsset->Data;
	TerrainData.CellSize = CellSize;
	TerrainData.HeightScale = HeightScale;
	TerrainData.Origin = GetActorLocation();
	AppliedCellSize = CellSize;
	AppliedHeightScale = HeightScale;
	// 노말맵은 6단계에서 조각을 다시 굽기 전에 읽어 둔다
	UpdateNormalMapData();

	// 2-1. 섹션 크기. 이 하이트맵에 못 쓰는 값이면 쓸 수 있는 가장 큰 값으로 바꾼다 (UE import 규칙).
	//      맞는 값이 하나도 없으면 (1025 등) 기본값 63으로 앞부분만 그린다 (3단계 경고)
	const int32 RequestedSectionSize = static_cast<int32>(SectionSize);
	if (!IsValidSectionSize(RequestedSectionSize, TerrainData.SizeX, TerrainData.SizeY))
	{
		const int32 Best = ChooseSectionSize(TerrainData.SizeX, TerrainData.SizeY);
		const int32 Fallback = Best > 0 ? Best : LandscapeDefaultSectionSize;
		KRS_LOG(Warning, "Landscape: section size {} does not fit {}x{} (available: {}). Using {}",
			RequestedSectionSize, TerrainData.SizeX, TerrainData.SizeY,
			ListValidSectionSizes(TerrainData.SizeX, TerrainData.SizeY), Fallback);
		SectionSize = static_cast<ELandscapeSectionSize>(Fallback);   // 콤보도 실제 값을 보여 주도록
	}
	AppliedSectionSize = static_cast<int32>(SectionSize);

	// 3. 몇 장으로 나눌지
	const int32 Q = AppliedSectionSize;
	const int32 NumX = (TerrainData.SizeX - 1) / Q;
	const int32 NumY = (TerrainData.SizeY - 1) / Q;
	if (NumX <= 0 || NumY <= 0)
	{
		KRS_LOG(Warning, "Landscape: heightmap too small ({}x{}). Need at least {}x{}",
			TerrainData.SizeX, TerrainData.SizeY, Q + 1, Q + 1);
		ReleaseLandscape();
		return;
	}
	if ((TerrainData.SizeX - 1) % Q != 0 || (TerrainData.SizeY - 1) % Q != 0)
	{
		// 1025를 넣으면 앞 1009(=16x63+1)만 그리고 끝 16줄은 안 그린다. 1009로 다시 줄인 파일을 쓰면 사라진다
		KRS_LOG(Warning, "Landscape: {}x{} is not {}n+1. Only {}x{} vertices are drawn",
			TerrainData.SizeX, TerrainData.SizeY, Q, NumX * Q + 1, NumY * Q + 1);
	}

	// 4. 조각: 개수가 같으면 그대로 쓰고, 다를 때만 지우고 새로 만든다.
	//    컴포넌트를 delete하면 Details 패널·선택·기즈모가 쥔 포인터가 같은 프레임에 깨진다
	const bool bReuse = CanReuseComponents(NumX * NumY);
	if (!bReuse)
	{
		// ReleaseLandscape는 TerrainData까지 비우므로 여기서는 조각만 지운다
		TArray<UActorComponent*> ToRemove;
		for (UActorComponent* Component : Components)
		{
			if (Cast<ULandscapeComponent>(Component))
				ToRemove.Add(Component);
		}
		for (UActorComponent* Component : ToRemove)
			DestroyComponent(Component);
		LandscapeComponents.Reset();

		for (int32 Index = 0; Index < NumX * NumY; ++Index)
		{
			ULandscapeComponent* Component = Cast<ULandscapeComponent>(
				AddComponent(ULandscapeComponent::StaticClass(), FName("None")));
			if (Component)
			{
				Component->SetFlags(EObjectFlags::RF_Transient);

				LandscapeComponents.Add(Component);
			}

		}
		if (LandscapeComponents.Num() != NumX * NumY)
		{
			KRS_LOG(Warning, "Landscape: failed to create components");
			ReleaseLandscape();
			return;
		}
	}

	// 5. 공유 격자. 높이가 바뀌었을 수 있으므로 매번 새로 만든다.
	//    프록시는 SharedBuffers 포인터가 바뀐 걸 보고 자기 높이 텍스처를 다시 굽는다
	SharedBuffers = std::make_shared<FLandscapeSharedBuffers>(Q);
	// 하이트맵 아틀라스: 조각 수(NumX, NumY)는 위에서 하이트맵으로 계산한 값을 그대로 넘긴다.
	// 칸 크기와 밉 수는 섹션 크기에서 나온다 (63칸 → 64, 6)
	HeightmapAtlas = std::make_shared<FLandscapeHeightmapAtlas>(NumX, NumY,
		SharedBuffers->GetComponentVerts(), SharedBuffers->GetNumLODs());
	RenderSystem = std::make_shared<FLandscapeRenderSystem>(NumX, NumY, GetLODDistance0(), SharedBuffers->GetNumLODs());
	RenderSystem->SetMaxLOD(MaxLODLevel);

	if (!HeightmapAtlas->IsValid())
	{
		ReleaseLandscape();
		return;
	}
	if (!RenderSystem->IsValid())
	{
		ReleaseLandscape();
		return;
	}
	// 6. 조각마다 시작점과 높이 범위
	for (int32 CY = 0; CY < NumY; ++CY)
	{
		for (int32 CX = 0; CX < NumX; ++CX)
		{
			ULandscapeComponent* Component = LandscapeComponents[CY * NumX + CX];
			Component->SectionBaseX = CX * Q;
			Component->SectionBaseY = CY * Q;

			// 이 조각 높이 범위 → 경계 상자
			uint16 MinH = 65535;
			uint16 MaxH = 0;
			for (int32 IY = Component->SectionBaseY; IY <= Component->SectionBaseY + Q; ++IY)
			{
				for (int32 IX = Component->SectionBaseX; IX <= Component->SectionBaseX + Q; ++IX)
				{
					const uint16 H = TerrainData.Heights[IY * TerrainData.SizeX + IX];
					MinH = (std::min)(MinH, H);
					MaxH = (std::max)(MaxH, H);
				}
			}

			Component->HeightMin01 = MinH / 65535.0f;
			Component->HeightMax01 = MaxH / 65535.0f;
			Component->MarkRenderStateDirty();   // 높이 텍스처 다시 굽기
		}
	}

	// 7. 로컬 (칸 번호, 0~1 높이) → 월드 cm
	ApplyComponentTransforms();

	// 8. 지형 전체 충돌 하나. TerrainData를 다 채운 뒤라야 하이트필드를 만들 수 있다
	UpdateCollision();

	bLandscapeBuilt = true;
	UpdateComponentsInfo(NumX, NumY);
	KRS_LOG(Info, "Landscape built: {} ({}x{} vertices, section {}, {}x{} components, {})",
		HeightmapFile, TerrainData.SizeX, TerrainData.SizeY, Q, NumX, NumY, bReuse ? "reused" : "created");
}

bool ALandscapeActor::CanReuseComponents(int32 NumComponents) const
{
	if (!bLandscapeBuilt || LandscapeComponents.Num() != NumComponents)
		return false;

	// Details 트리의 Delete 등으로 누가 조각을 지웠으면 목록의 포인터가 이미 죽어 있다
	int32 Alive = 0;
	for (UActorComponent* Component : Components)
	{
		if (Cast<ULandscapeComponent>(Component))
		{
			if (LandscapeComponents.Find(static_cast<ULandscapeComponent*>(Component)) == INDEX_NONE)
				return false;   // 목록에 없는 조각이 섞여 있다
			++Alive;
		}
	}
	return Alive == NumComponents;
}

void ALandscapeActor::UpdateCollision()
{
	// Details 트리의 Delete 등으로 지워졌으면 들고 있는 포인터가 죽어 있으므로 목록에서 다시 확인한다
	ULandscapeCollisionComponent* Existing = nullptr;
	for (UActorComponent* Component : Components)
	{
		if (Component == CollisionComponent)
		{
			Existing = CollisionComponent;
			break;
		}
	}

	if (Existing)
	{
		Existing->RecreateCollision();   // 컴포넌트는 그대로 두고 하이트필드만 새로 만든다
		return;
	}

	// AddComponent가 바로 등록하고, 등록 시 OnCreatePhysicsState가 하이트필드를 만든다
	CollisionComponent = Cast<ULandscapeCollisionComponent>(
		AddComponent(ULandscapeCollisionComponent::StaticClass(), FName("None")));

	if (CollisionComponent)
	{
		CollisionComponent->SetFlags(EObjectFlags::RF_Transient);
	}
}

void ALandscapeActor::ReleaseLandscape()
{
	// 내가 만든 것뿐 아니라 복제·옛 씬에서 따라온 조각까지 모두 지운다
	TArray<UActorComponent*> ToRemove;
	for (UActorComponent* Component : Components)
	{
		if (Cast<ULandscapeComponent>(Component) || Cast<ULandscapeCollisionComponent>(Component))
			ToRemove.Add(Component);
	}
	// 충돌 컴포넌트는 등록 해제 때 하이트필드를 푼다. TerrainData를 비우기 전에 지운다
	for (UActorComponent* Component : ToRemove)
		DestroyComponent(Component);

	LandscapeComponents.Reset();
	CollisionComponent = nullptr;
	SharedBuffers.reset();   // 프록시가 아직 쥐고 있으면 마지막 프록시가 사라질 때 풀린다
	HeightmapAtlas.reset();
	RenderSystem.reset();
	TerrainData = FTerrainData();
	bLandscapeBuilt = false;
	UpdateComponentsInfo(0, 0);
}

void ALandscapeActor::UpdateComponentsInfo(int32 NumX, int32 NumY)
{
	// UE New Landscape 패널과 같은 모양: "16 x 16", "1009 x 1009", "256"
	if (NumX <= 0 || NumY <= 0)
	{
		NumComponentsText.clear();
		OverallResolutionText.clear();
		TotalComponentsText.clear();
		return;
	}
	const int32 Q = AppliedSectionSize;
	NumComponentsText = std::to_string(NumX) + " x " + std::to_string(NumY);
	OverallResolutionText = std::to_string(NumX * Q + 1) + " x " + std::to_string(NumY * Q + 1);
	TotalComponentsText = std::to_string(NumX * NumY);
}

void ALandscapeActor::RegisterAllComponents()
{
	Super::RegisterAllComponents();
	// 에디터에 새로 놓을 때, 복제(PIE 포함)될 때 한 번 깐다
	if (!bLandscapeBuilt && GetWorld())
		BuildLandscape();
}

void ALandscapeActor::Serialize(FStructuredArchive::FRecord Record)
{
	FArchive& Ar = Record.GetUnderlyingArchive();

	if (Ar.IsSaving())
	{
		// 조각은 HeightmapTexture로 언제든 다시 만들 수 있으므로 씬 파일에 넣지 않는다
		const TArray<UActorComponent*> AllComponents = Components;
		Components.Reset();
		for (UActorComponent* Component : AllComponents)
		{
			if (!Cast<ULandscapeComponent>(Component) && !Cast<ULandscapeCollisionComponent>(Component))
				Components.Add(Component);
		}
		Super::Serialize(Record);
		Components = AllComponents;
		return;
	}

	Super::Serialize(Record);

	// 씬 로드: 저장된 HeightmapTexture를 방금 읽었으므로 그것으로 다시 깐다
	if (Ar.IsLoading() && !Ar.HasAnyPortFlags(EPropertyPortFlags::PPF_Duplicate) && GetWorld())
		BuildLandscape();
}

void ALandscapeActor::PostEditChangeProperty(const FProperty& Property)
{
	Super::PostEditChangeProperty(Property);

	if (Property.Name == "HeightmapTexture")
	{
		// 새 하이트맵을 놓으면 다시 깐다 (조각 수가 같으면 컴포넌트는 재사용, 텍스처만 다시 굽는다).
		// None을 고르면 BuildLandscape가 지형을 지운다
		BuildLandscape();
	}
	else if (Property.Name == "NormalMap" || Property.Name == "bFlipNormalMapY")
	{
		if (Property.Name == "bFlipNormalMapY")
			++NormalMapRevision;   // 픽셀은 그대로, 읽는 방향만 바뀐다
		UpdateNormalMapData();
		for (ULandscapeComponent* Component : LandscapeComponents)
		{
			if (Component)	Component->MarkRenderStateDirty();			// 법선 다시 굽기
		}
	}
	else if (Property.Name == "CellSize" || Property.Name == "HeightScale")
	{
		// 숫자 칸은 드래그·타이핑 중 매 프레임 바뀐다. 컴포넌트는 지우지 않고 트랜스폼과 텍스처만 바꾼다
		if (CellSize <= 0.0f)
			CellSize = AppliedCellSize;
		if (HeightScale <= 0.0f)
			HeightScale = AppliedHeightScale;
		AppliedCellSize = CellSize;
		AppliedHeightScale = HeightScale;

		if (!bLandscapeBuilt)
			return;
		if (!CanReuseComponents(LandscapeComponents.Num()))
		{
			BuildLandscape();   // 누가 조각을 지웠다면 목록이 깨졌으니 다시 깐다
			return;
		}
		TerrainData.CellSize = CellSize;
		TerrainData.HeightScale = HeightScale;
		ApplyComponentTransforms();
		// 텍스처의 법선이 월드 비율로 구워져 있으므로 다시 굽게 한다 (UE BGRA8 방식의 비용).
		// 드래그 중에는 매 프레임 256장을 다시 구우므로 끊길 수 있다
		for (ULandscapeComponent* Component : LandscapeComponents)
			Component->MarkRenderStateDirty();
		// 임시: 스케일 갱신 함수가 생기기 전까지는 하이트필드를 다시 만든다 (드래그 중 매 프레임 쿠킹)
		UpdateCollision();
	}
	else if (Property.Name == "SectionSize")
	{
		// 구조가 바뀌는 값이라 지형을 처음부터 다시 만든다 (UE도 만들 때 정하는 값).
		// 콤보는 6개 값을 다 보여 주므로, 이 하이트맵에 못 쓰는 값을 고르면 직전 값으로 되돌린다
		const int32 Requested = static_cast<int32>(SectionSize);
		if (!bLandscapeBuilt || Requested == AppliedSectionSize)
			return;   // 아직 안 깔렸으면 다음 BuildLandscape가 검사한다
		if (!IsValidSectionSize(Requested, TerrainData.SizeX, TerrainData.SizeY))
		{
			KRS_LOG(Warning, "Landscape: section size {} is not available for {}x{} (available: {})",
				Requested, TerrainData.SizeX, TerrainData.SizeY,
				ListValidSectionSizes(TerrainData.SizeX, TerrainData.SizeY));
			SectionSize = static_cast<ELandscapeSectionSize>(AppliedSectionSize);
			return;
		}
		BuildLandscape();   // 조각 수가 바뀌므로 컴포넌트를 지우고 새로 만든다
	}
	else if (Property.Name == "LODBlendRange")
	{
		// 다시 굽지 않는다. 프록시가 cbuffer의 InvLODBlendRange만 다시 올린다
		LODBlendRange = std::clamp(LODBlendRange, 0.01f, 1.0f);
		for (ULandscapeComponent* Component : LandscapeComponents)
		{
			if (Component)	Component->MarkRenderStateDirty();
		}
	}
	else if (Property.Name == "MaxLODLevel")
	{
		// -1 = 제한 없음. 다시 굽지 않는다. 다음 프레임에 LOD만 다시 계산한다
		MaxLODLevel = std::clamp(MaxLODLevel, -1, LandscapeMaxNumLODs - 1);
		if (RenderSystem)
			RenderSystem->SetMaxLOD(MaxLODLevel);
	}
	else if (Property.Name == "LODDistanceScale")
	{
		// 0 이하면 D0가 0이 되어 log2가 깨지므로 아주 작은 값으로 막는다
		LODDistanceScale = (std::max)(LODDistanceScale, 0.01f);
		if (RenderSystem)
			RenderSystem->SetLODDistance0(GetLODDistance0());   // 다시 굽지 않는다. 다음 프레임에 LOD만 다시 계산
	}
	else if (Property.Name == "LandscapeMaterial")
	{
		for (ULandscapeComponent* Component : LandscapeComponents)
		{
			if (Component)	Component->MarkRenderStateDirty();			// LandScapeMaterial 변경시 Dirty Flag 켜기
		}
	}
	else if (Property.Name == "SplatMap")
	{
		for (ULandscapeComponent* Component : LandscapeComponents)
		{
			if (Component)	Component->MarkRenderStateDirty();			// SplatMap 변경시 Dirty Flag 켜기
		}
	}
	else if (Property.Name == "SplatMap2")
	{
		for (ULandscapeComponent* Component : LandscapeComponents)
		{
			if (Component)	Component->MarkRenderStateDirty();			// SplatMap 변경시 Dirty Flag 켜기
		}
	}
}

void ALandscapeActor::UpdateNormalMapData()
{
	const FString Path = NormalMap ? NormalMap->GetPath() : FString();
	if (Path == LoadedNormalMapPath)
		return;

	LoadedNormalMapPath = Path;
	NormalMapPixels = Path.empty() ? nullptr : LoadNormalMapPixels(Path);
	++NormalMapRevision;
}

bool ALandscapeActor::SampleNormalMap(float U, float V, float& OutX, float& OutY) const
{
	if (!NormalMapPixels || NormalMapPixels->Width <= 0 || NormalMapPixels->Height <= 0)
		return false;

	// 하이트맵 정점 i ↔ 노말맵 픽셀 i (크기가 같을 때). 크기가 다르면 UV 비율로 맞춘다
	const FLandscapeNormalMapPixels& Pixels = *NormalMapPixels;
	const float PX = std::clamp(U, 0.0f, 1.0f) * (Pixels.Width - 1);
	const float PY = std::clamp(V, 0.0f, 1.0f) * (Pixels.Height - 1);
	const int32 X0 = static_cast<int32>(PX);
	const int32 Y0 = static_cast<int32>(PY);
	const int32 X1 = (std::min)(X0 + 1, Pixels.Width - 1);
	const int32 Y1 = (std::min)(Y0 + 1, Pixels.Height - 1);
	const float FX = PX - X0;
	const float FY = PY - Y0;

	auto Bilinear = [&](int32 Channel)
	{
		auto P = [&](int32 X, int32 Y) { return static_cast<float>(Pixels.XY[(Y * Pixels.Width + X) * 2 + Channel]); };
		const float Top = P(X0, Y0) + (P(X1, Y0) - P(X0, Y0)) * FX;
		const float Bottom = P(X0, Y1) + (P(X1, Y1) - P(X0, Y1)) * FX;
		return (Top + (Bottom - Top) * FY) / 255.0f * 2.0f - 1.0f;
	};

	OutX = Bilinear(0);
	OutY = Bilinear(1);
	if (bFlipNormalMapY)
		OutY = -OutY;
	return true;
}

float ALandscapeActor::GetLODDistance0() const
{
	return AppliedSectionSize * CellSize * LODDistanceScale;
}

void ALandscapeActor::ApplyComponentTransforms()
{
	const FVector ActorLocation = GetActorLocation();
	const int32 Quads = AppliedSectionSize;
	const float HalfQuads = Quads * 0.5f;
	if (RenderSystem)
		RenderSystem->SetLODDistance0(GetLODDistance0());   // CellSize가 바뀌면 LOD 거리도 따라간다

	for (ULandscapeComponent* Component : LandscapeComponents)
	{
		if (!Component)
			continue;
		Component->SetRelativeLocation(FVector(Component->SectionBaseX * CellSize, Component->SectionBaseY * CellSize, 0.0f));
		Component->SetRelativeScale3D(FVector(CellSize, CellSize, HeightScale));

		if (RenderSystem)
		{
			const FVector Center = ActorLocation + FVector(Component->SectionBaseX + HalfQuads, Component->SectionBaseY + HalfQuads, (Component->HeightMin01 + Component->HeightMax01) * 0.5f * HeightScale / CellSize) * CellSize;

			RenderSystem->SetComponentCenter(Component->SectionBaseX / Quads,
				Component->SectionBaseY / Quads, Center);
		}
	}
}