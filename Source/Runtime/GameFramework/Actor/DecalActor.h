#pragma once

#include "GameFramework/Actor.h"

class UDecalComponent;
class UBillboardComponent;

// DecalComponent를 루트로 갖는 액터. 에디터에서는 빌보드 아이콘으로 위치를 표시한다.
class ADecalActor : public AActor
{
	DECLARE_CLASS(ADecalActor, AActor)

public:
	ADecalActor();
	virtual ~ADecalActor() override = default;

	ADecalActor(const ADecalActor&) = delete;
	ADecalActor& operator=(const ADecalActor&) = delete;

	UDecalComponent* GetDecal() const;

private:
	UDecalComponent* Decal = nullptr;
	UBillboardComponent* Icon = nullptr;
};
