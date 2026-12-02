#include "EnginePCH.h"
#include "NavigationSystem.h"
#include "RecastNavMesh.h"
#include "PImplRecastNavMesh.h"
#include "RecastNavMeshGenerator.h"
#include "NavMeshBoundsVolume.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "Components/PrimitiveComponent.h"
#include "Render/LineBatcher.h"

UNavigationSystemV1::~UNavigationSystemV1()
{
	CleanUp();
	if (World)
	{
		World->ClearNavigationSystem(this);
		World = nullptr;
	}
}

void UNavigationSystemV1::InitializeForWorld(UWorld* InWorld)
{
	World = InWorld;
}

void UNavigationSystemV1::CleanUp()
{
	NavOctree.Reset();
	NavDataSet.Reset();
	LastDebugPathPoints.Reset();
	MainNavData = nullptr;
}

void UNavigationSystemV1::RegisterNavData(ANavigationData* NavData)
{
	if(!NavData)
	{
		return;
	}

	if(!NavDataSet.Contains(NavData))
	{
		NavDataSet.Add(NavData);
	}
	
	if(MainNavData == nullptr)
	{		
		MainNavData = NavData;
	}

	NavData->OnRegistered();
}

void UNavigationSystemV1::UnregisterNavData(ANavigationData* NavData)
{
	if(!NavData)
	{
		return;
	}

	if(!NavDataSet.Contains(NavData))
	{
		return;
	}

	NavDataSet.Remove(NavData);
	if(MainNavData == NavData)
	{
		if(NavDataSet.IsEmpty())
		{
			MainNavData = nullptr;
		}
		else
		{
			MainNavData = NavDataSet[0];
		}
	}

	NavData->OnUnregistered();
}

void UNavigationSystemV1::Build()
{
	if(!World)
	{
		return;
	}
	
	RebuildOctree();

	FBox NavBounds;
	if(GatherNavBounds(NavBounds))
	{
		EnsureMainNavData();

		if(!MainNavData)
		{
			return;
		}

		ARecastNavMesh* RecastNavMesh = Cast<ARecastNavMesh>(MainNavData);
		if (!RecastNavMesh)
		{
			return;
		}

		if (!RecastNavMesh->GetGenerator())
		{
			RecastNavMesh->ConditionalConstructGenerator();
		}

		FRecastNavMeshGenerator* Gen = static_cast<FRecastNavMeshGenerator*>(RecastNavMesh->GetGenerator());
		if (!Gen)
		{
			return;
		}

		Gen->SetOctree(&NavOctree);
		Gen->SetBuildBounds(NavBounds);
		RecastNavMesh->RebuildAll();
	}
}

bool UNavigationSystemV1::CopyNavMeshFrom(const UNavigationSystemV1* SourceNavSys)
{
	if (!World || !SourceNavSys)
	{
		return false;
	}

	const ARecastNavMesh* SrcNavMesh = SourceNavSys->GetMainRecastNavMesh();
	if (!SrcNavMesh || !SrcNavMesh->GetRecastNavMeshImpl() || !SrcNavMesh->GetRecastNavMeshImpl()->GetRecastMesh())
	{
		return false;
	}

	EnsureMainNavData();
	ARecastNavMesh* DestNavMesh = GetMainRecastNavMesh();
	if (!DestNavMesh)
	{
		return false;
	}

	if (!DestNavMesh->CopyNavMeshFrom(*SrcNavMesh))
	{
		return false;
	}

	LastDebugPathPoints.Reset();
	return true;
}

void UNavigationSystemV1::RebuildOctree()
{
	if(!World)
	{
		return;
	}

	NavOctree.Reset();
	for(ULevel* Level : World->GetLevels())
	{
		if(!Level)
		{
			continue;
		}

		for(AActor* Actor : Level->GetActors())
		{
			if(!Actor)
			{
				continue;
			}

			for(UActorComponent* Component : Actor->GetComponents())
			{
				if(!Component)
				{
					continue;
				}

				UPrimitiveComponent* PrimitiveComp = Cast<UPrimitiveComponent>(Component);
				if(PrimitiveComp && PrimitiveComp->IsNavigationRelevant())
				{
					NavOctree.AddNode(PrimitiveComp);
				}
			}
		}
	}
}

bool UNavigationSystemV1::GatherNavBounds(FBox& OutBounds) const
{
	if(!World)
	{
		return false;
	}

	bool bFoundBounds = false;
	for(ULevel* Level : World->GetLevels())
	{
		if(!Level)
		{
			continue;
		}

		for(AActor* Actor : Level->GetActors())
		{
			if(!Actor)
			{
				continue;
			}

			ANavMeshBoundsVolume* NavVolume = Cast<ANavMeshBoundsVolume>(Actor);
			if(NavVolume)
			{
				FBox VolumeBounds;
				if(NavVolume->TryGetActorBounds(VolumeBounds))
				{
					if(bFoundBounds)
					{
						OutBounds.Expand(VolumeBounds);

					}
					else
					{
						OutBounds = VolumeBounds;
						bFoundBounds = true;
					}									
				}								
			}
		}	
	}

	return bFoundBounds;
}

ARecastNavMesh* UNavigationSystemV1::GetMainRecastNavMesh() const
{
	return Cast<ARecastNavMesh>(MainNavData);
}

