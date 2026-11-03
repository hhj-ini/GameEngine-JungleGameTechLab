#include "EnginePCH.h"
#include "SkeletalMeshComponent.h"
#include "Asset/AssetManager.h"

USkeletalMeshComponent::USkeletalMeshComponent()
{
	PrimaryComponentTick.bCanEverTick = true;

	SetSkeletalMesh(UAssetManager::GetAssetByPath<USkeletalMesh>("TestArm"));
}

USkeletalMeshComponent::~USkeletalMeshComponent()
{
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
	InitPoseFromMesh();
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

	if (!SkeletalMesh)
	{
		return;
	}

	BoneSpaceTransforms = SkeletalMesh->GetRefSkeleton().RefBonePose;
	ComponentSpaceTransforms.SetNum(BoneSpaceTransforms.Num());
	SkinningMatrices.SetNum(BoneSpaceTransforms.Num());
	RefreshBoneTransforms();
}

void USkeletalMeshComponent::EnsurePoseInitialized()
{
	if (SkeletalMesh && BoneSpaceTransforms.Num() != SkeletalMesh->GetBoneCount())
	{
		InitPoseFromMesh();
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
