#include "EnginePCH.h"
#include "SkeletalMeshComponent.h"
#include "Asset/AssetManager.h"
#include "Render/RenderCommand.h"
#include "Render/SkeletalMesh.h"
#include "Render/Material.h"
#include "Engine/PrimitiveSceneProxy.h"

USkeletalMeshComponent::USkeletalMeshComponent()
{
	PrimaryComponentTick.bCanEverTick = true;

	SetSkeletalMesh(UAssetManager::GetAssetByPath<USkeletalMesh>("Models/AllMight/SK_AllMight_root.fbxbin"));
}

USkeletalMeshComponent::~USkeletalMeshComponent()
{
	DestroyRenderMesh();
}

void USkeletalMeshComponent::BeginPlay()
{
	Super::BeginPlay();
	EnsurePoseInitialized();
}

void USkeletalMeshComponent::TickComponent(float DeltaTime)
{
	Super::TickComponent(DeltaTime);

}

void USkeletalMeshComponent::SetSkeletalMesh(USkeletalMesh* InSkeletalMesh)
{
	if (SkeletalMesh == InSkeletalMesh)
	{
		return;
	}

	SkeletalMesh = InSkeletalMesh;
	InitPoseFromMesh();
	ClearOverrideMaterials();
	MarkRenderStateDirty();
	OnTransformDirty();
}

const FStaticMeshData* USkeletalMeshComponent::GetMeshData() const
{
	return SkeletalMesh ? &SkeletalMesh->GetMeshData() : nullptr;
}

int32 USkeletalMeshComponent::GetNumMaterials() const
{
	return SkeletalMesh ? static_cast<int32>(SkeletalMesh->GetMeshData().MaterialSlots.Num()) : 0;
}

FString USkeletalMeshComponent::GetMaterialSlotName(int32 SlotIndex) const
{
	if (!SkeletalMesh || SlotIndex < 0 || SlotIndex >= GetNumMaterials())
	{
		return FString();
	}

	return SkeletalMesh->GetMeshData().MaterialSlots[SlotIndex].Name;
}

UMaterial* USkeletalMeshComponent::GetDefaultMaterial(int32 SlotIndex) const
{
	if (!SkeletalMesh)
	{
		return nullptr;
	}

	// UStaticMesh::GetMaterial과 같은 규칙: 슬롯 머티리얼이 없으면 DefaultMaterial
	const TArray<UMaterial*>& Materials = SkeletalMesh->Materials;
	if (SlotIndex >= 0 && SlotIndex < static_cast<int32>(Materials.Num()) && Materials[SlotIndex])
	{
		return Materials[SlotIndex];
	}
	return UAssetManager::GetAssetByPath<UMaterial>("DefaultMaterial");
}

int32 USkeletalMeshComponent::FindBoneIndex(const FString& BoneName) const
{
	return SkeletalMesh ? SkeletalMesh->RefSkeleton.FindBoneIndex(BoneName) : -1;
}

void USkeletalMeshComponent::SetBoneLocalTransform(int32 BoneIndex, const FTransform& LocalTransform)
{
	EnsurePoseInitialized();
	if (!IsValidBoneIndex(BoneIndex))
	{
		return;
	}

	BoneSpaceTransforms[BoneIndex] = LocalTransform;
	RefreshBoneTransforms();
}

void USkeletalMeshComponent::SetBoneRotation(int32 BoneIndex, const FRotator& Rotation)
{
	EnsurePoseInitialized();
	if (!IsValidBoneIndex(BoneIndex))
	{
		return;
	}

	// 행벡터 규칙: 먼저 본 원점에서 회전, 그다음 기준 자세(부모까지의 거리 포함)
	// 위치 / 스케일은 기준 자세 그대로 두고 회전만 Rotate * RefRotation으로 합친다 (비균등 스케일이면 근사)
	const FTransform& Ref = SkeletalMesh->RefSkeleton.RefBonePose[BoneIndex];
	const FMatrix Rotate = Rotation.Quaternion().ToFMatrix();
	BoneSpaceTransforms[BoneIndex] = Ref;
	BoneSpaceTransforms[BoneIndex].Rotation = MatrixToRotator(Rotate * Ref.Rotation.Quaternion().ToFMatrix());
	RefreshBoneTransforms();
}

void USkeletalMeshComponent::ResetToRefPose()
{
	EnsurePoseInitialized();
	if (!SkeletalMesh)
	{
		return;
	}

	BoneSpaceTransforms = SkeletalMesh->RefSkeleton.RefBonePose;
	RefreshBoneTransforms();
}

FVector USkeletalMeshComponent::GetBoneLocation(int32 BoneIndex) const
{
	if (BoneIndex < 0 || BoneIndex >= ComponentSpaceTransforms.Num())
	{
		return FVector::ZeroVector;
	}

	const FMatrix& M = ComponentSpaceTransforms[BoneIndex];
	return FVector(M.M[3][0], M.M[3][1], M.M[3][2]);
}