ANavigationData* UNavigationSystemV1::EnsureMainNavData()
{
	if(!MainNavData)
	{
		if(!World)
		{
			return nullptr;
		}

		for(ULevel* Level : World->GetLevels())
		{
			if(!Level)
			{
				continue;
			}

			for(AActor* Actor : Level->GetActors())
			{
				if(!Actor)
				{
					continue;
				}
				ARecastNavMesh* NavMesh = Cast<ARecastNavMesh>(Actor);
				if (NavMesh)
				{
					RegisterNavData(NavMesh);
					return MainNavData;
				}
			}
		}

		RegisterNavData(World->SpawnActor<ARecastNavMesh>());		
	}

	return MainNavData;
}

FPathFindingResult UNavigationSystemV1::FindPathSync(const FPathFindingQuery& Query) const
{
	const ANavigationData* NavData = Query.NavData ? Query.NavData : MainNavData;
	if (!NavData)
	{
		return FPathFindingResult(ENavigationQueryResult::Error);
	}

	FPathFindingResult Result = NavData->FindPath(Query.NavAgentProperties, Query);
	if (Result.IsSuccessful() && Result.Path && Result.Path->IsValid())
	{
		LastDebugPathPoints.Reset();
		const TArray<FNavPathPoint>& Points = Result.Path->GetPathPoints();
		LastDebugPathPoints.Reserve(Points.Num());
		for (const FNavPathPoint& Pt : Points)
		{
			LastDebugPathPoints.Add(Pt.Location);
		}
	}

	return Result;
}

FPathFindingResult UNavigationSystemV1::FindPathToLocationSynchronously(const FVector& PathStart, const FVector& PathEnd, bool bAllowPartialPaths) const
{
	if (!MainNavData)
	{
		return FPathFindingResult(ENavigationQueryResult::Error);
	}

	FPathFindingQuery Query(*MainNavData, PathStart, PathEnd);
	Query.SetAllowPartialPaths(bAllowPartialPaths);
	return FindPathSync(Query);
}

bool UNavigationSystemV1::ProjectPointToNavigation(const FVector& Point, FNavLocation& OutLocation, const FVector& Extent) const
{
	if (!MainNavData)
	{
		return false;
	}

	const FVector QueryExtent = (Extent != FVector::ZeroVector) ? Extent : MainNavData->GetDefaultQueryExtent();
	return MainNavData->ProjectPoint(Point, OutLocation, QueryExtent);
}

bool UNavigationSystemV1::NavigationRaycast(const FVector& RayStart, const FVector& RayEnd, FVector& HitLocation) const
{
	if (!MainNavData)
	{
		return false;
	}

	return MainNavData->Raycast(RayStart, RayEnd, HitLocation);
}

bool UNavigationSystemV1::GetRandomReachablePointInRadius(const FVector& Origin, float Radius, FNavLocation& OutResult) const
{
	if (!MainNavData)
	{
		return false;
	}

	return MainNavData->GetRandomReachablePointInRadius(Origin, Radius, OutResult);
}

void DrawNavigationDebug(UWorld* World, FLineBatcher* LineBatcher)
{
	if (!World || !LineBatcher)
	{
		return;
	}

	const FVector4 VolumeColor(1.0f, 0.85f, 0.2f, 1.0f);
	for (ULevel* Level : World->GetLevels())
	{
		if (!Level)
		{
			continue;
		}

		for (AActor* Actor : Level->GetActors())
		{
			ANavMeshBoundsVolume* NavVolume = Cast<ANavMeshBoundsVolume>(Actor);
			if (!NavVolume)
			{
				continue;
			}

			FBox VolumeBounds;
			if (NavVolume->TryGetActorBounds(VolumeBounds))
			{
				LineBatcher->AddBox(VolumeBounds, VolumeColor);
			}
		}
	}

	if (UNavigationSystemV1* NavSys = World->GetNavigationSystem())
	{
		const TArray<FVector>& PathPoints = NavSys->GetLastDebugPathPoints();
		if (PathPoints.Num() >= 2)
		{
			const FVector ZLift(0.0f, 0.0f, 0.08f);
			const FVector4 PathColor(1.0f, 0.2f, 0.2f, 1.0f);
			const FVector4 StartColor(0.2f, 0.9f, 1.0f, 1.0f);
			const FVector4 WaypointColor(1.0f, 0.9f, 0.2f, 1.0f);
			const FVector4 EndColor(1.0f, 0.15f, 0.35f, 1.0f);

			TArray<FVector> LiftedPoints;
			LiftedPoints.Reserve(PathPoints.Num());
			for (const FVector& Pt : PathPoints)
			{
				LiftedPoints.Add(Pt + ZLift);
			}

			LineBatcher->AddPath(LiftedPoints, PathColor);

			for (int32 i = 0; i < LiftedPoints.Num(); ++i)
			{
				const FVector4& NodeColor = (i == 0) ? StartColor
					: (i == LiftedPoints.Num() - 1) ? EndColor : WaypointColor;
				LineBatcher->AddSphere(LiftedPoints[i], 0.12f, NodeColor, 10);
			}
		}
	}
}

void RenderNavigationDebug(UWorld* World, const FMatrix& ViewProjection)
{
	if (!World)
	{
		return;
	}

	if (UNavigationSystemV1* NavSys = World->GetNavigationSystem())
	{
		if (ARecastNavMesh* NavMesh = NavSys->GetMainRecastNavMesh())
		{
			NavMesh->RenderDebug(ViewProjection);
		}
	}
}
