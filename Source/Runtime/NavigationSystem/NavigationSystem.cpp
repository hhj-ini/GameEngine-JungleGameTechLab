#include "EnginePCH.h"
#include "NavigationSystem.h"
#include "RecastNavMesh.h"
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
