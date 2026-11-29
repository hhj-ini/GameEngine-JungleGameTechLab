#pragma once

#include "NavigationTypes.h"
#include "Math/Box.h"
#include "GameFramework/Actor.h"
#include "NavigationData.generated.h"

struct FNavigationPath;
class ANavigationData;
class FNavDataGenerator;

struct FPathFindingQuery
{
	FVector StartLocation = INVALID_LOCATION;
	FVector EndLocation = INVALID_LOCATION;
	const ANavigationData* NavData = nullptr;
	TSharedPtr<FNavigationPath> PathInstanceToFill;
	FNavAgentProperties NavAgentProperties;
	bool bAllowPartialPaths = true;
	bool bRequireNavigableEndLocation = true;

	FPathFindingQuery() = default;

	FPathFindingQuery(
		const ANavigationData& InNavData,
		const FVector& InStartLocation,
		const FVector& InEndLocation,
		TSharedPtr<FNavigationPath> InPathInstanceToFill = nullptr,
		bool bInRequireNavigableEndLocation = true)
		: StartLocation(InStartLocation)
		, EndLocation(InEndLocation)
		, NavData(&InNavData)
		, PathInstanceToFill(std::move(InPathInstanceToFill))
		, bRequireNavigableEndLocation(bInRequireNavigableEndLocation)
	{
	}

	FPathFindingQuery& SetPathInstanceToUpdate(TSharedPtr<FNavigationPath> InPathInstanceToFill)
	{
		PathInstanceToFill = std::move(InPathInstanceToFill);
		return *this;
	}

	FPathFindingQuery& SetAllowPartialPaths(bool bAllow)
	{
		bAllowPartialPaths = bAllow;
		return *this;
	}

	FPathFindingQuery& SetRequireNavigableEndLocation(bool bRequire)
	{
		bRequireNavigableEndLocation = bRequire;
		return *this;
	}

	FPathFindingQuery& SetNavAgentProperties(const FNavAgentProperties& InNavAgentProperties)
	{
		NavAgentProperties = InNavAgentProperties;
		return *this;
	}
};

struct FPathFindingResult
{
	TSharedPtr<FNavigationPath> Path;

	ENavigationQueryResult::Type Result;

	FPathFindingResult(ENavigationQueryResult::Type InResult = ENavigationQueryResult::Invalid) : Result(InResult)
	{
	}

	inline bool IsSuccessful() const
	{
		return Result == ENavigationQueryResult::Success;
	}
	inline bool IsPartial() const;
};

struct FNavigationPath
{
	FNavigationPath() = default;
	virtual ~FNavigationPath() = default;
	FNavigationPath(const FNavigationPath&) = default;
	FNavigationPath& operator=(const FNavigationPath& Other) = default;

	inline bool IsValid() const
	{
		return bIsReady && PathPoints.Num() > 1 && bUpToDate;
	}
	inline bool IsUpToDate() const
	{
		return bUpToDate;
	}
	inline bool IsReady() const
	{
		return bIsReady;
	}
	inline bool IsPartial() const
	{
		return bIsPartial;
	}
	inline bool DidSearchReachedLimit() const
	{
		return bReachedSearchLimit;
	}
	bool IsErrorStartLocationNonNavigable() const
	{
		return bErrorStartLocationNonNavigable;
	}
	bool IsErrorEndLocationNonNavigable() const
	{
		return bErrorEndLocationNonNavigable;
	}
	inline bool ShouldUpdateStartPointOnRepath() const
	{
		return bUpdateStartPointOnRepath;
	}
	inline bool ShouldUpdateEndPointOnRepath() const
	{
		return bUpdateEndPointOnRepath;
	}
	inline FVector GetDestinationLocation() const
	{
		return IsValid() ? PathPoints.Last().Location : INVALID_LOCATION;
	}

	inline void MarkReady()
	{
		bIsReady = true;
	}

	inline void SetIsPartial(const bool bPartial)
	{
		bIsPartial = bPartial;
	}
	inline void SetSearchReachedLimit(const bool bLimited)
	{
		bReachedSearchLimit = bLimited;
	}
	void SetErrorStartLocationNonNavigable(const bool bErrorNonNavigable)
	{
		bErrorStartLocationNonNavigable = bErrorNonNavigable;
	}
	void SetErrorEndLocationNonNavigable(const bool bErrorNonNavigable)
	{
		bErrorEndLocationNonNavigable = bErrorNonNavigable;
	}


