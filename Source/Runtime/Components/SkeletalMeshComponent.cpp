#include "EnginePCH.h"
#include "SkeletalMeshComponent.h"
#include "Asset/AssetManager.h"
#include "Render/RenderCommand.h"

USkeletalMeshComponent::USkeletalMeshComponent()
{
	PrimaryComponentTick.bCanEverTick = true;

	SetSkeletalMesh(UAssetManager::GetAssetByPath<USkeletalMesh>("TestArm"));

	//Test용
	SetBoneRotation(FindBoneIndex("Elbow"), FRotator(0.0f, 0.0f, 60.f));
	SetBoneRotation(FindBoneIndex("Wrist"), FRotator(30.0f, 0.0f, 0.f));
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
	return SkeletalMesh? SkeletalMesh->GetMaterial(static_cast<uint32>(SlotIndex)) : nullptr;
}

int32 USkeletalMeshComponent::FindBoneIndex(const FString& BoneName) const
{
	return SkeletalMesh ? SkeletalMesh->GetRefSkeleton().FindBoneIndex(BoneName) : -1;
}

void USkeletalMeshComponent::SetBoneLocalTransform(int32 BoneIndex, const FMatrix& LocalTransform)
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

	const FMatrix Rotate = Rotation.Quaternion().ToFMatrix();
	BoneSpaceTransforms[BoneIndex] = Rotate * SkeletalMesh->GetRefSkeleton().RefBonePose[BoneIndex];
	RefreshBoneTransforms();
}

void USkeletalMeshComponent::ResetToRefPose()
{
	EnsurePoseInitialized();
	if (!SkeletalMesh)
	{
		return;
	}

	BoneSpaceTransforms = SkeletalMesh->GetRefSkeleton().RefBonePose;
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

	BoneSpaceTransforms = SkeletalMesh->GetRefSkeleton().RefBonePose;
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

	const FReferenceSkeleton& Skeleton = SkeletalMesh->GetRefSkeleton();
	const TArray<FMatrix>& InvBind = SkeletalMesh->GetMeshData().RefBasesInvMatrix;

	for (int32 i = 0; i < BoneSpaceTransforms.Num(); ++i)
	{
		const int32 Parent = Skeleton.GetParentIndex(i);
		ComponentSpaceTransforms[i] = (Parent <0)
			? BoneSpaceTransforms[i]
			: BoneSpaceTransforms[i] * ComponentSpaceTransforms[Parent];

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

	const FSkeletalMeshData& Source = SkeletalMesh->GetMeshData();
	const uint32 VertexCount = static_cast<uint32>(Source.Vertices.Num());
	const uint32 IndexCount = static_cast<uint32>(Source.Indices.Num());

	UStaticMesh* Mesh = NewObject<UStaticMesh>();
	Mesh->bInternalOnly = true;

	Mesh->MeshData = static_cast<const FStaticMeshData&>(Source);

	Mesh->VertexBuffer = RenderCommand::CreateDynamicVertexBuffer(sizeof(FVertex) * VertexCount, sizeof(FVertex));
	Mesh->IndexBuffer = RenderCommand::CreateStaticIndexBuffer(Source.Indices.GetData(), IndexCount);
	if (!Mesh->VertexBuffer || !Mesh->IndexBuffer)
	{
		HTR_LOG(Error, "[SkelTest] Failed to create skinned render buffers");
		delete Mesh;
		return;
	}

	for (int32 Slot = 0; Slot < GetNumMaterials(); ++Slot)
	{
		Mesh->Materials.Add(SkeletalMesh->GetMaterial(static_cast<uint32>(Slot)));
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

	const FSkeletalMeshData& Source = SkeletalMesh->GetMeshData();
	const int32 VertexCount = Source.Vertices.Num();
	SkinnedVertices.SetNum(VertexCount);

	for (int32 v = 0; v < VertexCount; ++v)
	{
		const FVertex& Bind = Source.Vertices[v];
		const FSkinWeight& Weight = Source.SkinWeights[v];
		const FVector BindTangent(Bind.Tangent.X, Bind.Tangent.Y, Bind.Tangent.Z);

		FVector Position = FVector::ZeroVector;
		FVector Normal = FVector::ZeroVector;
		FVector Tangent = FVector::ZeroVector;

		for (int32 k = 0; k < 4; ++k)
		{
			const float W = Weight.BoneWeights[k];
			if (W <= 0.0f)
			{
				continue;
			}

			const FMatrix& Skin = SkinningMatrices[Weight.BoneIndices[k]];
			Position += Skin.TransformPosition(Bind.Position) * W;
			Normal += Skin.TransformVector(Bind.Normal) * W;
			Tangent += Skin.TransformVector(BindTangent) * W;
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
}


void USkeletalMeshComponent::LogBoneTransforms() const
{
	if (!SkeletalMesh)
	{
		HTR_LOG(Warning, "[SkelTest] No skeletal mesh");
		return;
	}

	const FReferenceSkeleton& Skeleton = SkeletalMesh->GetRefSkeleton();
	for (int32 i = 0; i < ComponentSpaceTransforms.Num(); ++i)
	{
		const FVector Location = GetBoneLocation(i);
		HTR_LOG(Info, "[SkelTest] Bone{} '{}' pos=({:.2f}, {:.2f}, {:.2f})",
			i, Skeleton.GetBoneName(i), Location.X, Location.Y, Location.Z);
	}
}

void USkeletalMeshComponent::LogSkinningMatrices() const
{
	if (!SkeletalMesh)
	{
		return;
	}

	const FReferenceSkeleton& Skeleton = SkeletalMesh->GetRefSkeleton();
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
		HTR_LOG(Info, "[SkelTest] Skin{} '{}' identityError={:.4f}", i, Skeleton.GetBoneName(i), MaxError);
	}
}
