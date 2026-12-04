#ifndef MacawLandscapeSplatIncluded
#define MacawLandscapeSplatIncluded

#include "LandscapeWeightmap.hlsli"

Texture2D<float4> LandscapeWeightmap : register(t32);
Texture2D<float4> LandscapeAlbedo[4] : register(t33);
Texture2D<float4> LandscapeNormal[4] : register(t37);
SamplerState LandscapeWeightmapSampler : register(s2);
SamplerState LandscapeLayerSampler : register(s11);

// 타일링 반복을 숨기는 상수입니다.
static const float LandscapeHexCellsPerTile = 1.7f;                // 텍스처 한 장 길이에 들어가는 육각 구역 수(대략)
static const float LandscapeHexSharpness = 6.0f;                   // 클수록 구역 경계의 섞임 폭이 좁아집니다.
static const float LandscapeHexMaxRotation = 0.2618f;              // 구역을 돌리는 최대 각(라디안, ±15°). 결 방향을 유지합니다.
static const float LandscapeMacroCellSize = 27.0f;                 // 큰 밝기 얼룩 한 칸(m)
static const float LandscapeMacroStrength = 0.18f;                 // 밝기를 흔드는 폭(±)
static const float LandscapeMinimumWeight = 0.002f;                // 이보다 옅은 레이어는 읽지 않습니다.

float LandscapeHash(float2 P) {
    float3 P3 = frac(float3(P.xyx) * 0.1031f);
    P3 += dot(P3, P3.yzx + 33.33f);

    return frac((P3.x + P3.y) * P3.z);
}

float LandscapeValueNoise(float2 P) {
    const float2 Cell = floor(P);
    const float2 Fraction = frac(P);
    const float2 Smooth = Fraction * Fraction * (3.0f - 2.0f * Fraction);

    return lerp(lerp(LandscapeHash(Cell), LandscapeHash(Cell + float2(1, 0)), Smooth.x),
                lerp(LandscapeHash(Cell + float2(0, 1)), LandscapeHash(Cell + float2(1, 1)), Smooth.x), Smooth.y);
}

// 삼각 격자의 한 꼭짓점이 맡는 구역입니다. 구역마다 텍스처를 조금 돌리고 무작위로 밀어 한 번씩 읽습니다.
void AccumulateLandscapeHex(Texture2D<float4> AlbedoMap, Texture2D<float4> NormalMap, float Weight, float2 Vertex, float2 UV, float2 Dx, float2 Dy,
                            inout float3 Albedo, inout float3 Normal) {
    float Sine, Cosine;
    sincos((LandscapeHash(Vertex) * 2.0f - 1.0f) * LandscapeHexMaxRotation, Sine, Cosine);
    const float2x2 Rotation = float2x2(Cosine, -Sine, Sine, Cosine);
    const float2 Offset = float2(LandscapeHash(Vertex + 71.3f), LandscapeHash(Vertex + 143.9f));
    const float2 HexUV = mul(Rotation, UV) + Offset;
    const float2 HexDx = mul(Rotation, Dx);
    const float2 HexDy = mul(Rotation, Dy);

    Albedo += Weight * AlbedoMap.SampleGrad(LandscapeLayerSampler, HexUV, HexDx, HexDy).rgb;
    float3 Sampled = NormalMap.SampleGrad(LandscapeLayerSampler, HexUV, HexDx, HexDy).xyz * 2.0f - 1.0f;
    // 텍스처를 돌려 읽었으므로 노멀의 방향은 반대로 돌려 되돌립니다.
    Sampled.xy = mul(Sampled.xy, Rotation);
    Normal += Weight * (Sampled * 0.5f + 0.5f);
}

// 보이는 레이어만 읽습니다. 분기 안에서도 밉 단계가 유지되도록 미분은 분기 밖에서 구해 넘깁니다.
// 반복 격자를 없애기 위해 육각 타일링으로 색과 노멀을 세 구역씩 읽어 섞습니다.
void AccumulateLandscapeLayer(Texture2D<float4> AlbedoMap, Texture2D<float4> NormalMap, float Weight, float2 UV, float2 Dx, float2 Dy,
                              uint LayerIndex, inout float3 Albedo, inout float3 Normal) {
    [branch]
    if (Weight > LandscapeMinimumWeight) {
        // UV를 정삼각형 격자 좌표로 기울입니다.
        const float2 Grid = UV * LandscapeHexCellsPerTile;
        const float2 Skewed = float2(Grid.x - 0.57735027f * Grid.y, 1.15470054f * Grid.y);
        const float2 Cell = floor(Skewed);
        const float2 Fraction = frac(Skewed);
        const float Remainder = 1.0f - Fraction.x - Fraction.y;
        const bool Lower = Remainder > 0.0f;

        float3 Blend = Lower ? float3(Remainder, Fraction.y, Fraction.x) : float3(-Remainder, 1.0f - Fraction.y, 1.0f - Fraction.x);
        Blend = pow(saturate(Blend), LandscapeHexSharpness);
        Blend *= Weight / dot(Blend, float3(1, 1, 1));

        const float2 Seed = Cell + (float)LayerIndex * 37.0f;
        AccumulateLandscapeHex(AlbedoMap, NormalMap, Blend.x, Seed + (Lower ? float2(0, 0) : float2(1, 1)), UV, Dx, Dy, Albedo, Normal);
        AccumulateLandscapeHex(AlbedoMap, NormalMap, Blend.y, Seed + (Lower ? float2(0, 1) : float2(1, 0)), UV, Dx, Dy, Albedo, Normal);
        AccumulateLandscapeHex(AlbedoMap, NormalMap, Blend.z, Seed + (Lower ? float2(1, 0) : float2(0, 1)), UV, Dx, Dy, Albedo, Normal);
    } else {
        Normal += Weight * float3(0.5f, 0.5f, 1.0f);
    }
}

