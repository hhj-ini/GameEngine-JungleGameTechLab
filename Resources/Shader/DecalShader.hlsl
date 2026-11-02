#pragma pack_matrix(row_major)
#include "ColorSpace.hlsli"
// ViewProjection·CameraWorldPos(b0)와 라이트·그림자 리소스는 Base Pass가 묶어 둔 것을 그대로 쓴다.
#include "LightingCommon.hlsli"

// 투영 데칼. 데칼 상자와 겹치는 메시를 Base Pass 뒤에 한 번 더 그려서, 상자 안 픽셀에만 데칼 텍스처를 입힌다.
// DecalRenderer.h의 FDecalConstants와 바이트 단위로 같아야 한다.
cbuffer DecalConstants : register(b3)
{
    matrix World; // 받는 메시의 월드 행렬
    matrix WorldInverseTranspose;
    matrix DecalVP; // UDecalComponent::GetDecalViewProjection(): 월드 → 데칼
    float4 DecalColor; // 머티리얼 BaseColor × 컴포넌트 DecalColor
    float FadeAlpha; // Fade In/Out 결과 (0~1)
    float bAdditive; // 1이면 One/One 블렌드용으로 색에 알파를 미리 곱한다 (Fake Spot Light)
    float Shininess;
    uint ReceiveShadow;
};

Texture2D DecalTexture : register(t0);
SamplerState DecalSampler : register(s0); // LinearClamp

struct VS_INPUT
{
    float3 position : POSITION;
    float3 normal : NORMAL;
    float4 tangent : TANGENT;
    float2 uv : TEXCOORD;
    float4 color : COLOR;
};

struct PS_INPUT
{
    float4 position : SV_POSITION;
    float3 decalPosition : TEXCOORD0; // 데칼 로컬 좌표
    float3 worldPosition : TEXCOORD1;
    float3 normal : NORMAL;
};

PS_INPUT mainVS(VS_INPUT input)
{
    PS_INPUT output;
    
    const float4 worldPosition = mul(float4(input.position, 1.0f), World);
    output.position = mul(worldPosition, ViewProjection);
    output.decalPosition = mul(worldPosition, DecalVP).xyz;
    output.worldPosition = worldPosition.xyz;
    output.normal = mul(float4(input.normal, 0.0f), WorldInverseTranspose).xyz;
    return output;
}

float4 mainPS(PS_INPUT input) : SV_TARGET
{
    const float3 p = input.decalPosition;
    
    if (any(abs(p) > 1.0f))
    {
        discard;
    }
    
    const float2 uv = float2(p.y, -p.z) * 0.5f + 0.5f;
    const float4 texel = DecalTexture.Sample(DecalSampler, uv);
    
    const float3 albedo = SRGBToLinear(texel.rgb) * SRGBToLinear(DecalColor.rgb);
    const float alpha = texel.a * DecalColor.a * FadeAlpha;
    
    // Additive(Fake Spot Light)는 데칼 자체가 빛이므로 조명을 곱하지 않는다.
    if (bAdditive > 0.5f)
    {
        return float4(albedo * alpha, 1.0f);
    }

#if LIGHTING_MODEL_UNLIT
    return float4(albedo, alpha);
#else
    // UberLit과 같은 공식으로 데칼 색을 조명한다. 데칼은 노멀맵이 없어 정점 노멀을 기하 노멀로도 쓴다.
    const float3 N = normalize(input.normal);
    const float3 V = normalize(CameraWorldPos - input.worldPosition);
    const FLightContribution Light = AccumulateDirectLighting(N, V, N, input.worldPosition, Shininess, input.position, true, ReceiveShadow != 0);

    const float3 lit = albedo * (GetAmbientLighting() + Light.Diffuse) + Light.Specular;
    return float4(lit, alpha);
#endif
}
