#pragma once

#include "Core/Types.h"
#include "Math/Vector.h"
class FStructuredBuffer;
struct FViewContext;

// VF_Landscape.hlsli의 LandscapeLODValues (t18). 컴포넌트마다 float 하나

// UE FLandscapeRenderSystem 대응.
// 모든 컴포넌트(화면 밖 포함)의 LOD 소수값을 뷰마다 한 번 계산해 GPU 버퍼 하나로 올린다.
// 액터가 SharedBuffers·아틀라스처럼 TSharedPtr로 소유하고, 프록시가 받아 둔다
class FLandscapeRenderSystem
{
public:
	// InLODDistance0 = D0 (월드 단위 cm). 컴포넌트 한 변 = 63칸 × CellSize = 6300
	// InNumLODs = 섹션 크기에서 나온 LOD 수 (63칸 → 6). LOD 값의 상한이 된다
	FLandscapeRenderSystem(int32 InNumComponentsX, int32 InNumComponentsY, float InLODDistance0, int32 InNumLODs);
	~FLandscapeRenderSystem();

	bool IsValid() const { return LODBuffer != nullptr; }

	// CellSize가 바뀌면 액터가 다시 넣는다. 카메라가 그대로여도 다음 프레임에 다시 계산한다
	void SetLODDistance0(float InLODDistance0) { LODDistance0 = InLODDistance0; bHasComputed = false; }
	// UE MaxLODLevel. -1이면 섹션 크기가 허락하는 끝(NumLODs - 1)까지. 다음 프레임에 다시 계산한다
	void SetMaxLOD(int32 InMaxLOD) { MaxLOD = InMaxLOD; bHasComputed = false; }

	// 액터가 컴포넌트를 배치할 때 넣는다 (LOD 거리 기준점)
	void SetComponentCenter(int32 CX, int32 CY, const FVector& WorldCenter);

	// 이 뷰의 LOD를 전부 계산해 업로드. 같은 카메라로 이미 했으면 바로 return.
	// 메인 뷰만 부른다 (그림자 패스는 빈 뷰라 부르지 않고 마지막 값을 그대로 쓴다)
	void UpdateForView(const FViewContext& View);

	float GetLOD(int32 CX, int32 CY) const;            // 7-4에서 floor해서 IB 고르기
	FStructuredBuffer* GetLODBuffer() const { return LODBuffer.get(); }   // 7-3에서 VF가 t18로 묶음
	int32 GetNumComponentsX() const { return NumComponentsX; }
	int32 GetNumComponentsY() const { return NumComponentsY; }

private:
	// L = clamp(log2(max(d, D0) / D0), 0, NumLODs - 1)
	float ComputeLOD(float Distance) const;

	int32 NumComponentsX = 0;
	int32 NumComponentsY = 0;
	int32 NumLODs = 0;
	int32 MaxLOD = -1;                     // -1 = 제한 없음
	float LODDistance0 = 0.0f;

	TArray<FVector> ComponentCenters;      // [CY * NumX + CX]
	TArray<float> LODValues;               // [CY * NumX + CX], GPU 버퍼와 같은 순서
	TUniquePtr<FStructuredBuffer> LODBuffer;

	FVector LastCameraPosition = FVector::ZeroVector;   // 같은 뷰 중복 계산 막기
	bool bHasComputed = false;
};
