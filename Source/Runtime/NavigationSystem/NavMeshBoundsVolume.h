#pragma once

#include "GameFramework/Actor.h"
#include "NavMeshBoundsVolume.generated.h"

class UBoxComponent;

UCLASS()
class ANavMeshBoundsVolume : public AActor
{
	GENERATED_BODY()

public:
	ANavMeshBoundsVolume();

	FBox GetBounds() const;

private:
	UBoxComponent* BoxComponent = nullptr;
};