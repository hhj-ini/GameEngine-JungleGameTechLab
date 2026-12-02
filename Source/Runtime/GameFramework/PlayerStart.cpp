#include "EnginePCH.h"
#include "PlayerStart.h"

#include "Components/CapsuleComponent.h"
#include "Components/BillboardComponent.h"
#include "Asset/AssetManager.h"

APlayerStart::APlayerStart()
{
	// 루트 = 캡슐. 캐릭터도 캡슐 중심이 루트라서, 이 캡슐 바닥을 땅에 맞추면 그대로 스폰 높이가 된다
	CapsuleComponent = CreateDefaultSubobject<UCapsuleComponent>("CapsuleComponent");
	CapsuleComponent->CapsuleHalfHeight = 0.84f;   // KurisuCharacter와 같은 크기 (m)
	CapsuleComponent->CapsuleRadius = 0.35f;
	CapsuleComponent->ShapeColor = FColor(255, 170, 40, 255);   // 콜리전 도형(초록)과 구분되게 주황
	// 자리 표시용
	CapsuleComponent->BodyInstance.CollisionEnabled = ECollisionEnabled::NoCollision;
	CapsuleComponent->bGenerateOverlapEvents = false;
	SetRootComponent(CapsuleComponent);

	BillboardComponent = CreateDefaultSubobject<UBillboardComponent>("UBillboardComponent");
	BillboardComponent->SetEditorIcon(true);
	BillboardComponent->SetIconSize(0.5f);
	BillboardComponent->SetHiddenInGame(true);
	BillboardComponent->SetHiddenInDetails(true);
	BillboardComponent->SetupAttachment(CapsuleComponent);

	UMaterial* Base = UAssetManager::GetAssetByPath<UMaterial>("BillboardMaterial");
	UTexture2D* Icon = UAssetManager::Get().LoadTexture("Engine/Icons/PlayerStart.png");
	if (Base && Icon)
	{
		UMaterial* IconMat = UMaterial::CreateInstance(Base, BillboardComponent);   // 빌보드가 주인. 바뀌거나 지워질 때 함께 지운다
		IconMat->Textures[0] = Icon;
		BillboardComponent->SetMaterial(0, IconMat);
	}
}