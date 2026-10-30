#pragma once

#include "Math/Matrix.h"
#include "Math/Vector4.h"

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