void USkeletalMeshComponent::InitPoseFromMesh()
{
	BoneSpaceTransforms.Reset();
	ComponentSpaceTransforms.Reset();
	SkinningMatrices.Reset();
	SkinnedVertices.Reset();
	DestroyRenderMesh();
	PoseSourceMesh = SkeletalMesh;

	if (!SkeletalMesh)
	{
		return;
	}

	// 임포터가 저장한 기준 자세(FTransform, 부모 상대)를 그대로 시작 포즈로
	BoneSpaceTransforms = SkeletalMesh->RefSkeleton.RefBonePose;
	ComponentSpaceTransforms.SetNum(BoneSpaceTransforms.Num());
	SkinningMatrices.SetNum(BoneSpaceTransforms.Num());

	CreateRenderMesh();
	RefreshBoneTransforms();
}

void USkeletalMeshComponent::EnsurePoseInitialized()
{
	if (SkeletalMesh != PoseSourceMesh)
	{
		InitPoseFromMesh();
		MarkRenderStateDirty();
	}
}

void USkeletalMeshComponent::RefreshBoneTransforms()
{
	if (!SkeletalMesh)
	{
		return;
	}

	const FReferenceSkeleton& Skeleton = SkeletalMesh->RefSkeleton;
	const TArray<FMatrix>& InvBind = SkeletalMesh->RefBasesInvMatrix;
	if (InvBind.Num() != BoneSpaceTransforms.Num())
	{
		HTR_LOG(Error, "[Skel] RefBasesInvMatrix count mismatch: {} vs {}", InvBind.Num(), BoneSpaceTransforms.Num());
		return;
	}

	// 부모가 항상 앞 번호라서 앞에서부터 한 번만 돌면 된다 (FReferenceSkeleton::Validate가 보장)
	for (int32 i = 0; i < BoneSpaceTransforms.Num(); ++i)
	{
		const int32 Parent = Skeleton.RefBoneInfo[i].ParentIndex;
		const FMatrix Local = BoneSpaceTransforms[i].GetLocalMatrix();
		ComponentSpaceTransforms[i] = (Parent < 0)
			? Local
			: Local * ComponentSpaceTransforms[Parent];

		SkinningMatrices[i] = InvBind[i] * ComponentSpaceTransforms[i];
	}

	UpdateSkinnedVertices();
}

void USkeletalMeshComponent::CreateRenderMesh()
{
	DestroyRenderMesh();
	if (!SkeletalMesh)
	{
		return;
	}

	// LOD0만 사용한다
	const FStaticMeshData& Source = SkeletalMesh->GetMeshData();
	const uint32 VertexCount = static_cast<uint32>(Source.Vertices.Num());
	const uint32 IndexCount = static_cast<uint32>(Source.Indices.Num());
	if (VertexCount == 0 || IndexCount == 0)
	{
		return;
	}

	UStaticMesh* Mesh = NewObject<UStaticMesh>();
	Mesh->bInternalOnly = true;

	Mesh->MeshData = Source;

	Mesh->VertexBuffer = RenderCommand::CreateDynamicVertexBuffer(sizeof(FVertex) * VertexCount, sizeof(FVertex));
	Mesh->IndexBuffer = RenderCommand::CreateStaticIndexBuffer(Source.Indices.GetData(), IndexCount);
	if (!Mesh->VertexBuffer || !Mesh->IndexBuffer)
	{
		HTR_LOG(Error, "[Skel] Failed to create skinned render buffers");
		delete Mesh;
		return;
	}

	for (int32 Slot = 0; Slot < GetNumMaterials(); ++Slot)
	{
		Mesh->Materials.Add(GetDefaultMaterial(Slot));
	}

	Mesh->RebuildRenderData();
	RenderMesh = Mesh;
	SkinnedVertices = Source.Vertices;
}

void USkeletalMeshComponent::DestroyRenderMesh()
{
	delete RenderMesh;
	RenderMesh = nullptr;
}

