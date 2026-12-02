#include "EnginePCH.h"

#include "LightActorBase.h"
#include "Asset/AssetManager.h"

ALightActorBase::ALightActorBase() {}

void ALightActorBase::SetupLightRoot(ULightComponent* LightComponent, const FString& IconPath)
{
    SetRootComponent(LightComponent);

    BillboardComponent = CreateDefaultSubobject<UBillboardComponent>("UBillboardComponent");
    BillboardComponent->SetEditorIcon(true);
	BillboardComponent->SetHiddenInGame(true);
    BillboardComponent->SetIconSize(2.0f);
    BillboardComponent->SetupAttachment(LightComponent);
    BillboardComponent->SetTintSource(LightComponent);
    BillboardComponent->bCastShadow = false;
    BillboardComponent->bReceiveShadow = false;

    UMaterial* Base = UAssetManager::GetAssetByPath<UMaterial>("BillboardMaterial");
    UTexture2D* Icon = UAssetManager::Get().LoadTexture(IconPath);
    if (Base && Icon)
    {
        UMaterial* IconMat = UMaterial::CreateInstance(Base, BillboardComponent);   // 빌보드가 주인. 바뀌거나 지워질 때 함께 지운다
        IconMat->Textures[0] = Icon;                 
        BillboardComponent->SetMaterial(0, IconMat);
    }
}
