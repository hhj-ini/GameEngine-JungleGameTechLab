#include "EnginePCH.h"
#include "PathFollowingComponent.h"
#include "PawnMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

#include <cmath>

UPathFollowingComponent::UPathFollowingComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UPathFollowingComponent::TickComponent(float DeltaTime)
{
	Super::TickComponent(DeltaTime);

	if(Status != EPathFollowingStatus::Moving)
	{
		return;
	}

	if(!ResolveMovementComponent() || !Path || Path->GetPathPoints().IsEmpty())
	{
		AbortMove(EPathFollowingResult::Invalid, FAIRequestID::CurrentRequest, true);
		return;
	}

	UpdatePathSegment();

	if(Status == EPathFollowingStatus::Moving)
	{
		FollowPathSegment(DeltaTime);
	}
}

void UPathFollowingComponent::EndPlay()
{
	AbortMove(EPathFollowingResult::Aborted, FAIRequestID::CurrentRequest, true);
	Super::EndPlay();
}

void UPathFollowingComponent::SetMovementComponent(UPawnMovementComponent* MoveComp)
{
	MovementComp = MoveComp;
}

FAIRequestID UPathFollowingComponent::RequestMove(const FAIMoveRequest& RequestData, TSharedPtr<FNavigationPath> InPath)
{
	UPawnMovementComponent* MoveComp = ResolveMovementComponent();
	
	if(!MoveComp || !RequestData.IsValid() || !InPath || !InPath.get()->IsReady() || InPath.get()->GetPathPoints().IsEmpty())
	{
		return FAIRequestID::InvalidRequest;
	}

	if(Status != EPathFollowingStatus::Idle)
	{
		AbortMove(EPathFollowingResult::Aborted, FAIRequestID::CurrentRequest, false);
	}

	CurrentRequestId = NextRequestId++;

	Path = std::move(InPath);
	CurrentMoveRequest = RequestData;
	MoveSegmentStartIndex = 0;
	MoveSegmentEndIndex = (Path->GetPathPoints().Num() > 1) ? 1 : 0;
	Status = EPathFollowingStatus::Moving;

	FAIRequestID MoveID = CurrentRequestId;
	if(Path->GetPathPoints().Num() == 1 || HasReachedDestination(MoveComp->GetActorFeetLocation()))
	{		
		OnPathFinished(EPathFollowingResult::Success, false);
	}

	return MoveID;
}

void UPathFollowingComponent::AbortMove(EPathFollowingResult::Type Result, FAIRequestID RequestID, bool bStopMovement)
{
	if(Status == EPathFollowingStatus::Idle || !RequestID.IsEquivalent(CurrentRequestId))
	{
		return;
	}

	OnPathFinished(Result, bStopMovement);
}

void UPathFollowingComponent::PauseMove(FAIRequestID RequestID)
{
	if(Status == EPathFollowingStatus::Moving && RequestID.IsEquivalent(CurrentRequestId))
	{
		Status = EPathFollowingStatus::Paused;

		if(MovementComp)
		{
			MovementComp->StopActiveMovement();
		}
	}
}

void UPathFollowingComponent::ResumeMove(FAIRequestID RequestID)
{
	if(Status == EPathFollowingStatus::Paused && RequestID.IsEquivalent(CurrentRequestId))
	{
		Status = EPathFollowingStatus::Moving;
	}
}

FVector UPathFollowingComponent::GetCurrentTargetLocation() const
{
	if (Path && Path->IsReady())
	{
		if (MoveSegmentEndIndex >= 0 && MoveSegmentEndIndex < Path->GetPathPoints().Num())
		{
			return Path->GetPathPoints()[MoveSegmentEndIndex].Location;
		}
	}

	return INVALID_LOCATION;
}

bool UPathFollowingComponent::HasValidPath() const
{
	return Path && Path->IsValid();
}

void UPathFollowingComponent::UpdatePathSegment()
{
	if (!MovementComp || !Path || Path->GetPathPoints().IsEmpty())
	{
		return;
	}

	FVector CurrentLocation = MovementComp->GetActorFeetLocation();
	
	int32 LastIndex = Path->GetPathPoints().Num() - 1;

	if(HasReachedDestination(CurrentLocation))
	{
		OnPathFinished(EPathFollowingResult::Success, true);
		return;
	}

	while(MoveSegmentEndIndex < LastIndex && HasReachedCurrentTarget(CurrentLocation))
	{
		MoveSegmentStartIndex = MoveSegmentEndIndex;
		MoveSegmentEndIndex++;
	}

	if (MoveSegmentEndIndex == LastIndex && HasReachedDestination(CurrentLocation))
	{
		OnPathFinished(EPathFollowingResult::Success, true);
		return;
	}
}

