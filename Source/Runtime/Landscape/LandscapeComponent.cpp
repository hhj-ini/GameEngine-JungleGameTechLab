#include "EnginePCH.h"
#include "Landscape/LandscapeComponent.h"
#include "Landscape/LandscapeActor.h"
#include "Landscape/LandscapeRender.h"
#include "Landscape/LandscapeSharedBuffers.h"
#include "Asset/AssetManager.h"
#include "NavigationSystem/NavigationSystemHelpers.h"
#include <algorithm>
#include <cmath>

namespace
{
	bool IsValidTerrainData(const FTerrainData& Data)
	{
		return Data.SizeX >= 2
			&& Data.SizeY >= 2
			&& Data.CellSize > 0.0f
			&& Data.Heights.Num() == Data.SizeX * Data.SizeY;
	}

	bool ExportTerrainSubGrid(
		const FTerrainData& Data,
		int32 MinX,
		int32 MinY,
		int32 MaxX,
		int32 MaxY,
		FNavigableGeometryExport& GeomExport)
	{
		if (MinX >= MaxX || MinY >= MaxY)
		{
			return false;
		}

		const int32 SubSizeX = MaxX - MinX + 1;
		const int32 SubSizeY = MaxY - MinY + 1;
		const float HeightMultiplier = Data.HeightScale / 65535.0f;

		TArray<FVector> Positions;
		Positions.Reserve(SubSizeX * SubSizeY);
		for (int32 LY = 0; LY < SubSizeY; ++LY)
		{
			const int32 IY = MinY + LY;
			const float WorldY = Data.Origin.Y + IY * Data.CellSize;
			const int32 RowOffset = IY * Data.SizeX;

			for (int32 LX = 0; LX < SubSizeX; ++LX)
			{
				const int32 IX = MinX + LX;
				const float WorldX = Data.Origin.X + IX * Data.CellSize;
				const float WorldZ = Data.Origin.Z + Data.Heights[RowOffset + IX] * HeightMultiplier;
				Positions.Add(FVector(WorldX, WorldY, WorldZ));
			}
		}

		TArray<int32> Indices;
		Indices.Reserve((SubSizeX - 1) * (SubSizeY - 1) * 6);
		for (int32 LY = 0; LY < SubSizeY - 1; ++LY)
		{
			for (int32 LX = 0; LX < SubSizeX - 1; ++LX)
			{
				const int32 V00 = LY * SubSizeX + LX;
				const int32 V10 = V00 + 1;
				const int32 V01 = V00 + SubSizeX;
				const int32 V11 = V01 + 1;

				Indices.Add(V00);
				Indices.Add(V10);
				Indices.Add(V11);

				Indices.Add(V00);
				Indices.Add(V11);
				Indices.Add(V01);
			}
		}

		GeomExport.ExportCustomMesh(
			Positions.GetData(),
			static_cast<int32>(Positions.Num()),
			Indices.GetData(),
			static_cast<int32>(Indices.Num()),
			FMatrix::Identity);

		return true;
	}
}

ULandscapeComponent::ULandscapeComponent()
{
	bCanEverAffectNavigation = true;
}

ALandscapeActor* ULandscapeComponent::GetLandscapeActor() const
{
	return Cast<ALandscapeActor>(GetOwner());
}

FPrimitiveSceneProxy* ULandscapeComponent::CreateSceneProxy()
{
	return new FLandscapeComponentSceneProxy(this);
}

FBox ULandscapeComponent::CalcLocalBounds() const
{
	// 로컬 공간 상자. 월드 트랜스폼(스케일 포함)을 거치면 월드 AABB가 된다
	// 한 변 = 액터가 마지막으로 깔 섹션 크기 (63)
	const ALandscapeActor* Actor = GetLandscapeActor();
	const float Q = static_cast<float>(Actor ? Actor->GetComponentQuads() : LandscapeDefaultSectionSize);
	return FBox{ FVector(0.0f, 0.0f, HeightMin01), FVector(Q, Q, HeightMax01) };
}

UMaterial* ULandscapeComponent::GetLandscapeMaterial() const
{
	if (ALandscapeActor* Actor = GetLandscapeActor(); Actor && Actor->LandscapeMaterial)
	{
		return Actor->LandscapeMaterial;
	}
	return UAssetManager::GetAssetByPath<UMaterial>("DefaultMaterial");
}

bool ULandscapeComponent::SupportsGatheringGeometrySlices() const
{
	return true;
}

bool ULandscapeComponent::IsNavigationRelevant() const
{
	if (!Super::IsNavigationRelevant() || SectionBaseX < 0 || SectionBaseY < 0)
	{
		return false;
	}

	const ALandscapeActor* Actor = GetLandscapeActor();
	return Actor != nullptr && IsValidTerrainData(Actor->GetTerrainData());
}

bool ULandscapeComponent::DoCustomNavigableGeometryExport(FNavigableGeometryExport& GeomExport) const
{
	const ALandscapeActor* Actor = GetLandscapeActor();
	if (!Actor || SectionBaseX < 0 || SectionBaseY < 0)
	{
		return false;
	}

	const FTerrainData& TerrainData = Actor->GetTerrainData();
	if (!IsValidTerrainData(TerrainData))
	{
		return false;
	}

	const int32 CompMinX = std::max(0, SectionBaseX);
	const int32 CompMaxX = std::min(TerrainData.SizeX - 1, SectionBaseX + Actor->GetComponentQuads());
	const int32 CompMinY = std::max(0, SectionBaseY);
	const int32 CompMaxY = std::min(TerrainData.SizeY - 1, SectionBaseY + Actor->GetComponentQuads());

	return ExportTerrainSubGrid(TerrainData, CompMinX, CompMinY, CompMaxX, CompMaxY, GeomExport);
}

void ULandscapeComponent::GatherGeometrySlice(FNavigableGeometryExport& GeomExport, const FBox& SliceBox) const
{
	const ALandscapeActor* Actor = GetLandscapeActor();
	if (!Actor || SectionBaseX < 0 || SectionBaseY < 0)
	{
		return;
	}

	const FTerrainData& TerrainData = Actor->GetTerrainData();
	if (!IsValidTerrainData(TerrainData))
	{
		return;
	}

	const int32 CompMinX = std::max(0, SectionBaseX);
	const int32 CompMaxX = std::min(TerrainData.SizeX - 1, SectionBaseX + Actor->GetComponentQuads());
	const int32 CompMinY = std::max(0, SectionBaseY);
	const int32 CompMaxY = std::min(TerrainData.SizeY - 1, SectionBaseY + Actor->GetComponentQuads());

	const int32 SliceMinX = static_cast<int32>(std::floor((SliceBox.Min.X - TerrainData.Origin.X) / TerrainData.CellSize));
	const int32 SliceMaxX = static_cast<int32>(std::ceil((SliceBox.Max.X - TerrainData.Origin.X) / TerrainData.CellSize));
	const int32 SliceMinY = static_cast<int32>(std::floor((SliceBox.Min.Y - TerrainData.Origin.Y) / TerrainData.CellSize));
	const int32 SliceMaxY = static_cast<int32>(std::ceil((SliceBox.Max.Y - TerrainData.Origin.Y) / TerrainData.CellSize));

	const int32 MinX = std::max(CompMinX, SliceMinX);
	const int32 MaxX = std::min(CompMaxX, SliceMaxX);
	const int32 MinY = std::max(CompMinY, SliceMinY);
	const int32 MaxY = std::min(CompMaxY, SliceMaxY);

	ExportTerrainSubGrid(TerrainData, MinX, MinY, MaxX, MaxY, GeomExport);
}