void USkeletalMeshComponent::UpdateSkinnedVertices()
{
	if (!SkeletalMesh || !RenderMesh)
	{
		return;
	}

	const FStaticMeshData& Source = SkeletalMesh->GetMeshData();
	const FSkinWeightData& Skin = SkeletalMesh->GetSkinWeights();
	const int32 VertexCount = Source.Vertices.Num();
	const int32 BoneCount = SkinningMatrices.Num();
	if (Skin.InfluenceBones.Num() != VertexCount || Skin.InfluenceWeights.Num() != VertexCount)
	{
		HTR_LOG(Error, "[Skel] Skin weight count mismatch: vertices={} weights={}", VertexCount, Skin.InfluenceWeights.Num());
		return;
	}
	SkinnedVertices.SetNum(VertexCount);

	for (int32 v = 0; v < VertexCount; ++v)
	{
		const FVertex& Bind = Source.Vertices[v];
		const std::array<uint16, 4>& Bones = Skin.InfluenceBones[v];
		const std::array<float, 4>& Weights = Skin.InfluenceWeights[v];
		const FVector BindTangent(Bind.Tangent.X, Bind.Tangent.Y, Bind.Tangent.Z);

		FVector Position = FVector::ZeroVector;
		FVector Normal = FVector::ZeroVector;
		FVector Tangent = FVector::ZeroVector;

		// LBS: 붙어 있는 본(최대 4개)의 행렬로 각각 옮긴 뒤 가중치만큼 섞는다
		for (int32 k = 0; k < 4; ++k)
		{
			const float W = Weights[k];
			if (W <= 0.0f || Bones[k] >= BoneCount)
			{
				continue;
			}

			const FMatrix& M = SkinningMatrices[Bones[k]];
			Position += M.TransformPosition(Bind.Position) * W;
			Normal += M.TransformVector(Bind.Normal) * W;
			Tangent += M.TransformVector(BindTangent) * W;
		}

		FVertex& Out = SkinnedVertices[v];
		Out = Bind;
		Out.Position = Position;
		Out.Normal = Normal.GetSafeNormal();
		const FVector T = Tangent.GetSafeNormal();
		Out.Tangent = FVector4(T.X, T.Y, T.Z, Bind.Tangent.W);
	}

	RenderCommand::UpdateBufferData(RenderMesh->VertexBuffer.get(), SkinnedVertices.GetData(),
		sizeof(FVertex) * static_cast<uint32>(VertexCount));

	// 정점이 바뀌었으므로 캐시된 그림자(Spot/Point는 투영이 고정이라 계속 Hit)를 무효화한다
	if (FPrimitiveSceneProxy* Proxy = GetSceneProxy())
	{
		Proxy->MarkShadowDirty();
	}
}


void USkeletalMeshComponent::SubmitToRenderQueue(FRenderQueue& Queue)
{
	const FPrimitiveSceneProxy* Proxy = GetSceneProxy();
	if (!RenderMesh || !Proxy)
	{
		return;
	}
	const FMeshRenderState* State = Proxy->GetRenderState();
	if (!State)
	{
		return;
	}

	if (State->LODCount == 0)
	{
		return;
	}

	// 스켈레탈 메시는 LOD0만 쓰므로 LOD0의 모든 섹션(머티리얼 슬롯)을 제출한다
	const FCachedMeshLOD& LOD = State->LODs[0];
	for (uint32 I = 0; I < LOD.NumSections; ++I)
	{
		const FCachedMeshSection& Section = State->Sections[LOD.FirstSection + I];
		FRenderPacket& Packet = Queue.AddDefaulted_GetRef();
		Packet.Proxy = Proxy;
		Packet.Mesh = RenderMesh;
		Packet.Material = Section.Material;
		Packet.StartIndex = Section.StartIndex;
		Packet.IndexCount = Section.IndexCount;
		Packet.LODIndex = 0;
	}
}

void USkeletalMeshComponent::LogBoneTransforms() const
{
	if (!SkeletalMesh)
	{
		HTR_LOG(Warning, "[SkelTest] No skeletal mesh");
		return;
	}

	const FReferenceSkeleton& Skeleton = SkeletalMesh->RefSkeleton;
	for (int32 i = 0; i < ComponentSpaceTransforms.Num(); ++i)
	{
		const FVector Location = GetBoneLocation(i);
		HTR_LOG(Info, "[SkelTest] Bone{} '{}' pos=({:.2f}, {:.2f}, {:.2f})",
			i, Skeleton.RefBoneInfo[i].Name, Location.X, Location.Y, Location.Z);
	}
}

void USkeletalMeshComponent::LogSkinningMatrices() const
{
	if (!SkeletalMesh)
	{
		return;
	}

	const FReferenceSkeleton& Skeleton = SkeletalMesh->RefSkeleton;
	for (int32 i = 0; i < SkinningMatrices.Num(); ++i)
	{
		float MaxError = 0.0f;
		for (int32 r = 0; r < 4; ++r)
		{
			for (int32 c = 0; c < 4; ++c)
			{
				const float Expected = (r == c) ? 1.0f : 0.0f;
				MaxError = FMath::Max(MaxError, std::fabs(SkinningMatrices[i].M[r][c] - Expected));
			}
		}
		HTR_LOG(Info, "[SkelTest] Skin{} '{}' identityError={:.4f}", i, Skeleton.RefBoneInfo[i].Name, MaxError);
	}
}
