#pragma once

#include "GameFramework/Actor.h"

class UDecalComponent;
class UBillboardComponent;

// 조명 계산 없이 스포트라이트처럼 보이게 하는 액터.
// 빌보드가 빛의 원천을 보여 주고, 아래로 쏘는 Additive 데칼이 바닥에 빛 웅덩이를 더한다.
class AFakeSpotLightActor : public AActor
{
	DECLARE_CLASS(AFakeSpotLightActor, AActor)

public:
	AFakeSpotLightActor();
	virtual ~AFakeSpotLightActor() override = default;

	AFakeSpotLightActor(const AFakeSpotLightActor&) = delete;
	AFakeSpotLightActor& operator=(const AFakeSpotLightActor&) = delete;

	UDecalComponent* GetDecal() const;
	UBillboardComponent* GetBillboard() const;

private:
	UBillboardComponent* Billboard = nullptr;
	UDecalComponent* Decal = nullptr;
};
