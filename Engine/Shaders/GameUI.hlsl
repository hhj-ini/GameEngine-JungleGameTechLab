// 스크린 공간 게임 UI 사각형 및 텍스처 출력 셰이더

cbuffer GameUIConstants : register(b0) {
	float4 RectNDC;
	float4 UVRect;
	float4 Color;
	float4 Options;
};

struct FPixelInput {
	float4 Position : SV_POSITION;
	float2 UV : TEXCOORD0;
};

Texture2D UITexture : register(t0);
SamplerState UISampler : register(s0);

FPixelInput VertexMain(uint VertexId : SV_VertexID) {
	FPixelInput Output;

	float2 Corner;
	Corner.x = (VertexId == 1 || VertexId == 3) ? 1.0f : 0.0f;
	Corner.y = (VertexId >= 2) ? 1.0f : 0.0f;

	float PosX = lerp(RectNDC.x, RectNDC.z, Corner.x);
	float PosY = lerp(RectNDC.y, RectNDC.w, Corner.y);

	Output.Position = float4(PosX, PosY, 0.0f, 1.0f);
	Output.UV.x = lerp(UVRect.x, UVRect.z, Corner.x);
	Output.UV.y = lerp(UVRect.y, UVRect.w, Corner.y);

	return Output;
}

float4 PixelMain(FPixelInput Input) : SV_TARGET {
	if (Options.y > 0.0f) {
		float2 Segment = UVRect.zw - UVRect.xy;
		float2 Offset = Input.Position.xy - UVRect.xy;
		float T = saturate(dot(Offset, Segment) / max(dot(Segment, Segment), 0.0001f));
		float Coverage = saturate(Options.y * 0.5f + 0.5f - length(Offset - Segment * T));
		return float4(Color.rgb, Color.a * Coverage);
	}

	float4 Sampled = float4(1.0f, 1.0f, 1.0f, 1.0f);

	if (Options.x > 0.5f) {
		Sampled = UITexture.Sample(UISampler, Input.UV);
	}

	return Sampled * Color;
}
