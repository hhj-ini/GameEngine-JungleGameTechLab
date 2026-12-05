#include "FGameUIRenderer.h"
#include "FTextRenderer.h"
#include "Asset/UTexture2D.h"
#include "Core/Math/FVector2.h"
#include "Engine/FDrawText.h"
#include "Engine/UI/FWidgetDrawList.h"

#include <cmath>

namespace Renderer {

	FGameUIRenderer::FGameUIRenderer() = default;

	FGameUIRenderer::~FGameUIRenderer() = default;

	bool FGameUIRenderer::Initialize(ID3D11Device* Device) {
		if (Device == nullptr) {
			return false;
		}

		D3D11_SAMPLER_DESC Sampler{};
		Sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
		Sampler.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
		Sampler.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
		Sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
		Sampler.MaxLOD = D3D11_FLOAT32_MAX;

		D3D11_RASTERIZER_DESC Rasterizer{};
		Rasterizer.FillMode = D3D11_FILL_SOLID;
		Rasterizer.CullMode = D3D11_CULL_NONE;
		Rasterizer.DepthClipEnable = false;

		Core::FString Error{};

		return mConstants.Create(Device, Error) && SUCCEEDED(Device->CreateSamplerState(&Sampler, mSampler.GetAddressOf())) && SUCCEEDED(Device->CreateRasterizerState(&Rasterizer, mRasterizer.GetAddressOf()));
	}

	bool FGameUIRenderer::CreateShaders(ID3D11Device* Device, std::span<const Uint8> VertexCode, std::span<const Uint8> PixelCode) {
		if (Device == nullptr) {
			return false;
		}

		Microsoft::WRL::ComPtr<ID3D11VertexShader> Vertex{};
		Microsoft::WRL::ComPtr<ID3D11PixelShader> Pixel{};

		if (FAILED(Device->CreateVertexShader(VertexCode.data(), VertexCode.size(), nullptr, Vertex.GetAddressOf())) || FAILED(Device->CreatePixelShader(PixelCode.data(), PixelCode.size(), nullptr, Pixel.GetAddressOf()))) {
			return false;
		}

		mVertexShader = std::move(Vertex);
		mPixelShader = std::move(Pixel);

		return true;
	}

