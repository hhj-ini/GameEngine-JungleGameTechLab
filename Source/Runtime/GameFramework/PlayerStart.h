#pragma once

#include "Actor.h"
#include "PlayerStart.generated.h"

class UBillboardComponent;
class UCapsuleComponent;

UCLASS()
class APlayerStart : public AActor
{
	GENERATED_BODY()

public:
	APlayerStart();

	UPROPERTY(EditAnywhere)
	FString PlayerStartTag;

	UCapsuleComponent* GetCapsuleComponent() const { return CapsuleComponent; }

private:
	UCapsuleComponent* CapsuleComponent = nullptr;
	UBillboardComponent* BillboardComponent = nullptr;
};