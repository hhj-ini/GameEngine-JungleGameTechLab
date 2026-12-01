#include "EnginePCH.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "Engine/World.h"
#include "NavigationSystem.h"
#include "Engine/World.h"

void FNavigationPath::ResetForRepath()
{
	PathPoints.Reset();
	bUpToDate = true;
	bIsReady = false;
	bIsPartial = false;
	bReachedSearchLimit = false;
	bErrorStartLocationNonNavigable = false;
	bErrorEndLocationNonNavigable = false;
}

float FNavigationPath::GetLengthFromPosition(FVector SegmentStart, uint32 NextPathPointIndex) const
{
	if (NextPathPointIndex >= static_cast<uint32>(PathPoints.Num()))
	{
		return 0.0f;
	}

	float TotalLength = FVector::Distance(SegmentStart, PathPoints[NextPathPointIndex].Location);
	for (uint32 i = NextPathPointIndex; i + 1 < static_cast<uint32>(PathPoints.Num()); ++i)
	{
		TotalLength += FVector::Distance(PathPoints[i].Location, PathPoints[i + 1].Location);
	}
	return TotalLength;
}

FVector FNavigationPath::GetSegmentDirection(uint32 SegmentEndIndex) const
{
	if (SegmentEndIndex == 0 || SegmentEndIndex >= static_cast<uint32>(PathPoints.Num()))
	{
		return FVector::ZeroVector;
	}

	return (PathPoints[SegmentEndIndex].Location - PathPoints[SegmentEndIndex - 1].Location).GetSafeNormal();
}

bool FNavigationPath::ContainsNode(NavNodeRef NodeRef) const
{
	for (const FNavPathPoint& Point : PathPoints)
	{
		if (Point.NodeRef == NodeRef)
		{
			return true;
		}
	}
	return false;
}

void ANavigationData::EndPlay()
{	
	UnregisterAndCleanUp();
	Super::EndPlay();
}

void ANavigationData::CleanUp()
{
	bRegistered = false;
}

void ANavigationData::OnRegistered()
{
	bRegistered = true;
}

void ANavigationData::OnUnregistered()
{
	bRegistered = false;
}

void ANavigationData::UnregisterAndCleanUp()
{
	if(bRegistered)
	{
		bRegistered = false;
		if (UWorld* World = GetWorld())
		{
			if (UNavigationSystemV1* NavSys = World->GetNavigationSystem())
			{
				NavSys->UnregisterNavData(this);
			}
		}
	}

	CleanUp();
}

void ANavigationData::SetConfig(const FNavDataConfig& Src)
{
	NavDataConfig = Src;
}

void ANavigationData::ConditionalConstructGenerator()
{
}

void ANavigationData::RebuildAll()
{
}

FBox ANavigationData::GetBounds() const
{
	return FBox{ FVector::ZeroVector, FVector::ZeroVector };
}

FPathFindingResult ANavigationData::FindPath(const FNavAgentProperties& AgentProperties, const FPathFindingQuery& Query) const
{
	return FPathFindingResult(ENavigationQueryResult::Invalid);
}

bool ANavigationData::ProjectPoint(const FVector& Point, FNavLocation& OutLocation, const FVector& Extent) const
{
	return false;
}

bool ANavigationData::Raycast(const FVector& RayStart, const FVector& RayEnd, FVector& HitLocation) const
{
	return false;
}

bool ANavigationData::FindMoveAlongSurface(const FNavLocation& StartLocation, const FVector& TargetPosition, FNavLocation& OutLocation) const
{
	return false;
}

bool ANavigationData::GetRandomReachablePointInRadius(const FVector& Origin, float Radius, FNavLocation& OutResult) const
{
	return false;
}
