#pragma once

#include "GameFramework/Actor.h"

class UDecalComponent;
class UBillboardComponent;

class ADecalActor : public AActor
{
	DECLARE_CLASS(ADecalActor, AActor)
public:
	ADecalActor();
	UDecalComponent* GetDecal() const;

private:
	UDecalComponent* Decal = nullptr;
	UBillboardComponent* Icon = nullptr;
};