void EvaluateLandscapeSplat(FPixelInput Input, out float3 Albedo, out float3 NormalWS) {
    const float4 RawWeights = LandscapeWeightmap.Sample(LandscapeWeightmapSampler, Input.mWeightmapUV);
    const float WeightSum = dot(RawWeights, float4(1, 1, 1, 1));

    // 비어 있는 영역은 원본 R 채널에 연결된 레이어로 채웁니다.
    const float4 WeightsByChannel = WeightSum > 1e-5f ? RawWeights / WeightSum : float4(1, 0, 0, 0);
    const uint4 Channels = LandscapeChannelsByMaterialLayer;
    const float4 Weights = float4(WeightsByChannel[Channels.x], WeightsByChannel[Channels.y], WeightsByChannel[Channels.z], WeightsByChannel[Channels.w]);

    const float2 LayerUV0 = GetLandscapeLayerTilingUV(Input.mWorldPosition.xy, 0);
    const float2 LayerUV1 = GetLandscapeLayerTilingUV(Input.mWorldPosition.xy, 1);
    const float2 LayerUV2 = GetLandscapeLayerTilingUV(Input.mWorldPosition.xy, 2);
    const float2 LayerUV3 = GetLandscapeLayerTilingUV(Input.mWorldPosition.xy, 3);

    const float2 WorldXY = Input.mWorldPosition.xy;
    const float2 WorldDx = ddx(WorldXY);
    const float2 WorldDy = ddy(WorldXY);
    Albedo = 0.0f;
    // 가중치 합이 1이므로 선형 RGB를 가중합한 뒤 한 번만 디코딩합니다.
    float3 MixedRGB = 0.0f;
    AccumulateLandscapeLayer(LandscapeAlbedo[0], LandscapeNormal[0], Weights.x, LayerUV0, WorldDx * LandscapeLayerTilesPerMeter.x, WorldDy * LandscapeLayerTilesPerMeter.x, 0, Albedo, MixedRGB);
    AccumulateLandscapeLayer(LandscapeAlbedo[1], LandscapeNormal[1], Weights.y, LayerUV1, WorldDx * LandscapeLayerTilesPerMeter.y, WorldDy * LandscapeLayerTilesPerMeter.y, 1, Albedo, MixedRGB);
    AccumulateLandscapeLayer(LandscapeAlbedo[2], LandscapeNormal[2], Weights.z, LayerUV2, WorldDx * LandscapeLayerTilesPerMeter.z, WorldDy * LandscapeLayerTilesPerMeter.z, 2, Albedo, MixedRGB);
    AccumulateLandscapeLayer(LandscapeAlbedo[3], LandscapeNormal[3], Weights.w, LayerUV3, WorldDx * LandscapeLayerTilesPerMeter.w, WorldDy * LandscapeLayerTilesPerMeter.w, 3, Albedo, MixedRGB);

    // 넓은 영역의 밝기를 흔들어 멀리서 보이는 반복을 흐립니다.
    const float Macro = LandscapeValueNoise(WorldXY / LandscapeMacroCellSize) * 0.7f
                      + LandscapeValueNoise(WorldXY / (LandscapeMacroCellSize * 0.31f) + 19.7f) * 0.3f;
    Albedo *= 1.0f + (Macro - 0.5f) * 2.0f * LandscapeMacroStrength;

    const float3 MixedNormal = MixedRGB * 2.0f - 1.0f;
    const float3 NormalTS = dot(MixedNormal, MixedNormal) > 1e-8f
        ? normalize(MixedNormal) : float3(0, 0, 1);

    // 월드 XY 투영의 U축을 표면에 맞추고, 수직면에서는 메시 접선을 사용합니다.
    const float3 GeometryNormal = SafeNormal(Input.mNormal);
    const float Handedness = GeometryNormal.z < 0.0f ? -1.0f : 1.0f;
    const float3 Tangent = cross(float3(0, 1, 0), GeometryNormal) * Handedness;
    const float4 TilingTangent = abs(GeometryNormal.z) > 1e-4f ? float4(Tangent, Handedness) : Input.mTangent;
    NormalWS = MappedNormal(GeometryNormal, TilingTangent, NormalTS * 0.5f + 0.5f);
}

#endif
