#pragma once

#include "ActorComponent.h"
#include "Core/Delegate/Delegate.h"
#include "NavigationSystem/NavigationTypes.h"
#include "NavigationSystem/NavigationData.h"
#include "NavigationSystem/AITypes.h"
#include "PathFollowingComponent.generated.h"

class UPawnMovementComponent;

namespace EPathFollowingStatus
{ 
	enum Type
	{
		Idle,
		Waiting,
		Paused,
		Moving
	};
}

namespace EPathFollowingResult
{
	enum Type
	{
		Success,
		Blocked,
		OffPath,
		Aborted,
		Skipped_DEPRECATED,
		Invalid
	};
}

UCLASS()
class UPathFollowingComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPathFollowingComponent();

	virtual void TickComponent(float DeltaTime) override;
	virtual void EndPlay() override;

	virtual void SetMovementComponent(UPawnMovementComponent* MoveComp);
	UPawnMovementComponent* GetMovementComponent() const { return MovementComp; }

	virtual FAIRequestID RequestMove(const FAIMoveRequest& RequestData, TSharedPtr<FNavigationPath> InPath);

	virtual void AbortMove(EPathFollowingResult::Type Result = EPathFollowingResult::Aborted, FAIRequestID RequestID = FAIRequestID::CurrentRequest, bool bStopMovement = true);
	virtual void PauseMove(FAIRequestID RequestID = FAIRequestID::CurrentRequest);
	virtual void ResumeMove(FAIRequestID RequestID = FAIRequestID::CurrentRequest);

	EPathFollowingStatus::Type GetStatus() const { return Status; }
	FAIRequestID GetCurrentRequestId() const { return CurrentRequestId; }
	TSharedPtr<FNavigationPath> GetPath() const { return Path; }
	FVector GetCurrentTargetLocation() const;
	bool HasValidPath() const;

	TDelegate<FAIRequestID, EPathFollowingResult::Type> OnRequestFinished;

protected:
	virtual void UpdatePathSegment();
	virtual void FollowPathSegment(float DeltaTime);
	virtual void OnPathFinished(EPathFollowingResult::Type Result, bool bStopMovement = true);

	UPawnMovementComponent* ResolveMovementComponent();
	bool HasReachedDestination(const FVector& CurrentLocation) const;
	bool HasReachedCurrentTarget(const FVector& CurrentLocation) const;
	void Reset();

	UPawnMovementComponent* MovementComp = nullptr;
	EPathFollowingStatus::Type Status = EPathFollowingStatus::Idle;
	FAIRequestID CurrentRequestId = FAIRequestID::InvalidRequest;
	uint32 NextRequestId = 1;

	TSharedPtr<FNavigationPath> Path;
	FAIMoveRequest CurrentMoveRequest;

	int32 MoveSegmentStartIndex = 0;
	int32 MoveSegmentEndIndex = 1;

	float WaypointReachRadius = 0.25f;
	float VerticalReachTolerance = 1.0f;
};