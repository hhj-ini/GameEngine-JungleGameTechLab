#include "EnginePCH.h"
#include "PlayerStart.h"

#include "Components/BillboardComponent.h"
#include "Asset/AssetManager.h"

APlayerStart::APlayerStart()
{
	BillboardComponent = CreateDefaultSubobject<UBillboardComponent>("UBillboardComponent");
	BillboardComponent->SetEditorIcon(true);
	BillboardComponent->SetIconSize(2.0f);
	BillboardComponent->SetHiddenInGame(true);
	BillboardComponent->SetHiddenInDetails(true);
	BillboardComponent->SetupAttachment(GetRootComponent());

	UMaterial* Base = UAssetManager::GetAssetByPath<UMaterial>("BillboardMaterial");
	// 전용 아이콘이 생기면 Engine/Icons/PlayerStart.png로 바꾼다
	UTexture2D* Icon = UAssetManager::Get().LoadTexture("Engine/Icons/PlayerStart.png");
	if (Base && Icon)
	{
		UMaterial* IconMat = UMaterial::CreateInstance(Base);
		IconMat->Textures[0] = Icon;
		BillboardComponent->SetMaterial(0, IconMat);
	}
}
