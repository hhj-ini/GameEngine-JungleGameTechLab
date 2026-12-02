

// 하이트맵 아틀라스: B8G8R8A8_UNORM, 512x512 + 밉 5장. 조각 64x64칸이 8x8개 들어 있다 (UE와 같은 묶음).
//   R = 높이 상위 8bit, G = 높이 하위 8bit, B = 월드 법선 X * 0.5 + 0.5, A = 월드 법선 Y * 0.5 + 0.5
Texture2D<float4> LandscapeHeightmap : register(t17);

// 모든 조각의 LOD (C++ FLandscapeRenderSystem). t18·t19는 SplatMap 1·2, t20~t27은 SplatMap2 레이어라 t28을 쓴다
StructuredBuffer<float> LandscapeLODValues : register(t28);

// 조각마다 다른 값 (C++ FLandscapeComponentConstants)
cbuffer LandscapeComponent : register(b5)
{
    float4 HeightmapScaleBias; // (1/장 폭, 1/장 높이, 오프셋X/폭, 오프셋Y/높이)
    int4   LandscapeComponentInfo;   // (CX, CY, NumX, NumY). (7, 4, 16, 16)
    float  InvLODBlendRange;         // 10 = 가장자리 10% 띠에서만 이웃 LOD와 섞는다
    int    LandscapeComponentVerts;  // 섹션 한 변 정점 수 (63칸 → 64)
    int    LandscapeLastLOD;         // 마지막 LOD 번호 (63칸 → 5)
    float  LandscapePad;
};

// 섹션 한 변 칸 수 (63)
float LandscapeComponentQuads()
{
    return (float) (LandscapeComponentVerts - 1);
}

// LOD k의 한 변 칸 수 (63칸이면 63, 31, 15, 7, 3, 1)
float LandscapeLODQuads(int k)
{
    return (float) ((LandscapeComponentVerts >> k) - 1);
}

// 아틀라스 안 내 칸의 시작 텍셀 (밉 0 기준). (7, 4)번 조각이면 (448, 256)
int2 LandscapeAtlasOffset()
{
    const float2 AtlasSize = 1.0f / HeightmapScaleBias.xy;      // (512, 512)
    return int2(round(HeightmapScaleBias.zw * AtlasSize));     // (0.875, 0.5) x 512 = (448, 256)
}

// Splat을 위한 Component의 데이터, 해당 픽셀의 전체 텍스쳐 기준 UV를 계산할때 사용됨
cbuffer LandscapeParams : register(b4)
{
    float2 LandscapeSectionBase;
    float2 LandscapeInvTerrainQuads;
};

Texture2D<float4> LandscapeSplatmap : register(t18);
Texture2D<float4> LandscapeSplatmap2 : register(t19);

SamplerState LandscapeSplatSampler : register(s1);

struct FVertexFactoryInput
{
    float2 GridXY : POSITION;
};

struct FLandscapeSample
{
    float Height;        // 0~1
    float3 WorldNormal;  // 액터 공간 (회전 0이면 월드), 정규화됨
};

// HeightmapScaleBias(Height 2 Byte, Normal x,y) -> FLandscapeSample(Height, Normal x,y,z)
FLandscapeSample LandscapeLoad(int2 LocalTexel, int Mip)
{
    //아틀라스 전체에서의 텍셀좌표
    const int2 Texel = (LandscapeAtlasOffset() >> Mip) + LocalTexel;
    //BGRA8 UNORM LOAD
    const float4 T = LandscapeHeightmap.Load(int3(Texel, Mip));
    
    FLandscapeSample S;
    // UNORM 0~1을 다시 0~255 바이트로 돌려 16bit로 합친다.
    S.Height = (round(T.r * 255.0f) * 256.0f + round(T.g * 255.0f)) / 65535.0f;
    
    //0~1 -> -1~1
    const float2 N = T.ba * 2.0f - 1.0f;
    S.WorldNormal = float3(N, sqrt(saturate(1.0f - dot(N, N))));
    return S;
}

