/**
 * @file ParticleSprite.hlsl
 * @brief 스프라이트 파티클을 카메라를 향한 인스턴스 사각형으로 그립니다.
 */

#pragma pack_matrix(row_major)

#include "ParticleCommon.hlsli"

/**
 * @brief Engine::FParticleSpriteInstance와 같은 48바이트 배치입니다.
 */
struct FParticleSpriteInstance {
    float3 mPosition;
    float mRotation;
    float2 mSize;
    float mSubImageIndex;
    uint mCounter;
    float4 mColor;
};

StructuredBuffer<FParticleSpriteInstance> Instances : register(t1);

Texture2D SpriteTexture : register(t0);

SamplerState SpriteSampler : register(s0);

struct FOutput {
    float4 mPosition : SV_POSITION;

    /**
     * @brief 현재 SubUV 칸의 텍스처 좌표입니다.
     */
    float2 mUVA : TEXCOORD0;

    /**
     * @brief 다음 SubUV 칸의 텍스처 좌표입니다.
     */
    float2 mUVB : TEXCOORD1;

    /**
     * @brief 두 칸을 섞는 비율입니다.
     */
    float mBlend : TEXCOORD2;

    float4 mColor : COLOR0;

    /**
     * @brief 사각형 안의 0~1 좌표입니다. UV 스크롤·노이즈에서만 씁니다.
     */
    float2 mCorner : TEXCOORD3;

    /**
     * @brief 두 SubUV 칸 번호입니다.
     */
    nointerpolation float2 mCells : TEXCOORD4;

    /**
     * @brief 파티클마다 다른 노이즈 시작 위치입니다.
     */
    nointerpolation float2 mSeed : TEXCOORD5;

    /**
     * @brief 머티리얼 색을 곱하기 전의 파티클 알파입니다.
     */
    float mFade : TEXCOORD6;
};

/**
 * @brief 칸 번호와 칸 안의 좌표(0~1)로 아틀라스 텍스처 좌표를 구합니다.
 */
float2 CellUV(float Index, float2 Corner) {
    const float2 Cell = float2(fmod(Index, SubImageSize.x), floor(Index / SubImageSize.x));

    return (Cell + Corner) * SubImageSize.zw;
}

/**
 * @brief 정점 번호로 사각형 꼭짓점을 만들고 파티클 회전·크기를 적용합니다.
 */
FOutput VertexMain(uint Vertex : SV_VertexID, uint InstanceIndex : SV_InstanceID) {
    const float2 Corners[6] = {float2(-0.5f, 0.5f), float2(-0.5f, -0.5f), float2(0.5f, 0.5f), float2(0.5f, 0.5f), float2(-0.5f, -0.5f), float2(0.5f, -0.5f)};
    const FParticleSpriteInstance Instance = Instances[InstanceIndex];
    const float2 Offset = Corners[Vertex] * Instance.mSize;
    float Sine;
    float Cosine;

    sincos(Instance.mRotation, Sine, Cosine);

    const float3 Right = CameraRight.xyz * Cosine + CameraUp.xyz * Sine;
    const float3 Up = CameraUp.xyz * Cosine - CameraRight.xyz * Sine;
    const float3 World = Instance.mPosition + Right * Offset.x + Up * Offset.y;
    // 텍스처 V는 아래로 증가하므로 위쪽 꼭짓점이 V = 0입니다.
    const float2 Corner = Corners[Vertex] * float2(1.0f, -1.0f) + 0.5f;
    const float Total = SubImageSize.x * SubImageSize.y;
    const float IndexA = floor(Instance.mSubImageIndex);
    const float IndexB = min(IndexA + 1.0f, Total - 1.0f);
    FOutput Output = (FOutput)0;

    Output.mPosition = mul(float4(World, 1.0f), ViewProjection);
    Output.mUVA = CellUV(IndexA, Corner);
    Output.mUVB = CellUV(IndexB, Corner);
    Output.mBlend = frac(Instance.mSubImageIndex);
    Output.mColor = Instance.mColor * Tint;
    Output.mCorner = Corner;
    Output.mCells = float2(IndexA, IndexB);
    Output.mFade = Instance.mColor.a;

    if (NoiseFlags.w > 0.5f) {
        const uint First = (Instance.mCounter + 1u) * 2654435761u;
        const uint Second = (First ^ (First >> 15)) * 2246822519u;

        Output.mSeed = float2(First >> 16, Second >> 16) / 65536.0f;
    }

    return Output;
}

/**
 * @brief 스크롤·흔들림을 적용한 좌표로 SubUV 칸 하나를 읽습니다. 칸 안에서 반복하므로 미분은 반복하기 전 좌표의 것을 받습니다.
 */
float4 SampleCell(float Index, float2 UV, float2 DDX, float2 DDY) {
    if (NoiseFlags.y > 0.5f) {
        return SpriteTexture.SampleGrad(WrapSampler, CellUV(Index, frac(UV)), DDX * SubImageSize.zw, DDY * SubImageSize.zw);
    }

    return SpriteTexture.SampleGrad(SpriteSampler, CellUV(Index, saturate(UV)), DDX * SubImageSize.zw, DDY * SubImageSize.zw);
}

/**
 * @brief SubUV 칸을 섞은 텍스처 색에 파티클 색을 곱합니다.
 */
float4 PixelMain(FOutput Input) : SV_TARGET {
    if (NoiseFlags.x > 0.5f) {
        const float2 NoiseUV = NoiseCoordinate(Input.mCorner, Input.mSeed);
        const float2 UV = EffectTextureCoordinate(Input.mCorner, NoiseUV);
        const float2 DDX = ddx(Input.mCorner * TextureTransform.xy);
        const float2 DDY = ddy(Input.mCorner * TextureTransform.xy);
        float4 Moved = SampleCell(Input.mCells.x, UV, DDX, DDY);

        if (Input.mBlend > 0.0f) {
            Moved = lerp(Moved, SampleCell(Input.mCells.y, UV, DDX, DDY), Input.mBlend);
        }

        return FinishParticle(ApplyNoise(Moved, Input.mColor, Input.mFade, Input.mCorner, NoiseUV));
    }

    float4 Texel = SpriteTexture.Sample(SpriteSampler, Input.mUVA);

    if (Input.mBlend > 0.0f) {
        Texel = lerp(Texel, SpriteTexture.Sample(SpriteSampler, Input.mUVB), Input.mBlend);
    }

    return FinishParticle(Texel * Input.mColor);
}