	Uint32 FGameUIRenderer::Render(ID3D11Device* Device, ID3D11DeviceContext* Context, const Engine::FWidgetDrawList& DrawList, const FVector2& ViewportSize, Renderer::FTextRenderer* TextRenderer, ID3D11BlendState* BlendState, ID3D11DepthStencilState* DepthDisabledState) {
		if (Context == nullptr || DrawList.IsEmpty() || ViewportSize.x <= 0.0f || ViewportSize.y <= 0.0f) {
			return 0u;
		}

		// 이전 후처리나 그림자 패스의 뷰포트 상태와 무관하게 전체 화면 뷰포트를 명시적으로 바인딩
		const D3D11_VIEWPORT FullViewport{0.0f, 0.0f, ViewportSize.x, ViewportSize.y, 0.0f, 1.0f};
		Context->RSSetViewports(1u, &FullViewport);
		Context->RSSetScissorRects(0u, nullptr);

		const float BlendFactor[4]{0.0f, 0.0f, 0.0f, 0.0f};
		Uint32 DrawCalls{};

		for (const auto& Command : DrawList.GetCommands()) {
			if (Command.mType == Engine::EWidgetDrawCommandType::Text) {
				if (TextRenderer == nullptr || Command.mText.empty()) {
					continue;
				}

				Context->OMSetBlendState(BlendState, BlendFactor, 0xFFFFFFFFu);
				Context->OMSetDepthStencilState(DepthDisabledState, 0u);
				Context->RSSetState(mRasterizer.Get());

				FVector2 BoundsMin{};
				FVector2 BoundsMax{};
				const bool HasBounds{TextRenderer->GetBounds(Command.mText, BoundsMin, BoundsMax, Command.mFontName, Command.mHorizontalAlignment)};
				const float TextWidth{HasBounds ? (BoundsMax.x - BoundsMin.x) * Command.mFontSize : 0.0f};
				const float TextHeight{HasBounds ? (BoundsMax.y - BoundsMin.y) * Command.mFontSize : Command.mFontSize};
				const float OffsetX{HasBounds ? -BoundsMin.x * Command.mFontSize : 0.0f};
				const float OffsetY{HasBounds ? BoundsMax.y * Command.mFontSize : Command.mFontSize * 0.8f};

				float PosX{Command.mRect.mX + OffsetX};
				float PosY{Command.mRect.mY + OffsetY};

				if (Command.mHorizontalAlignment == Engine::EWidgetHorizontalAlignment::Center) {
					PosX = Command.mRect.mX + (Command.mRect.mWidth - TextWidth) * 0.5f + OffsetX;
				} else if (Command.mHorizontalAlignment == Engine::EWidgetHorizontalAlignment::Right) {
					PosX = Command.mRect.mX + Command.mRect.mWidth - TextWidth + OffsetX;
				}

				if (Command.mVerticalAlignment == Engine::EWidgetVerticalAlignment::Center) {
					PosY = Command.mRect.mY + (Command.mRect.mHeight - TextHeight) * 0.5f + OffsetY;
				} else if (Command.mVerticalAlignment == Engine::EWidgetVerticalAlignment::Bottom) {
					PosY = Command.mRect.mY + Command.mRect.mHeight - TextHeight + OffsetY;
				}

				Engine::FDrawText DrawText{};
				DrawText.mText = Command.mText;
				DrawText.mPosition = {PosX, PosY, 0.0f};
				DrawText.mScale = {1.0f, 1.0f};
				DrawText.mSize = Command.mFontSize;
				DrawText.mFontName = Command.mFontName;
				DrawText.mColor = Command.mColor;
				DrawText.mScreenSpace = true;

				if (TextRenderer->DrawScreenSpace(Context, DrawText, ViewportSize, Command.mHorizontalAlignment)) {
					++DrawCalls;
				}

				continue;
			}

			if (mVertexShader == nullptr || mPixelShader == nullptr) {
				continue;
			}

			ID3D11ShaderResourceView* TextureSRV{};
			bool UseTexture{};

			if (Command.mType == Engine::EWidgetDrawCommandType::TexturedRect && Command.mTexture != nullptr) {
				if (Command.mTexture->GetShaderResourceView() == nullptr && Device != nullptr) {
					Command.mTexture->CreateResources(Device);
				}

				TextureSRV = Command.mTexture->GetShaderResourceView();
				UseTexture = TextureSRV != nullptr;
			}

			const float LeftNDC{2.0f * Command.mRect.mX / ViewportSize.x - 1.0f};
			const float RightNDC{2.0f * (Command.mRect.mX + Command.mRect.mWidth) / ViewportSize.x - 1.0f};
			const float TopNDC{1.0f - 2.0f * Command.mRect.mY / ViewportSize.y};
			const float BottomNDC{1.0f - 2.0f * (Command.mRect.mY + Command.mRect.mHeight) / ViewportSize.y};

			FGameUIConstants Constants{};
			Constants.mRectNDC = {LeftNDC, TopNDC, RightNDC, BottomNDC};
			Constants.mUVRect = Command.mUVRect;
			Constants.mColor = Command.mColor;
			Constants.mOptions = {UseTexture ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f};
			if (Command.mType == Engine::EWidgetDrawCommandType::Line) {
				Constants.mUVRect = Command.mLineEndpoints;
				Constants.mOptions.y = Command.mLineWidth;
			}

			mConstants.Update(Context, Constants);
			mConstants.Bind(Context, RenderCore::EShaderStage::Vertex | RenderCore::EShaderStage::Pixel, 0u);

			ID3D11SamplerState* Sampler{mSampler.Get()};

			Context->IASetInputLayout(nullptr);
			Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
			Context->VSSetShader(mVertexShader.Get(), nullptr, 0u);
			Context->PSSetShader(mPixelShader.Get(), nullptr, 0u);
			Context->PSSetSamplers(0u, 1u, &Sampler);
			Context->PSSetShaderResources(0u, 1u, &TextureSRV);
			Context->RSSetState(mRasterizer.Get());
			Context->OMSetBlendState(BlendState, BlendFactor, 0xFFFFFFFFu);
			Context->OMSetDepthStencilState(DepthDisabledState, 0u);

			Context->Draw(4u, 0u);
			++DrawCalls;

			ID3D11ShaderResourceView* NullSRV{};
			Context->PSSetShaderResources(0u, 1u, &NullSRV);
		}

		return DrawCalls;
	}

	std::size_t FGameUIRenderer::GetResourceBytes() const {
		return sizeof(FGameUIConstants);
	}

}
