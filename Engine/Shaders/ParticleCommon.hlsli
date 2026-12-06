/**
 * @file ParticleCommon.hlsli
 * @brief 스프라이트와 띠 파티클이 함께 쓰는 상수와 UV 스크롤·노이즈 계산입니다.
 */

#ifndef PARTICLE_COMMON_HLSLI
#define PARTICLE_COMMON_HLSLI

/**
 * @brief 뷰와 에미터 묶음 하나에 공통인 상수입니다. Renderer::FParticleRenderer::FConstants와 배치가 같아야 합니다.
 */
cbuffer ParticleConstants : register(b0) {
    float4x4 ViewProjection;

    /**
     * @brief 월드 공간 카메라 오른쪽 방향입니다. 띠는 쓰지 않습니다.
     */
    float4 CameraRight;

    /**
     * @brief 월드 공간 카메라 위쪽 방향입니다. 띠는 쓰지 않습니다.
     */
    float4 CameraUp;

    /**
     * @brief SubUV 가로 칸 수, 세로 칸 수, 1/가로, 1/세로입니다. 띠는 쓰지 않습니다.
     */
    float4 SubImageSize;

    /**
     * @brief 머티리얼 기본 색이며 파티클 색에 곱합니다.
     */
    float4 Tint;

    /**
     * @brief 텍스처 타일 U·V, 이동량 U·V입니다.
     */
    float4 TextureTransform;

    /**
     * @brief 노이즈 타일 U·V, 이동량 U·V입니다.
     */
    float4 NoiseTransform;

    /**
     * @brief 흔들림 폭, 밝기 비율, 잘라 내는 비율, 경계 부드러움입니다.
     */
    float4 NoiseEffect;

    /**
     * @brief 사용 여부, 텍스처 반복, 알파로 갉아먹기, 파티클별 시작 위치입니다.
     */
    float4 NoiseFlags;
};

Texture2D NoiseTexture : register(t21);

SamplerState WrapSampler : register(s10);

/**
 * @brief 0~1 좌표에 해당하는 노이즈 좌표입니다.
 */
float2 NoiseCoordinate(float2 Base, float2 Seed) {
    return Base * NoiseTransform.xy + NoiseTransform.zw + Seed;
}

/**
 * @brief 타일·스크롤과 노이즈 흔들림을 적용한 텍스처 좌표입니다. 반복하지 않는 방향을 자르는 일은 호출한 쪽이 합니다.
 */
float2 EffectTextureCoordinate(float2 Base, float2 NoiseUV) {
    float2 UV = Base * TextureTransform.xy + TextureTransform.zw;

    if (NoiseEffect.x != 0.0f) {
        const float2 DDX = ddx(Base * NoiseTransform.xy);
        const float2 DDY = ddy(Base * NoiseTransform.xy);
        // 같은 노이즈의 떨어진 두 곳을 읽어 U와 V를 따로 흔듭니다. 흑백 텍스처에서도 동작합니다.
        const float First = NoiseTexture.SampleGrad(WrapSampler, NoiseUV + float2(0.17f, 0.53f), DDX, DDY).r;
        const float Second = NoiseTexture.SampleGrad(WrapSampler, NoiseUV + float2(0.71f, 0.29f), DDX, DDY).r;

        UV += (float2(First, Second) - 0.5f) * NoiseEffect.x;
    }

    return UV;
}

/**
 * @brief 노이즈로 밝기를 흔들고 값이 낮은 곳을 잘라 냅니다.
 * @param Texel 텍스처에서 읽은 색입니다.
 * @param Color 파티클 색에 머티리얼 색을 곱한 값입니다.
 * @param Fade 머티리얼 색을 곱하기 전의 파티클 알파입니다.
 */
float4 ApplyNoise(float4 Texel, float4 Color, float Fade, float2 Base, float2 NoiseUV) {
    const float Value = NoiseTexture.SampleGrad(WrapSampler, NoiseUV, ddx(Base * NoiseTransform.xy), ddy(Base * NoiseTransform.xy)).r;
    const bool Dissolve = NoiseFlags.z > 0.5f;
    const float Eaten = saturate(NoiseEffect.z + (Dissolve ? 1.0f - saturate(Fade) : 0.0f));
    const float Softness = max(NoiseEffect.w, 0.001f);
    // Eaten이 0이면 모두 남고 1이면 모두 지워지도록 경계를 부드러움만큼 넓힌 범위에서 움직입니다.
    const float Coverage = saturate((Value - (Eaten * (1.0f + Softness) - Softness)) / Softness);
    float4 Surface;

    Surface.rgb = Texel.rgb * Color.rgb * lerp(1.0f, Value * 2.0f, NoiseEffect.y);
    Surface.a = Texel.a * (Dissolve ? Tint.a : Color.a) * Coverage;

    return Surface;
}

/**
 * @brief 장면 컬러는 HDR 형식이라 값이 잘리지 않습니다. RGB는 1을 넘겨 블룸에 쓰고, 블렌드 비율인 알파와 음수는 여기서 막습니다.
 */
float4 FinishParticle(float4 Surface) {
    Surface = float4(max(Surface.rgb, 0.0f), saturate(Surface.a));
    clip(Surface.a - 0.001f);

    return Surface;
}

#endif
