/**
 * @file Bloom.hlsl
 * @brief 화면 범위를 넘는 HDR 밝기를 퍼뜨리는 블룸과, 장면 컬러를 0~1로 옮기는 하이라이트 합성을 처리합니다.
 * @details 정점 셰이더는 PostProcess.hlsl의 VertexMain을 함께 씁니다.
 */

/**
 * @brief FPostProcessConstants 중 이 셰이더가 읽는 항목입니다.
 */
cbuffer PostProcessConstants : register(b0) {
    /**
     * @brief 출력 크기 XY와 입력 텍셀의 UV 크기 ZW입니다.
     */
    float4 ScreenSize : packoffset(c9);

    /**
     * @brief 축소에서는 X가 문턱값, Y가 문턱값 적용 여부입니다. 합성에서는 Y가 블룸 세기, ZW가 블룸 텍셀의 UV 크기입니다.
     */
    float4 Settings : packoffset(c13);
};

Texture2D<float4> Source : register(t0);
Texture2D<float4> BloomResult : register(t1);
SamplerState LinearClamp : register(s0);

struct FVertexOutput {
    float4 mPosition : SV_POSITION;
    float2 mUV : TEXCOORD0;
};

/**
 * @brief 블룸으로 퍼뜨리는 밝기의 상한입니다. 튀는 픽셀 하나가 화면을 덮지 않게 합니다.
 */
static const float MaxBloomBrightness = 64.0f;

/**
 * @brief 흰색 쪽으로 옮기는 정도입니다. 1을 이만큼 넘은 색은 남은 여유의 절반이 흰색으로 채워집니다.
 */
static const float HighlightRange = 4.0f;

float MaxChannel(float3 Color) {
    return max(Color.r, max(Color.g, Color.b));
}

/**
 * @brief 음수와 NaN은 0으로, 무한대는 큰 유한값으로 바꿉니다. D3D의 min·max는 NaN이 아닌 쪽을 돌려줍니다.
 */
float3 Sanitize(float3 Color) {
    return min(max(Color, 0.0f), 65000.0f);
}

float3 SampleDownsample(float2 UV) {
    float3 Color = Sanitize(Source.SampleLevel(LinearClamp, UV, 0.0f).rgb);

    if (Settings.y > 0.5f) {
        const float Brightness = MaxChannel(Color);
        const float Limited = min(Brightness, MaxBloomBrightness);
        // 색조를 유지한 채 문턱값을 넘는 만큼만 남깁니다.
        Color *= max(Limited - Settings.x, 0.0f) / max(Brightness, 0.0001f);
    }

    return Color;
}

/**
 * @brief 13개 표본을 겹친 상자 다섯 개로 묶어 절반 크기로 줄입니다. 작고 밝은 점이 깜빡이는 것을 줄입니다.
 */
float4 DownsampleBloom(FVertexOutput Input) : SV_TARGET {
    const float2 Texel = ScreenSize.zw;
    const float3 A = SampleDownsample(Input.mUV + Texel * float2(-2.0f, -2.0f));
    const float3 B = SampleDownsample(Input.mUV + Texel * float2(0.0f, -2.0f));
    const float3 C = SampleDownsample(Input.mUV + Texel * float2(2.0f, -2.0f));
    const float3 D = SampleDownsample(Input.mUV + Texel * float2(-2.0f, 0.0f));
    const float3 E = SampleDownsample(Input.mUV);
    const float3 F = SampleDownsample(Input.mUV + Texel * float2(2.0f, 0.0f));
    const float3 G = SampleDownsample(Input.mUV + Texel * float2(-2.0f, 2.0f));
    const float3 H = SampleDownsample(Input.mUV + Texel * float2(0.0f, 2.0f));
    const float3 I = SampleDownsample(Input.mUV + Texel * float2(2.0f, 2.0f));
    const float3 J = SampleDownsample(Input.mUV + Texel * float2(-1.0f, -1.0f));
    const float3 K = SampleDownsample(Input.mUV + Texel * float2(1.0f, -1.0f));
    const float3 L = SampleDownsample(Input.mUV + Texel * float2(-1.0f, 1.0f));
    const float3 M = SampleDownsample(Input.mUV + Texel * float2(1.0f, 1.0f));
    const float3 Color = E * 0.125f + (A + C + G + I) * 0.03125f + (B + D + F + H) * 0.0625f + (J + K + L + M) * 0.125f;

    return float4(Color, 1.0f);
}

float3 SampleTent(Texture2D<float4> Texture, float2 UV, float2 Texel) {
    float3 Color = Texture.SampleLevel(LinearClamp, UV, 0.0f).rgb * 4.0f;
    Color += Texture.SampleLevel(LinearClamp, UV + float2(-Texel.x, 0.0f), 0.0f).rgb * 2.0f;
    Color += Texture.SampleLevel(LinearClamp, UV + float2(Texel.x, 0.0f), 0.0f).rgb * 2.0f;
    Color += Texture.SampleLevel(LinearClamp, UV + float2(0.0f, -Texel.y), 0.0f).rgb * 2.0f;
    Color += Texture.SampleLevel(LinearClamp, UV + float2(0.0f, Texel.y), 0.0f).rgb * 2.0f;
    Color += Texture.SampleLevel(LinearClamp, UV - Texel, 0.0f).rgb;
    Color += Texture.SampleLevel(LinearClamp, UV + Texel, 0.0f).rgb;
    Color += Texture.SampleLevel(LinearClamp, UV + float2(Texel.x, -Texel.y), 0.0f).rgb;
    Color += Texture.SampleLevel(LinearClamp, UV + float2(-Texel.x, Texel.y), 0.0f).rgb;

    return Color / 16.0f;
}

/**
 * @brief 작은 단계를 부드럽게 키워 출력합니다. 렌더러가 큰 단계에 더합니다.
 */
float4 UpsampleBloom(FVertexOutput Input) : SV_TARGET {
    return float4(SampleTent(Source, Input.mUV, ScreenSize.zw), 1.0f);
}

/**
 * @brief 장면에 블룸을 더하고 화면 범위로 옮깁니다.
 * @details RGB가 모두 1 이하인 픽셀은 값이 그대로입니다. 1을 넘으면 넘은 만큼 흰색에 가까워져 빛의 중심이 하얗게 보입니다.
 */
float4 ComposeHighlights(FVertexOutput Input) : SV_TARGET {
    const float4 Scene = Source.Load(int3(int2(Input.mPosition.xy), 0));
    float3 Color = Sanitize(Scene.rgb);

    if (Settings.y > 0.0f) {
        Color += SampleTent(BloomResult, Input.mUV, Settings.zw) * Settings.y;
    }

    const float Excess = max(MaxChannel(Color) - 1.0f, 0.0f);
    const float Whiten = Excess / (Excess + HighlightRange);

    return float4(lerp(saturate(Color), float3(1.0f, 1.0f, 1.0f), Whiten), saturate(Scene.a));
}
