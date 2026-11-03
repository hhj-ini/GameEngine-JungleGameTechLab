#pragma once

#include "MeshComponent.h"
// PROPERTY(SkeletalMesh) 리플렉션이 UObject 파생 여부를 검사하므로 전방 선언이 아닌 완전한 정의가 필요하다
#include "Render/SkeletalMesh.h"

// 캐릭터마다 따로, 매 프레임 바뀜
class USkeletalMeshComponent : public UMeshComponent
{
	DECLARE_CLASS(USkeletalMeshComponent, UMeshComponent)

	REFLECT_START(USkeletalMeshComponent)
		PROPERTY(SkeletalMesh)
	REFLECT_END()
public:
	USkeletalMeshComponent();
	virtual ~USkeletalMeshComponent() override;

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime) override;

	// 메시가 바뀌면 슬롯 구성이 달라지므로 덮어쓰기를 비운다
	void SetSkeletalMesh(USkeletalMesh* InSkeletalMesh);
	USkeletalMesh* GetSkeletalMesh() const { return SkeletalMesh; }

	virtual const FStaticMeshData* GetMeshData() const override;

	virtual UStaticMesh* GetRenderMesh() const override { return RenderMesh; }

	virtual int32 GetNumMaterials() const override;
	virtual FString GetMaterialSlotName(int32 SlotIndex) const override;
	virtual UMaterial* GetDefaultMaterial(int32 SlotIndex) const override;

	int32 GetBoneCount() const { return BoneSpaceTransforms.Num(); }
	int32 FindBoneIndex(const FString& BoneName) const;

	// 부모 기준 자세 하나를 바꾸고 다시 누적 + 스키닝한다
	void SetBoneLocalTransform(int32 BoneIndex, const FTransform& LocalTransform);

	void SetBoneRotation(int32 BoneIndex, const FRotator& Rotation);

	void ResetToRefPose();

	const TArray<FTransform>& GetBoneSpaceTransforms() const { return BoneSpaceTransforms; }
	const TArray<FMatrix>& GetComponentSpaceTransforms() const { return ComponentSpaceTransforms; }

	FVector GetBoneLocation(int32 BoneIndex) const;

	const TArray<FMatrix>& GetSkinningMatrices() const { return SkinningMatrices; }
	const TArray<FVertex>& GetSkinnedVertices() const { return SkinnedVertices; }

	void SubmitToRenderQueue(FRenderQueue& Queue) override;

	// Log
	void LogBoneTransforms() const;
	void LogSkinningMatrices() const;	

private:
	void InitPoseFromMesh();

	void EnsurePoseInitialized();

	void RefreshBoneTransforms();
	bool IsValidBoneIndex(int32 BoneIndex) const {return BoneIndex >= 0 && BoneIndex < BoneSpaceTransforms.Num(); }

	void CreateRenderMesh();
	void DestroyRenderMesh();
	void UpdateSkinnedVertices();

	USkeletalMesh* SkeletalMesh = nullptr;

	// 부모 기준. 언리얼 USkinnedMeshComponent처럼 FTransform으로 두어 에디터가 위치 / 회전 / 스케일을 그대로 고친다
	TArray<FTransform> BoneSpaceTransforms;
	TArray<FMatrix> ComponentSpaceTransforms;

	TArray<FMatrix> SkinningMatrices;

	USkeletalMesh* PoseSourceMesh = nullptr;
	UStaticMesh* RenderMesh = nullptr;
	TArray<FVertex> SkinnedVertices;
};