void UPathFollowingComponent::FollowPathSegment(float DeltaTime)
{
	(void)DeltaTime;

	if (!MovementComp)
	{
		return;
	}

	FVector CurrentLocation = MovementComp->GetActorFeetLocation();
	FVector TargetLocation = GetCurrentTargetLocation();
	if (TargetLocation == INVALID_LOCATION)
	{
		return;
	}

	FVector MoveDirection = FVector(TargetLocation.X - CurrentLocation.X, TargetLocation.Y - CurrentLocation.Y, 0.0f).GetSafeNormal();

	if (MoveDirection != FVector::ZeroVector)
	{
		MovementComp->RequestPathMove(MoveDirection);
	}
}

void UPathFollowingComponent::OnPathFinished(EPathFollowingResult::Type Result, bool bStopMovement)
{
	FAIRequestID FinishedID = CurrentRequestId;
	UPawnMovementComponent* MoveComp = MovementComp;

	Reset();

	if (bStopMovement && MoveComp)
	{
		MoveComp->StopActiveMovement();
	}

	if (FinishedID.IsValid())
	{
		OnRequestFinished.Broadcast(FinishedID, Result);
	}
}

UPawnMovementComponent* UPathFollowingComponent::ResolveMovementComponent()
{
	if (APlayerController* PC = Cast<APlayerController>(GetOwner()))
	{
		APawn* Pawn = PC->GetPawn();
		MovementComp = Pawn ? Pawn->GetMovementComponent() : nullptr;
		return MovementComp;
	}

	if (MovementComp)
	{
		return MovementComp;
	}

	if (APawn* Pawn = Cast<APawn>(GetOwner()))
	{
		MovementComp = Pawn->GetMovementComponent();
		return MovementComp;
	}

	return nullptr;
}

bool UPathFollowingComponent::HasReachedDestination(const FVector& CurrentLocation) const
{
	if (!Path || Path->GetPathPoints().IsEmpty())
	{
		return false;
	}

	const FVector& GoalLocation = Path->GetPathPoints().Last().Location;
	if (fabsf(GoalLocation.Z - CurrentLocation.Z) > VerticalReachTolerance)
	{
		return false;
	}

	const float Dist2DSq = (GoalLocation.X - CurrentLocation.X) * (GoalLocation.X - CurrentLocation.X) + (GoalLocation.Y - CurrentLocation.Y) * (GoalLocation.Y - CurrentLocation.Y);
	const float UseRadius = CurrentMoveRequest.GetAcceptanceRadius() + (CurrentMoveRequest.IsReachTestIncludingAgentRadius() && MovementComp ? MovementComp->GetAgentRadius() : 0.0f);

	return Dist2DSq <= UseRadius * UseRadius;
}

bool UPathFollowingComponent::HasReachedCurrentTarget(const FVector& CurrentLocation) const
{
	if (!Path)
	{
		return false;
	}

	const TArray<FNavPathPoint>& Points = Path->GetPathPoints();
	if (MoveSegmentStartIndex < 0 || MoveSegmentEndIndex < 0 || MoveSegmentEndIndex >= Points.Num())
	{
		return false;
	}

	const FVector& StartLocation = Points[MoveSegmentStartIndex].Location;
	const FVector& TargetLocation = Points[MoveSegmentEndIndex].Location;

	if(fabsf(TargetLocation.Z - CurrentLocation.Z) > VerticalReachTolerance)
	{
		return false;
	}

	const float ToTargetX = TargetLocation.X - CurrentLocation.X;
	const float ToTargetY = TargetLocation.Y - CurrentLocation.Y;
	const float Dist2DSq = ToTargetX * ToTargetX + ToTargetY * ToTargetY;
	if(Dist2DSq <= WaypointReachRadius * WaypointReachRadius)
	{
		return true;
	}

	const float SegX = TargetLocation.X - StartLocation.X;
	const float SegY = TargetLocation.Y - StartLocation.Y;
	const float SegLenSq = SegX * SegX + SegY * SegY;
	if(SegLenSq > SMALL_NUMBER)
	{
		const float Dot2D = SegX * ToTargetX + SegY * ToTargetY;
		if(Dot2D <= 0.0f)
		{
			return true;
		}
	}

	return false;
}

void UPathFollowingComponent::Reset()
{
	Status = EPathFollowingStatus::Idle;
	CurrentRequestId = FAIRequestID::InvalidRequest;

	Path.reset();

	CurrentMoveRequest = FAIMoveRequest();

	MoveSegmentStartIndex = 0;
	MoveSegmentEndIndex = 1;
}
