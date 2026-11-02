#include "EnginePCH.h"
#include "SkeletalMeshGenerator.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace
{
	// 높이 Z의 스킨 가중치. 관절 근처(BlendWidth 안)에서만 두 본을 섞는다.
	FSkinWeight ComputeWeight(float Z, float BoneLength, int32 BoneCount, float BlendWidth)
	{
		FSkinWeight Weight{};

		// 기본: 이 높이를 담당하는 본 하나에 100%
		const int32 Bone = std::clamp(static_cast<int32>(Z / BoneLength), 0, BoneCount - 1);
		Weight.BoneIndices[0] = static_cast<uint16>(Bone);
		Weight.BoneWeights[0] = 1.0f;

		const float Half = BlendWidth * 0.5f;
		for (int32 Joint = 1; Joint < BoneCount; ++Joint)
		{
			const float JointZ = Joint * BoneLength;
			if (Z > JointZ - Half && Z < JointZ + Half)
			{
				float T = (Z - (JointZ - Half)) / BlendWidth; // 0 → 1
				T = T * T * (3.0f - 2.0f * T);                // smoothstep: 경계에서 부드럽게

				Weight = FSkinWeight{};
				Weight.BoneIndices[0] = static_cast<uint16>(Joint - 1);
				Weight.BoneWeights[0] = 1.0f - T;
				Weight.BoneIndices[1] = static_cast<uint16>(Joint);
				Weight.BoneWeights[1] = T;
				break;
			}
		}
		return Weight;
	}
}

FSkeletalMeshData FSkeletalMeshGenerator::CreateTestArm(float Radius, float Length, int32 BoneCount, float BlendRatio)
{
	FSkeletalMeshData Data;

	const int32 Radial = TestRadialSegments;
	const int32 Rings = TestHeightSegments;
	const float BoneLength = Length / BoneCount;
	const float BlendWidth = BoneLength * BlendRatio;
	const FVector4 Color(1.0f, 1.0f, 1.0f, 1.0f);

	// 1) 본: 0 → 1 → 2 체인. 각 본은 부모 기준 +Z로 BoneLength 떨어져 있다.
	static const char* DefaultNames[] = { "Shoulder", "Elbow", "Wrist" };
	for (int32 i = 0; i < BoneCount; ++i)
	{
		const FString Name = (BoneCount == 3) ? FString(DefaultNames[i]) : std::format("Bone{}", i);
		const FMatrix LocalPose = (i == 0)
			? FMatrix::Identity
			: FMatrix::MakeTranslation(FVector(0.0f, 0.0f, BoneLength));
		Data.RefSkeleton.AddBone(Name, i - 1, LocalPose);
	}

	// 정점과 가중치를 항상 같이 추가해서 개수가 어긋나지 않게 한다.
	auto AddVertex = [&](const FVector& Pos, const FVector& Normal, const FVector2& UV) -> uint32
	{
		const uint32 Index = static_cast<uint32>(Data.Vertices.Num());
		Data.Vertices.Add({ Pos, Normal, FVector4(1.0f, 0.0f, 0.0f, 1.0f), UV, Color });
		Data.SkinWeights.Add(ComputeWeight(Pos.Z, BoneLength, BoneCount, BlendWidth));
		return Index;
	};

	// 2) 옆면: 높이 Rings+1줄 × 둘레 Radial+1칸 (UV 이음새 때문에 마지막 칸 중복)
	const int32 Stride = Radial + 1;
	for (int32 h = 0; h <= Rings; ++h)
	{
		const float Z = Length * h / Rings;
		for (int32 r = 0; r <= Radial; ++r)
		{
			const float Angle = 2.0f * PI * r / Radial;
			const float C = cosf(Angle);
			const float S = sinf(Angle);
			AddVertex(FVector(Radius * C, Radius * S, Z), FVector(C, S, 0.0f),
				FVector2(1.0f - static_cast<float>(r) / Radial, 1.0f - Z / Length));
		}
	}
	for (int32 h = 0; h < Rings; ++h)
	{
		for (int32 r = 0; r < Radial; ++r)
		{
			const uint32 BottomA = h * Stride + r;
			const uint32 BottomB = h * Stride + r + 1;
			const uint32 TopA = (h + 1) * Stride + r;
			const uint32 TopB = (h + 1) * Stride + r + 1;

			// GeometryGenerator::CreateCylinder와 같은 감기 순서
			Data.Indices.Add(BottomB);
			Data.Indices.Add(TopB);
			Data.Indices.Add(TopA);
			Data.Indices.Add(BottomB);
			Data.Indices.Add(TopA);
			Data.Indices.Add(BottomA);
		}
	}

	// 3) 뚜껑: 노멀이 옆면과 달라서 정점을 따로 만든다
	auto AddCap = [&](float Z, bool bTop)
	{
		const FVector Normal(0.0f, 0.0f, bTop ? 1.0f : -1.0f);
		const uint32 Center = AddVertex(FVector(0.0f, 0.0f, Z), Normal, FVector2(0.5f, 0.5f));
		const uint32 RingStart = static_cast<uint32>(Data.Vertices.Num());
		for (int32 r = 0; r <= Radial; ++r)
		{
			const float Angle = 2.0f * PI * r / Radial;
			const float C = cosf(Angle);
			const float S = sinf(Angle);
			AddVertex(FVector(Radius * C, Radius * S, Z), Normal, FVector2(0.5f + 0.5f * C, 0.5f + 0.5f * S));
		}
		for (int32 r = 0; r < Radial; ++r)
		{
			Data.Indices.Add(Center);
			Data.Indices.Add(bTop ? RingStart + r : RingStart + r + 1);
			Data.Indices.Add(bTop ? RingStart + r + 1 : RingStart + r);
		}
	};
	AddCap(0.0f, false);
	AddCap(Length, true);

	Data.AABB = FBox{ FVector(-Radius, -Radius, 0.0f), FVector(Radius, Radius, Length) };
	return Data;
}

