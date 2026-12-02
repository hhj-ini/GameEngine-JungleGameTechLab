#include "EnginePCH.h"
#include "PawnMovementComponent.h"
#include "GameFramework/Pawn.h"

void UPawnMovementComponent::InitializeComponent()
{
	Super::InitializeComponent();
	PawnOwner = Cast<APawn>(GetOwner());
}

void UPawnMovementComponent::AddInputVector(const FVector& WorldVector)
{
	if (PawnOwner) PawnOwner->Internal_AddMovementInput(WorldVector);
}

FVector UPawnMovementComponent::GetPendingInputVector() const
{
	return PawnOwner ? PawnOwner->Internal_GetPendingMovementInputVector() : FVector::ZeroVector;
}

FVector UPawnMovementComponent::GetLastInputVector() const
{
	return PawnOwner ? PawnOwner->Internal_GetLastMovementInputVector() : FVector::ZeroVector;
}

FVector UPawnMovementComponent::ConsumeInputVector()
{
	return PawnOwner ? PawnOwner->Internal_ConsumeMovementInputVector() : FVector::ZeroVector;
}

void UPawnMovementComponent::RequestPathMove(const FVector& MoveInput)
{
	if (PawnOwner)
	{
		PawnOwner->AddMovementInput(MoveInput, 1.0f);
	}
}

void UPawnMovementComponent::RequestDirectMove(const FVector& MoveVelocity, bool bForceMaxSpeed)
{
	(void)bForceMaxSpeed;
	RequestPathMove(MoveVelocity.GetSafeNormal());
}

void UPawnMovementComponent::StopActiveMovement()
{
	StopMovementImmediately();
}

FVector UPawnMovementComponent::GetActorFeetLocation() const
{
	if (UpdatedComponent)
	{
		return UpdatedComponent->GetWorldLocation();
	}
	return PawnOwner ? PawnOwner->GetActorLocation() : FVector::ZeroVector;
}

float UPawnMovementComponent::GetAgentRadius() const
{
	return 0.35f;
}
