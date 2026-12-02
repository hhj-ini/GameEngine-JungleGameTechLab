#pragma once

#include "Actor.h"
#include "PlayerStart.generated.h"

class UBillboardComponent;

UCLASS()
class APlayerStart : public AActor
{
	GENERATED_BODY()

public:
	APlayerStart();

	UPROPERTY(EditAnywhere)
	FString PlayerStartTag;

private:
	UBillboardComponent* BillboardComponent = nullptr;
};