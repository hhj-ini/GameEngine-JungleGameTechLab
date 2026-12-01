#include "EnginePCH.h"
#include "NavMeshBoundsVolume.h"
#include "Components/BoxComponent.h"

ANavMeshBoundsVolume::ANavMeshBoundsVolume()
{
	BoxComponent = CreateDefaultSubobject<UBoxComponent>("BoxComponent");
	if (BoxComponent)
	{
		BoxComponent->BodyInstance.CollisionEnabled = ECollisionEnabled::NoCollision;
		BoxComponent->bGenerateOverlapEvents = false;
	}
	SetRootComponent(BoxComponent);
}

FBox ANavMeshBoundsVolume::GetBounds() const
{
	if (!BoxComponent)
	{
		return FBox{ FVector::ZeroVector, FVector::ZeroVector };
	}
	return BoxComponent->CalcBounds();
}
