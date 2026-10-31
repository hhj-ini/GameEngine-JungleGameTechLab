#pragma once

#include "Math/Matrix.h"
#include "Math/Vector4.h"
#include "Render/Buffer.h"
#include "Render/PipelineState.h"

class FScene;
class FPrimitiveSceneProxy;
class UDecalComponent;

// DecalShader.hlsl의 cbuffer DecalConstants(b0)와 순서·크기가 같아야 한다.
// VS(행렬)와 PS(색·알파)가 같은 버퍼를 함께 쓴다.
struct FDecalConstants
{
	FMatrix World;          // 받는 메시의 월드 행렬
	FMatrix ViewProjection; // 카메라 VP
	FMatrix DecalVP;        // UDecalComponent::GetDecalViewProjection()
	FVector4 DecalColor = FVector4(1.0f, 1.0f, 1.0f, 1.0f); // 머티리얼 BaseColor × 컴포넌트 DecalColor
	float FadeAlpha = 1.0f;
	float bAdditive = 0.0f; // 1이면 셰이더가 색에 알파를 미리 곱한다 (One/One 블렌드)
	float Padding[2]{};
};
static_assert(sizeof(FDecalConstants) == 64 * 3 + 16 + 16, "DecalShader.hlsl cbuffer DecalConstants와 크기가 같아야 한다");

// Decal Pass. Base Pass가 끝난 장면 위에, 데칼 상자와 겹치는 메시를 데칼 셰이더로 한 번 더 그린다 (Multipass).
// 깊이는 읽기만 하고(LESS_EQUAL, 쓰기 Off) 색은 Alpha Blend로 섞는다.
class FDecalRenderer
{
public:
	FDecalRenderer() = default;
	~FDecalRenderer() = default;

	FDecalRenderer(const FDecalRenderer&) = delete;
	FDecalRenderer& operator=(const FDecalRenderer&) = delete;

	bool Init();
	// 렌더 타깃(장면 색 + 깊이)은 호출한 쪽이 묶어 둔다.
	void OnRender(const FScene& Scene, const FMatrix& ViewProjection);

private:
	// OBBTree가 고른 삼각형 인덱스를 올릴 동적 버퍼가 Count개를 담을 수 있게 키운다.
	void EnsureTriangleIndexCapacity(uint32 Count);

	FShaderProgram* Shader = nullptr;
	FPipelineState PipelineState;
	TUniquePtr<FConstantBuffer> ConstantBuffer;

	TUniquePtr<FIndexBuffer> TriangleIndexBuffer;
	uint32 TriangleIndexCapacity = 0;

	// 프레임마다 다시 할당하지 않도록 멤버로 두고 Reset해서 쓴다.
	TArray<UDecalComponent*> SortedDecals;
	TArray<FPrimitiveSceneProxy*> Receivers;
	TArray<uint32> TriangleIndices;
};
