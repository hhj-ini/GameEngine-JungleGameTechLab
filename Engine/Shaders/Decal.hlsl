cbuffer DecalConstants : register(b0) {
    row_major float4x4 InverseViewProjection;
    float4 InverseScreenSize;
    uint4 BatchStart;
};

struct FDecalInstance {
    row_major float4x4 WorldToDecal;
    row_major float4x4 DecalToClip;
    // 불투명도, 노멀 강도, 색상 텍스처 존재, 색상 출력 순서입니다.
    float4 Parameters;
    // X가 이번 묶음에서 쓰는 텍스처 칸입니다.
    uint4 TextureSlot;
};

// 겹치는 순서를 지킨 채 한 번에 그릴 수 있도록 텍스처를 여러 칸에 묶습니다.
Texture2D<float4> DecalColors[8] : register(t20);
Texture2D<float4> DecalNormals[8] : register(t28);
Texture2D<float> SceneDepth : register(t1);
StructuredBuffer<FDecalInstance> Instances : register(t14);
Texture2D<float4> ReceiverNormals : register(t12);
Texture2D<uint2> SceneStencil : register(t13);
SamplerState LinearClamp : register(s0);

static const uint SurfaceStencil = {2u};

// 바깥에서 본 면이 앞면인 단위 상자입니다. 모서리 번호의 비트 0·1·2가 X·Y·Z의 부호입니다.
static const uint BoxCorners[36] = {
    1, 3, 7, 1, 7, 5,
    0, 4, 6, 0, 6, 2,
    2, 6, 7, 2, 7, 3,
    0, 1, 5, 0, 5, 4,
    4, 5, 7, 4, 7, 6,
    0, 2, 3, 0, 3, 1
};

struct FDecalInput {
    float4 mPosition : SV_POSITION;
    nointerpolation uint mInstance : INSTANCE;
};

FDecalInput VertexMain(uint VertexId : SV_VertexID, uint InstanceId : SV_InstanceID) {
    const uint Corner = {BoxCorners[VertexId]};
    const float3 Local = {float3((Corner & 1u) != 0u ? 1.0f : -1.0f, (Corner & 2u) != 0u ? 1.0f : -1.0f, (Corner & 4u) != 0u ? 1.0f : -1.0f)};
    FDecalInput Output;
    Output.mInstance = BatchStart.x + InstanceId;
    Output.mPosition = mul(float4(Local, 1.0f), Instances[Output.mInstance].DecalToClip);

    return Output;
}

float2 GetDecalUV(float4 Position, float4x4 WorldToDecal) {
    const float Depth = {SceneDepth.Load(int3(int2(Position.xy), 0))};
    const float2 UV = {Position.xy * InverseScreenSize.xy};
    const float2 Ndc = {UV * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f)};
    const float4 World = {mul(float4(Ndc, Depth, 1.0f), InverseViewProjection)};
    const float3 Local = {mul(World, WorldToDecal).xyz / World.w};

    clip(1.0f - abs(Local));

    return Local.yz * float2(0.5f, -0.5f) + 0.5f;
}

// ps_5_0에서는 인스턴스마다 다른 번호로 텍스처 배열을 고를 수 없어 분기로 고릅니다.
#define DECAL_SAMPLE_CASE(Textures, Index) case Index: return Textures[Index].SampleGrad(LinearClamp, UV, Dx, Dy);
#define DECAL_SAMPLE_FUNCTION(Name, Textures) \
    float4 Name(uint Slot, float2 UV, float2 Dx, float2 Dy) { \
        [branch] switch (Slot) { \
            DECAL_SAMPLE_CASE(Textures, 1) DECAL_SAMPLE_CASE(Textures, 2) DECAL_SAMPLE_CASE(Textures, 3) DECAL_SAMPLE_CASE(Textures, 4) \
            DECAL_SAMPLE_CASE(Textures, 5) DECAL_SAMPLE_CASE(Textures, 6) DECAL_SAMPLE_CASE(Textures, 7) \
            default: return Textures[0].SampleGrad(LinearClamp, UV, Dx, Dy); \
        } \
    }
DECAL_SAMPLE_FUNCTION(SampleDecalColor, DecalColors)
DECAL_SAMPLE_FUNCTION(SampleDecalNormal, DecalNormals)

struct FDecalOutput {
    float4 mColor : SV_TARGET0;
    float4 mNormal : SV_TARGET1;
};

FDecalOutput PixelMain(FDecalInput Input) {
    const FDecalInstance Instance = Instances[Input.mInstance];
    const float2 UV = {GetDecalUV(Input.mPosition, Instance.WorldToDecal)};
    const float2 UvDx = {ddx(UV)};
    const float2 UvDy = {ddy(UV)};
    const int3 Texel = {int3(int2(Input.mPosition.xy), 0)};
    FDecalOutput Output = {(FDecalOutput)0};
    float Opacity = {Instance.Parameters.x};
    const float NormalStrength = {Instance.Parameters.y};

    if (Instance.Parameters.z != 0.0f) {
        const float4 Color = {SampleDecalColor(Instance.TextureSlot.x, UV, UvDx, UvDy)};
        Opacity *= Color.a;

        if (Instance.Parameters.w != 0.0f) {
            Output.mColor = float4(Color.rgb, Opacity);
        }
    }

    [branch]
    if (Opacity <= 0.0f || NormalStrength <= 0.0f) {
        return Output;
    }

    if ((SceneStencil.Load(Texel).g & SurfaceStencil) == 0u) {
        return Output;
    }

    const float4 Receiver = {ReceiverNormals.Load(Texel)};

    if (Receiver.w < 0.0f || dot(Receiver.xyz, Receiver.xyz) < 0.0001f) {
        return Output;
    }

    const float3 Normal = {normalize(Receiver.xyz)};
    const float3 UAxis = {normalize(float3(Instance.WorldToDecal[0][1], Instance.WorldToDecal[1][1], Instance.WorldToDecal[2][1]))};
    const float3 VAxis = {-normalize(float3(Instance.WorldToDecal[0][2], Instance.WorldToDecal[1][2], Instance.WorldToDecal[2][2]))};
    const float Facing = {abs(dot(cross(UAxis, VAxis), Normal))};

    if (Facing < 0.0001f) {
        return Output;
    }

    const float3 Tangent = {normalize(UAxis - Normal * dot(Normal, UAxis))};
    const float3 Side = {cross(Normal, Tangent)};
    const float3 Bitangent = {dot(Side, VAxis) < 0.0f ? -Side : Side};
    const float4 Sample = {SampleDecalNormal(Instance.TextureSlot.x, UV, UvDx, UvDy)};
    const float3 Map = {Sample.xyz * 2.0f - 1.0f};
    const float Alpha = {Opacity * Sample.a * saturate(Facing * 4.0f)};

    if (Alpha <= 0.0f || (Map.z > 0.0f && all(abs(Map.xy) <= 1.0f / 255.0f + 0.00001f))) {
        return Output;
    }

    // 수신 표면 기준의 데칼 노멀을 만들고, 겹친 데칼끼리는 하드웨어 블렌드로 합칩니다.
    const float3 Detail = {normalize(float3(Map.xy * NormalStrength, max(Map.z, 0.0001f)))};

    Output.mNormal = float4(Tangent * Detail.x + Bitangent * Detail.y + Normal * Detail.z, Alpha);

    return Output;
}