	FVector GetStartLocation() const
	{
		return PathPoints.Num() > 0 ? PathPoints[0].Location : INVALID_LOCATION;
	}
	FVector GetEndLocation() const
	{
		return PathPoints.Num() > 0 ? PathPoints.Last().Location : INVALID_LOCATION;
	}

	inline double GetTimeStamp() const { return LastUpdateTimeStamp; }
	inline void SetTimeStamp(double TimeStamp) { LastUpdateTimeStamp = TimeStamp; }

	virtual void ResetForRepath();

	virtual float GetLengthFromPosition(FVector SegmentStart, uint32 NextPathPointIndex) const;
	inline float GetLength() const
	{
		return PathPoints.Num() ? GetLengthFromPosition(PathPoints[0].Location, 1) : 0.0f;
	}

	inline const TArray<FNavPathPoint>& GetPathPoints() const
	{
		return PathPoints;
	}
	inline TArray<FNavPathPoint>& GetPathPoints()
	{
		return PathPoints;
	}

	virtual FVector GetSegmentDirection(uint32 SegmentEndIndex) const;
	virtual bool ContainsNode(NavNodeRef NodeRef) const;

protected:
	TArray<FNavPathPoint> PathPoints;

	bool bUpToDate = true;
	bool bIsReady = false;
	bool bIsPartial = false;
	bool bReachedSearchLimit = false;
	bool bErrorStartLocationNonNavigable = false;
	bool bErrorEndLocationNonNavigable = false;
	bool bDoAutoUpdateOnInvalidation = false;
	bool bIgnoreInvalidation = false;
	bool bUpdateStartPointOnRepath = false;
	bool bUpdateEndPointOnRepath = false;
	bool bUseOnPathUpdatedNotify = false;
	bool bObservingGoalActor = false;

	double LastUpdateTimeStamp = 0.0;

private:
	float GoalActorLocationTetherDistanceSq = 0.0f;
	FVector GoalActorLastLocation = INVALID_LOCATION;
};

UCLASS()
class ANavigationData : public AActor
{
	GENERATED_BODY()

protected:
	UPROPERTY(EditAnywhere)
	FNavDataConfig NavDataConfig;

	UPROPERTY(EditAnywhere)
	bool bEnableDrawing = false;

public:
	// AActor Interfaces
	virtual void EndPlay() override;

	virtual void CleanUp();

	// ANavigationData Interfaces
	inline bool IsRegistered() const { return bRegistered; }
	virtual void OnRegistered();
	virtual void OnUnregistered();

	void UnregisterAndCleanUp();

	inline const FNavDataConfig& GetConfig() const { return NavDataConfig; }
	virtual void SetConfig(const FNavDataConfig& Src);
	inline const FNavAgentProperties& GetNavAgentProperties() const { return NavDataConfig; }
	inline FVector GetDefaultQueryExtent() const { return NavDataConfig.DefaultQueryExtent; }
	inline bool IsDrawingEnabled() const { return bEnableDrawing; }

	virtual void ConditionalConstructGenerator();
	virtual void RebuildAll();

	FNavDataGenerator* GetGenerator() { return NavDataGenerator.get(); }
	const FNavDataGenerator* GetGenerator() const { return NavDataGenerator.get(); }

	// Query Interfaces
	virtual FBox GetBounds() const;
	virtual FPathFindingResult FindPath(const FNavAgentProperties& AgentProperties, const FPathFindingQuery& Query) const;
	virtual bool ProjectPoint(const FVector& Point, FNavLocation& OutLocation, const FVector& Extent) const;
	virtual bool Raycast(const FVector& RayStart, const FVector& RayEnd, FVector& HitLocation) const;
	virtual bool FindMoveAlongSurface(const FNavLocation& StartLocation, const FVector& TargetPosition, FNavLocation& OutLocation) const;
	virtual bool GetRandomReachablePointInRadius(const FVector& Origin, float Radius, FNavLocation& OutResult) const;

protected:
	bool bRegistered = false;

	TSharedPtr<FNavDataGenerator> NavDataGenerator;
};

inline bool FPathFindingResult::IsPartial() const
{
	return Path != nullptr && Path->IsPartial();
}