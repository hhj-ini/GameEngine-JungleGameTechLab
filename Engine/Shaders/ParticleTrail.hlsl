/**
 * @file ParticleTrail.hlsl
 * @brief 빔·리본 파티클 띠를 월드 공간 삼각형 목록으로 그립니다.
 */

#pragma pack_matrix(row_major)

#include "ParticleCommon.hlsli"

/**
 * @brief Renderer::FParticleRenderer::FTrailVertex와 같은 48바이트 배치입니다.
 */
struct FParticleTrailVertex {
    float3 mPosition;
    float mU;
    float4 mColor;
    float mV;
    float3 mPadding;
};

StructuredBuffer<FParticleTrailVertex> Vertices : register(t1);

Texture2D TrailTexture : register(t0);

SamplerState TrailSampler : register(s0);

struct FOutput {
    float4 mPosition : SV_POSITION;
    float2 mUV : TEXCOORD0;
    float4 mColor : COLOR0;

    /**
     * @brief 머티리얼 색을 곱하기 전의 띠 알파입니다.
     */
    float mFade : TEXCOORD1;
};

/**
 * @brief 렌더러가 펼친 정점을 정점 번호로 읽어 투영합니다.
 */
FOutput VertexMain(uint VertexIndex : SV_VertexID) {
    const FParticleTrailVertex Vertex = Vertices[VertexIndex];
    FOutput Output = (FOutput)0;

    Output.mPosition = mul(float4(Vertex.mPosition, 1.0f), ViewProjection);
    Output.mUV = float2(Vertex.mU, Vertex.mV);
    Output.mColor = Vertex.mColor * Tint;
    Output.mFade = Vertex.mColor.a;

    return Output;
}

/**
 * @brief 띠 텍스처 색에 띠 색을 곱합니다.
 */
float4 PixelMain(FOutput Input) : SV_TARGET {
    if (NoiseFlags.x > 0.5f) {
        const float2 NoiseUV = NoiseCoordinate(Input.mUV, float2(0.0f, 0.0f));
        const float2 UV = EffectTextureCoordinate(Input.mUV, NoiseUV);
        const float2 DDX = ddx(Input.mUV * TextureTransform.xy);
        const float2 DDY = ddy(Input.mUV * TextureTransform.xy);
        float4 Moved;

        if (NoiseFlags.y > 0.5f) {
            Moved = TrailTexture.SampleGrad(WrapSampler, UV, DDX, DDY);
        } else {
            // U는 길이 방향으로 이어지는 좌표라 TrailSampler가 반복하게 두고 V만 자릅니다.
            Moved = TrailTexture.SampleGrad(TrailSampler, float2(UV.x, saturate(UV.y)), DDX, DDY);
        }

        return FinishParticle(ApplyNoise(Moved, Input.mColor, Input.mFade, Input.mUV, NoiseUV));
    }

    return FinishParticle(TrailTexture.Sample(TrailSampler, Input.mUV) * Input.mColor);
}