FVFIntermediates VF_GetIntermediates(FVertexFactoryInput Input, float4x4 World, float4x4 NormalMatrix)
{
   // 1. 표에서 내 LOD, 메시 LOD m (CPU가 IB 고를 때와 같은 식)
    const int2 MyC = LandscapeComponentInfo.xy; // (7, 4)
    const int2 Num = LandscapeComponentInfo.zw; // (16, 16)
    const float MyLOD = LandscapeLODValues[MyC.y * Num.x + MyC.x];
    const int m = clamp((int) floor(MyLOD), 0, LandscapeLastLOD);
    const float Qm = LandscapeLODQuads(m);
    const float Q0 = LandscapeComponentQuads();
    
    
    // 2. 펴기: LOD m 격자 번호 → 칸 안 위치 0~63
    const int2 i = int2(Input.GridXY);
    // 31칸 격자를 63칸 컴포넌트에 펼친 위치
    const float2 P = float2(i) * (Q0 / Qm);
    
    // 중심에서 얼마나 떨어져있는지
    const float2 Delta = P / Q0 - 0.5f;
    const float2 AbsDelta = abs(Delta);
    const float LB = 2.0f * max(AbsDelta.x, AbsDelta.y); // 중심 0, 가장자리 1
    const int2 Dir = (AbsDelta.x >= AbsDelta.y) ? int2(sign(Delta.x), 0) : int2(0, sign(Delta.y));
    const int2 NC = clamp(MyC + Dir, int2(0, 0), Num - 1); // 맵 밖이면 나 자신
    const float NeighborLOD = LandscapeLODValues[NC.y * Num.x + NC.x];
    const float EdgeLOD = max(MyLOD, NeighborLOD);
    const float Blend = saturate(1.0f - (1.0f - LB) * InvLODBlendRange);
    const float v = lerp(MyLOD, EdgeLOD, Blend);
    
    
     // 4. morph 준비: LOD k와 k+1의 격자 번호
    const int k = clamp((int) floor(v), m, LandscapeLastLOD);
    const int k1 = min(k + 1, LandscapeLastLOD); // 마지막 다음 밉은 없다
    const float Alpha = v - (float) k;
    const int2 Ck = i >> (k - m);
    const int2 Ck1 = (k < LandscapeLastLOD) ? (Ck >> 1) : Ck;

    // 5. 위치: 두 LOD 격자 위치를 섞는다
    const float Qk = LandscapeLODQuads(k);
    const float Qk1 = LandscapeLODQuads(k1);
    const float2 LocalXY = lerp(float2(Ck) * (Q0 / Qk),
                                float2(Ck1) * (Q0 / Qk1), Alpha);

    // 6. 높이·법선: 밉 k와 k+1을 섞는다
    const FLandscapeSample A = LandscapeLoad(Ck, k);
    const FLandscapeSample B = LandscapeLoad(Ck1, k1);
    FLandscapeSample S;
    S.Height = lerp(A.Height, B.Height, Alpha);
    S.WorldNormal = normalize(lerp(A.WorldNormal, B.WorldNormal, Alpha));

    // 법선: 엔진의 NormalMatrix(1/스케일)와 상쇄되도록 스케일을 미리 곱한다
    const float3 Scale = float3(length(World[0].xyz), length(World[1].xyz), length(World[2].xyz));
    const float3 LocalNormal = S.WorldNormal * Scale;

    // 접선 (1, 0, dZ/dX). World 스케일을 미리 나눈다
    const float DzDx = -S.WorldNormal.x / max(S.WorldNormal.z, 1e-4f);
    const float4 LocalTangent = float4(float3(1.0f, 0.0f, DzDx) / Scale, 1.0f);

    // Splat용 맵 전체 기준 UV (LOD로 펴진 위치를 쓴다)
    const float2 UV = (LandscapeSectionBase + LocalXY) * LandscapeInvTerrainQuads;

    return VF_LocalToWorld(float3(LocalXY, S.Height), LocalNormal, LocalTangent, UV,
        float4(1.0f, 1.0f, 1.0f, 1.0f), World, NormalMatrix);
}
