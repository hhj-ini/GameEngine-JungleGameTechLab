#pragma once
#include "StaticMeshData.h"
#include "Core/EngineString.h"
#include "Containers/Array.h"
#include "Containers/Map.h"

#include <cmath>

struct FSkinWeight
{
	uint16 BoneIndices[4]{};
	float BoneWeights[4]{};
};

// 본 하나의 정보
struct FMeshBoneInfo
{
	FString Name;
	int32 ParentIndex = -1;
};

// 뼈대 설계도
struct FReferenceSkeleton
{
	// 뼈들의 Array
	TArray<FMeshBoneInfo> BoneInfo;

	// 각 뼈들의 부모 공간 기준 트랜스폼
	// 루트 뼈는 부모가 없기 때문에 메시 원점기준.
	TArray<FMatrix> RefBonePose;
	
	TMap<FString, int32> NameToIndex;

	const int32 GetBoneCount() const { return BoneInfo.Num(); }
	const int32 GetParentIndex(int32 BoneIndex) const { return BoneInfo[BoneIndex].ParentIndex; }
	const FString& GetBoneName(int32 BoneIndex) const
	{
		return BoneInfo[BoneIndex].Name;
	}

	const int32 FindBoneIndex(const FString& BoneName) const 
	{
		if (NameToIndex.Find(BoneName) != nullptr)
		{
			return NameToIndex[BoneName]; 		
		}
		return -1;
	}

	int32 AddBone(const FString& InName, int32 InParentIndex, const FMatrix& LocalPose)
	{
		if (NameToIndex.Find(InName) != nullptr)
		{
			return -1;
		}

		FMeshBoneInfo NewBone;

		NewBone.Name = InName;
		NewBone.ParentIndex = InParentIndex;

		uint32 NewIdx = BoneInfo.Add(NewBone);
		RefBonePose.Add(LocalPose);

		NameToIndex.Add( InName, NewIdx );
		return NewIdx;
	}

};

// 모든 캐릭터가 공유. 안 바뀜.
struct FSkeletalMeshData : public FStaticMeshData
{
	TArray<FSkinWeight> SkinWeights;
	// vertex 하나의 본 가중치
	
	FReferenceSkeleton RefSkeleton;
	
	// 본 별 역바인드 행렬
	TArray<FMatrix> RefBasesInvMatrix;

	// 역바인드 행렬 빌드하는 함수
	void BuildRefBasesInvMatrix()
	{
		const int32 BoneCount = RefSkeleton.GetBoneCount();

		TArray<FMatrix> BindComponent;
		BindComponent.SetNum(BoneCount);
		RefBasesInvMatrix.SetNum(BoneCount);

		for (int32 i = 0; i < BoneCount; ++i)
		{
			const int32 Parent = RefSkeleton.GetParentIndex(i);

			// 부모가 없으면 로컬 그대로
			BindComponent[i] = (Parent < 0) 
				? RefSkeleton.RefBonePose[i] 
				: RefSkeleton.RefBonePose[i] * BindComponent[Parent];

			RefBasesInvMatrix[i] = BindComponent[i].Inverse();
		}
	}

	// 가중치의 합이 1이 넘으면 정규화
	void NormalizeSkinWeights()
	{
		for (FSkinWeight& Skin : SkinWeights)
		{
			float Sum = 0.0f;
			for (int32 i = 0; i < 4; ++i)
			{
				Sum += Skin.BoneWeights[i];
			}

			// 가중치의 합이 0에 가까우면
			if (Sum <= KINDA_SMALL_NUMBER)
			{
				Skin = FSkinWeight{};
				Skin.BoneWeights[0] = 1.0f;
				// 0번 bone에 가중치 몰빵
				continue;
			}

			if (Sum <= 1.0001f && Sum >= 0.9999f)
			{
				continue;
			}

			for (int32 i = 0; i < 4; ++i)
			{
				Skin.BoneWeights[i] /= Sum;
			}
		}
	}

	bool ValidateSkin(FString& OutError) const
	{
		if (SkinWeights.Num() != Vertices.Num())
		{
			OutError = "Diffrent Count Between SkinWights And Vertices";
			return false;
		}

		if (RefBasesInvMatrix.Num() != RefSkeleton.GetBoneCount())
		{
			OutError = "Diffrent Count Between RefBasesInvMatrix And RefSkeleton";
			return false;
		}

		const int32 BoneCount = RefSkeleton.GetBoneCount();
		if (BoneCount == 0)
		{
			OutError = "Skeleton has no bones";
			return false;
		}

		// 부모가 항상 앞 번호여야 앞에서부터 한 번만 돌며 계층을 계산할 수 있다
		for (int32 i = 0; i < BoneCount; ++i)
		{
			if (RefSkeleton.GetParentIndex(i) >= i)
			{
				OutError = "Parent bone must come before child bone";
				return false;
			}
		}

		for (const FSkinWeight& Skin : SkinWeights)
		{
			float Sum = 0.0f;
			for (int32 i = 0; i < 4; ++i)
			{
				if (Skin.BoneWeights[i] > 0.0f && Skin.BoneIndices[i] >= BoneCount)
				{
					OutError = "Bone index out of range";
					return false;
				}
				Sum += Skin.BoneWeights[i];
			}
			if (std::fabs(Sum - 1.0f) > 1e-3f)
			{
				OutError = "Skin weight sum is not 1";
				return false;
			}
		}

		return true;
	}
};