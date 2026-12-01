#include "EnginePCH.h"
#include "NavMeshPath.h"

void FNavMeshPath::ResetForRepath()
{
	Super::ResetForRepath();

	PathCorridor.Reset();
	PathCorridorCost.Reset();
	bStringPulled = false;
}
