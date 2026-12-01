#include "EnginePCH.h"
#include "StaticMeshComponent.h"
#include "Asset/AssetManager.h"
#include "Render/RenderCommand.h"

#include "Engine/PrimitiveSceneProxy.h"
#include "GameFramework/Pawn.h"
#include "NavigationSystem/NavigationSystemHelpers.h"


// StaticMesh 컴포넌트를 초기화한다.
UStaticMeshComponent::UStaticMeshComponent()
{
	StaticMesh = UAssetManager::GetAssetByPath<UStaticMesh>("Cube");
	bCanEverAffectNavigation = true;
}

// StaticMesh 컴포넌트의 소멸을 처리한다.
UStaticMeshComponent::~UStaticMeshComponent()
{
}

// 부모 컴포넌트의 시작 처리를 호출한다.
void UStaticMeshComponent::BeginPlay()
{
	Super::BeginPlay();
}

// 부모 컴포넌트의 프레임 갱신을 호출한다.
void UStaticMeshComponent::TickComponent(float DeltaTime)
{
	Super::TickComponent(DeltaTime);
}

void UStaticMeshComponent::SetStaticMesh(UStaticMesh* InStaticMesh)
{
	if (StaticMesh == InStaticMesh)
		return;

	StaticMesh = InStaticMesh;
	ClearOverrideMaterials();
	MarkRenderStateDirty();
	OnTransformDirty();

	// 메시가 바뀌면 형상이 달라진다. 등록된 상태라면 바디를 새로 만든다 (메시가 없어지면 Destroy만 된다).
	if (IsRegistered())
	{
		DestroyPhysicsState();
		CreatePhysicsState();
	}
}

int32 UStaticMeshComponent::GetNumMaterials() const
{
	return StaticMesh ? static_cast<int32>(StaticMesh->GetMeshData().MaterialSlots.Num()) : 0;
}

FString UStaticMeshComponent::GetMaterialSlotName(int32 SlotIndex) const
{
	if (!StaticMesh || SlotIndex < 0 || SlotIndex >= GetNumMaterials())
		return FString();
	return StaticMesh->GetMeshData().MaterialSlots[SlotIndex].Name;
}

UMaterial* UStaticMeshComponent::GetDefaultMaterial(int32 SlotIndex) const
{
	return StaticMesh ? StaticMesh->GetMaterial(static_cast<uint32>(SlotIndex)) : nullptr;
}

void UStaticMeshComponent::SubmitToRenderQueue(FRenderQueue& RenderQueue, const FViewContext& ViewContext)
{
	if (!StaticMesh) return;

    const FPrimitiveSceneProxy* Proxy = GetSceneProxy();
    if (!StaticMesh || !Proxy) return;
    const FMeshRenderState* State = Proxy->GetRenderState();
    if (!State) return;
    for (uint32 I = 0; I < State->Sections.Num(); ++I)
    {
        const FCachedMeshSection& Section = State->Sections[I];
        FRenderPacket& Packet = RenderQueue.AddDefaulted_GetRef();
        Packet.Proxy = Proxy;
        Packet.Mesh = StaticMesh;
        Packet.Material = Section.Material;
        Packet.StartIndex = Section.StartIndex;
        Packet.IndexCount = Section.IndexCount;
    }
}

/*
// Section별 Material·Texture와 인덱스 범위를 보존해 패킷을 제출한다.
void UStaticMeshComponent::SubmitToRenderQueue(TQueue<FRenderPacket>& RenderQueue)
{
	if (!StaticMesh)
		return;

	const FStaticMeshData& MeshData = StaticMesh->GetMeshData();

	for (const FStaticMeshSection& Section : MeshData.Sections)
	{
		// 슬롯마다 덮어쓰기가 있으면 그것, 없으면 메시(OBJ/MTL)의 기본 머티리얼
		UMaterial* SectionMaterial = GetMaterial(static_cast<int32>(Section.MaterialSlotIndex));
		if (!SectionMaterial)
			continue;

		FRenderPacket rp;
		rp.mesh = StaticMesh;
		rp.model = GetWorldMatrix();
		rp.StartIndex = Section.StartIndex;
		rp.IndexCount = Section.IndexCount;
		rp.material = SectionMaterial;

		RenderQueue.Enqueue(rp);
	}
}
*/

bool UStaticMeshComponent::IsNavigationRelevant() const
{
	return Super::IsNavigationRelevant()
		&& !bEditorIcon
		&& GetMeshData() != nullptr
		&& Cast<APawn>(GetOwner()) == nullptr;
}

bool UStaticMeshComponent::DoCustomNavigableGeometryExport(FNavigableGeometryExport& GeomExport) const
{
	const FStaticMeshData* MeshData = GetMeshData();
	if (MeshData == nullptr || MeshData->Vertices.IsEmpty() || MeshData->Indices.Num() < 3)
	{
		return false;
	}

	TArray<FVector> Positions;
	Positions.Reserve(MeshData->Vertices.Num());
	for (const FVertex& Vertex : MeshData->Vertices)
	{
		Positions.Add(Vertex.Position);
	}

	TArray<int32> IntIndices;
	IntIndices.Reserve(MeshData->Indices.Num());
	for (uint32 Index : MeshData->Indices)
	{
		IntIndices.Add(static_cast<int32>(Index));
	}

	GeomExport.ExportCustomMesh(
		Positions.GetData(),
		static_cast<int32>(Positions.Num()),
		IntIndices.GetData(),
		static_cast<int32>(IntIndices.Num()),
		GetWorldMatrix());

	return true;
}
