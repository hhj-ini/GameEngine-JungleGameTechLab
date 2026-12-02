#pragma once

#include "Actor.h"
#include "LevelTransitionVolume.generated.h"

class UBoxComponent;
class UPrimitiveComponent;

// 플레이어가 들어오면 TargetLevel로 넘어가고, 그 레벨에서 TargetPlayerStartTag인 PlayerStart에 선다
UCLASS()
class ALevelTransitionVolume : public AActor
{
	GENERATED_BODY()

public:
	ALevelTransitionVolume();

	virtual void BeginPlay() override;
	virtual void EndPlay() override;

	// 씬 이름 또는 경로. OpenLevel과 같은 규칙
	UPROPERTY(EditAnywhere)
	FString TargetLevel;

	// 도착할 PlayerStart의 Tag. 비면 그 레벨의 기본 PlayerStart
	UPROPERTY(EditAnywhere)
	FString TargetPlayerStartTag;

private:
	void OnBoxBeginOverlap(UPrimitiveComponent* Self, AActor* OtherActor, UPrimitiveComponent* OtherComp);

	UBoxComponent* BoxComponent = nullptr;
	bool bTriggered = false;   // 한 번 넘기면 끝. 실제 전환은 다음 Tick이라 그 사이 겹침이 또 올 수 있다
};