void FSkeletalMeshGenerator::LogSkinData(const FSkeletalMeshData& Data)
{
	const FReferenceSkeleton& Skel = Data.RefSkeleton;
	const int32 BoneCount = Skel.GetBoneCount();

	HTR_LOG(Info, "[SkelTest] Bones={} Vertices={} SkinWeights={} Indices={}",
		BoneCount, Data.Vertices.Num(), Data.SkinWeights.Num(), Data.Indices.Num());

	// 본 정보 + "바인드 × 역바인드 = 단위행렬" 검증
	TArray<FMatrix> Bind;
	Bind.SetNum(BoneCount);
	for (int32 i = 0; i < BoneCount; ++i)
	{
		const int32 Parent = Skel.GetParentIndex(i);
		Bind[i] = (Parent < 0) ? Skel.RefBonePose[i] : Skel.RefBonePose[i] * Bind[Parent];

		float MaxError = -1.0f; // -1이면 역바인드 행렬이 아직 없음
		if (i < Data.RefBasesInvMatrix.Num())
		{
			const FMatrix Check = Bind[i] * Data.RefBasesInvMatrix[i];
			MaxError = 0.0f;
			for (int32 r = 0; r < 4; ++r)
			{
				for (int32 c = 0; c < 4; ++c)
				{
					MaxError = std::max(MaxError, std::fabs(Check.M[r][c] - (r == c ? 1.0f : 0.0f)));
				}
			}
		}

		HTR_LOG(Info, "[SkelTest] Bone{} '{}' parent={} bindPos=({:.2f}, {:.2f}, {:.2f}) identityError={:.6f}",
			i, Skel.GetBoneName(i), Parent, Bind[i].M[3][0], Bind[i].M[3][1], Bind[i].M[3][2], MaxError);
	}

	// 옆면 각 줄의 첫 정점(r = 0)만 찍는다
	const int32 Stride = TestRadialSegments + 1;
	const int32 SideCount = (TestHeightSegments + 1) * Stride;
	for (int32 v = 0; v < SideCount && v < Data.Vertices.Num(); v += Stride)
	{
		const FSkinWeight& W = Data.SkinWeights[v];
		const float Sum = W.BoneWeights[0] + W.BoneWeights[1] + W.BoneWeights[2] + W.BoneWeights[3];
		HTR_LOG(Info, "[SkelTest] v{:4} z={:.3f} | B{}:{:.2f}  B{}:{:.2f} | sum={:.3f}",
			v, Data.Vertices[v].Position.Z,
			W.BoneIndices[0], W.BoneWeights[0], W.BoneIndices[1], W.BoneWeights[1], Sum);
	}
}
