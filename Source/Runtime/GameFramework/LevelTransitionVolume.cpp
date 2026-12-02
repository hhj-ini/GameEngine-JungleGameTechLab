#include "EnginePCH.h"
#include "LevelTransitionVolume.h"

#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Engine/GameplayStatics.h"
#include "GameFramework/Pawn.h"

ALevelTransitionVolume::ALevelTransitionVolume()
{
	BoxComponent = CreateDefaultSubobject<UBoxComponent>("BoxComponent");
	BoxComponent->BoxExtent = FVector(1.0f, 1.0f, 1.5f);   // 2m x 2m x 3m. 캐릭터가 걸어 들어갈 크기
	BoxComponent->BodyInstance.CollisionEnabled = ECollisionEnabled::QueryOnly;   // + 겹침 이벤트 = 트리거
	BoxComponent->bGenerateOverlapEvents = true;
	BoxComponent->ShapeColor = FColor(80, 160, 255, 255);   // 파랑: 다른 도형과 구분
	SetRootComponent(BoxComponent);
}

void ALevelTransitionVolume::BeginPlay()
{
	Super::BeginPlay();
	bTriggered = false;
	BoxComponent->OnComponentBeginOverlap.AddDynamic(this, &ALevelTransitionVolume::OnBoxBeginOverlap);
}

void ALevelTransitionVolume::EndPlay()
{
	if (BoxComponent)
		BoxComponent->OnComponentBeginOverlap.RemoveAll(this);
	Super::EndPlay();
}

void ALevelTransitionVolume::OnBoxBeginOverlap(UPrimitiveComponent* Self, AActor* OtherActor, UPrimitiveComponent* OtherComp)
{
	if (bTriggered) return;

	UWorld* World = GetWorld();
	if (!World || !OtherActor || OtherActor != World->GetPlayerPawn()) return;
	if (TargetLevel.empty())
	{
		KRS_LOG(Warning, "[LevelTransition] {} has no TargetLevel", GetName());
		return;
	}

	bTriggered = true;
	KRS_LOG(Info, "[LevelTransition] {} -> {} (start '{}')", GetName(), TargetLevel, TargetPlayerStartTag);
	UGameplayStatics::OpenLevel(World, TargetLevel, TargetPlayerStartTag);
}