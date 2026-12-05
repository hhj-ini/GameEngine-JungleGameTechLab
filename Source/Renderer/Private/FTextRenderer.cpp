/**
 * @file FTextRenderer.cpp
 * @brief 텍스트 배치, 정점 업로드와 거리 필드 렌더링을 구현합니다.
 * @ingroup Renderer
 */

#include "Core/Types.h"
#include "FTextRenderer.h"
#include "RendererStats.h"
#include "Engine/FDrawText.h"
#include "Engine/FSceneView.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Core/Base/ErrorHandler.h"

#include <algorithm>
#include <cmath>

namespace Renderer {

    /**
     * @brief 폰트 아틀라스, 텍스처, 샘플러와 상수 버퍼를 준비합니다.
     */
    bool Renderer::FTextRenderer::Initialize(ID3D11Device* Device, const std::filesystem::path& FontPath, FFontDirectories FontDirectories) {
        std::unique_ptr<FFont> DefaultFont{LoadFont(Device, FontPath)};

        if (DefaultFont == nullptr) {
            Core::ErrorHandler::Report("Text", "Cannot load the font atlas", Core::ErrorHandler::EErrorLevel::Error);

            return false;
        }

        D3D11_SAMPLER_DESC Sampler{};
        Sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        Sampler.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
        Sampler.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        Sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        Sampler.MaxLOD = D3D11_FLOAT32_MAX;

        Core::FString Error{};

        if (!mConstants.Create(Device, Error) || FAILED(Device->CreateSamplerState(&Sampler, mSampler.GetAddressOf()))) {
            return false;
        }

        mDefaultFont = std::move(DefaultFont);
        mFontDirectories = std::move(FontDirectories);
        mDevice = Device;
        mFonts.clear();
        mLayouts.clear();

        return true;
    }

    /**
     * @brief 아틀라스 JSON과 같은 이름의 PNG를 읽어 GPU 텍스처를 만듭니다.
     */
    std::unique_ptr<Renderer::FTextRenderer::FFont> Renderer::FTextRenderer::LoadFont(ID3D11Device* Device, const std::filesystem::path& FontPath) {
        auto Font{std::make_unique<FFont>()};
        auto Texture{CoreUObject::NewObject<Asset::UTexture2D>()};
        std::filesystem::path ImagePath{FontPath};
        ImagePath.replace_extension(L".png");

        if (Device == nullptr || !Font->mAtlas.Load(FontPath) || !Texture->LoadFromFile(ImagePath, false) || Texture->GetSizeX() != Font->mAtlas.GetWidth() || Texture->GetSizeY() != Font->mAtlas.GetHeight() || !Texture->CreateResources(Device)) {
            return nullptr;
        }

        Font->mTexture = std::move(Texture);

        return Font;
    }

    /**
     * @brief 이름의 글꼴을 찾아 처음 쓸 때 불러옵니다.
     */
    const Renderer::FTextRenderer::FFont* Renderer::FTextRenderer::ResolveFont(const Core::FString& FontName, const Core::FString& Text) {
        if (FontName.empty() || !mFontDirectories) {
            return mDefaultFont.get();
        }

        // 프로젝트를 바꾸면 찾을 폴더가 달라지므로 불러온 글꼴을 비웁니다.
        Core::TArray<std::filesystem::path> Directories{mFontDirectories()};

        if (Directories != mSearchedDirectories) {
            mSearchedDirectories = std::move(Directories);
            mFonts.clear();
            mLayouts.clear();
        }

        auto Position{mFonts.find(FontName)};

        if (Position == mFonts.end()) {
            std::unique_ptr<FFont> Font{};
            const bool ValidName{FontName.size() <= 64 && std::all_of(FontName.begin(), FontName.end(), [](char Character) {
                return (Character >= 'A' && Character <= 'Z') || (Character >= 'a' && Character <= 'z') || (Character >= '0' && Character <= '9') || Character == '-' || Character == '_';
            })};

            for (const std::filesystem::path& Directory : mSearchedDirectories) {
                const std::filesystem::path Path{Directory / (FontName + ".json")};
                std::error_code Error{};

                if (!ValidName || !std::filesystem::is_regular_file(Path, Error)) {
                    continue;
                }

                Font = LoadFont(mDevice.Get(), Path);

                if (Font == nullptr) {
                    Core::ErrorHandler::Report("Text", "Cannot load the font atlas " + Path.string(), Core::ErrorHandler::EErrorLevel::Warning);
                }

                break;
            }

            if (Font == nullptr) {
                Core::ErrorHandler::Report("Text", "Font '" + FontName + "' is not available. The default font is used.", Core::ErrorHandler::EErrorLevel::Warning);
            }

            Position = mFonts.emplace(FontName, std::move(Font)).first;
        }

        // 숫자 전용 글꼴에 한글을 넣는 경우처럼 글리프가 빠지면 문자열 전체를 기본 글꼴로 그립니다.
        const FFont* Font{Position->second.get()};

        return Font != nullptr && Font->mAtlas.HasGlyphs(Text) ? Font : mDefaultFont.get();
    }

    /**
     * @brief 컴파일한 바이트코드로 셰이더와 입력 레이아웃을 교체합니다.
     */
    bool Renderer::FTextRenderer::CreateShaders(ID3D11Device* Device, std::span<const Uint8> VertexCode, std::span<const Uint8> PixelCode) {
        Microsoft::WRL::ComPtr<ID3D11VertexShader> Vertex{};
        Microsoft::WRL::ComPtr<ID3D11PixelShader> Pixel{};
        Microsoft::WRL::ComPtr<ID3D11InputLayout> Layout{};
        const Core::TStaticArray<D3D11_INPUT_ELEMENT_DESC, 2> Elements{{{"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Renderer::FTextVertex, mPosition), D3D11_INPUT_PER_VERTEX_DATA, 0}, {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Renderer::FTextVertex, mUV), D3D11_INPUT_PER_VERTEX_DATA, 0}}};

        if (FAILED(Device->CreateVertexShader(VertexCode.data(), VertexCode.size(), nullptr, Vertex.GetAddressOf())) || FAILED(Device->CreatePixelShader(PixelCode.data(), PixelCode.size(), nullptr, Pixel.GetAddressOf())) || FAILED(Device->CreateInputLayout(Elements.data(), static_cast<UINT>(Elements.size()), VertexCode.data(), VertexCode.size(), Layout.GetAddressOf()))) {
            return false;
        }

        mVertexShader = std::move(Vertex);
        mPixelShader = std::move(Pixel);
        mLayout = std::move(Layout);

        return true;
    }

    /**
     * @brief 문자 정점을 공통 동적 버퍼에 업로드하고 텍스트를 그립니다.
     */
    bool Renderer::FTextRenderer::Draw(ID3D11DeviceContext* Context, const Engine::FDrawText& Text, const Engine::FSceneView& View) {
        if (Text.mText.empty() || Text.mText.size() > 65536 || !std::isfinite(Text.mSize) || Text.mSize <= 0.0f || !Text.mPosition.IsFinite() || !Text.mScale.IsFinite() || !Text.mColor.IsFinite() || Text.mColor.w <= 0.0f || View.mSize.x <= 0.0f || View.mSize.y <= 0.0f) {
            return false;
        }

        const FVector4 Clip{Text.mScreenSpace ? FVector4{2.0f * Text.mPosition.x / View.mSize.x - 1.0f, 1.0f - 2.0f * Text.mPosition.y / View.mSize.y, Text.mPosition.z, 1.0f} : FVector4{Text.mPosition, 1.0f} * View.mViewProjection};

        if (Clip.w <= 0.0001f) {
            return false;
        }

        FTextConstants Constants{};

        if (Text.mScreenSpace) {
            if (Clip.z < 0.0f || Clip.z > Clip.w) {
                return false;
            }

            Constants.mTransform(0, 0) = 2.0f * Text.mSize * Text.mScale.x * Clip.w / View.mSize.x;
            Constants.mTransform(1, 1) = 2.0f * Text.mSize * Text.mScale.y * Clip.w / View.mSize.y;
            Constants.mTransform(3, 0) = Clip.x;
            Constants.mTransform(3, 1) = Clip.y;
            Constants.mTransform(3, 2) = Clip.z;
            Constants.mTransform(3, 3) = Clip.w;
        } else {
            FMatrix World{};

            for (Index_t Column{}; Column < 3; ++Column) {
                World(0, Column) = View.mView(Column, 0) * Text.mSize * Text.mScale.x;
                World(1, Column) = View.mView(Column, 1) * Text.mSize * Text.mScale.y;
            }

            World(3, 0) = Text.mPosition.x;
            World(3, 1) = Text.mPosition.y;
            World(3, 2) = Text.mPosition.z;
            Constants.mTransform = World * View.mViewProjection;
        }

        const FFont* Font{ResolveFont(Text.mFontName, Text.mText)};

        if (Font == nullptr) {
            return false;
        }

        Constants.mColor = Text.mColor;
        Constants.mParameters = {Font->mAtlas.GetDistanceRange(), static_cast<float>(Font->mAtlas.GetWidth()), static_cast<float>(Font->mAtlas.GetHeight()), 0.0f};

		return SubmitText(Context, *Font, Font == mDefaultFont.get() ? Core::FString{} : Text.mFontName, Text.mText, Constants);
    }

	// 씬 뷰 없이 뷰포트 크기만으로 화면 공간 텍스트를 렌더링
	bool Renderer::FTextRenderer::DrawScreenSpace(ID3D11DeviceContext* Context, const Engine::FDrawText& Text, const FVector2& ViewportSize, Engine::EWidgetHorizontalAlignment Alignment) {
		if (Context == nullptr || Text.mText.empty() || Text.mText.size() > 65536 || !std::isfinite(Text.mSize) || Text.mSize <= 0.0f || !Text.mPosition.IsFinite() || !Text.mScale.IsFinite() || !Text.mColor.IsFinite() || Text.mColor.w <= 0.0f || ViewportSize.x <= 0.0f || ViewportSize.y <= 0.0f) {
			return false;
		}

		const FVector4 Clip{2.0f * Text.mPosition.x / ViewportSize.x - 1.0f, 1.0f - 2.0f * Text.mPosition.y / ViewportSize.y, Text.mPosition.z, 1.0f};

		if (Clip.w <= 0.0001f || Clip.z < 0.0f || Clip.z > Clip.w) {
			return false;
		}

		FTextConstants Constants{};
		Constants.mTransform(0, 0) = 2.0f * Text.mSize * Text.mScale.x * Clip.w / ViewportSize.x;
		Constants.mTransform(1, 1) = 2.0f * Text.mSize * Text.mScale.y * Clip.w / ViewportSize.y;
		Constants.mTransform(3, 0) = Clip.x;
		Constants.mTransform(3, 1) = Clip.y;
		Constants.mTransform(3, 2) = Clip.z;
		Constants.mTransform(3, 3) = Clip.w;
		const FFont* Font{ResolveFont(Text.mFontName, Text.mText)};

		if (Font == nullptr) {
			return false;
		}

		Constants.mColor = Text.mColor;
		Constants.mParameters = {Font->mAtlas.GetDistanceRange(), static_cast<float>(Font->mAtlas.GetWidth()), static_cast<float>(Font->mAtlas.GetHeight()), 0.0f};

		return SubmitText(Context, *Font, Font == mDefaultFont.get() ? Core::FString{} : Text.mFontName, Text.mText, Constants, Alignment);
	}

	// 캐시된 텍스트 정점을 업로드하고 파이프라인에 제출
	bool Renderer::FTextRenderer::SubmitText(ID3D11DeviceContext* Context, const FFont& Font, const Core::FString& FontName, const Core::FString& Text, const FTextConstants& Constants, Engine::EWidgetHorizontalAlignment Alignment) {
		if (Context == nullptr || Font.mTexture == nullptr || mVertexShader == nullptr || mPixelShader == nullptr || mLayout == nullptr) {
			return false;
		}

		// 같은 문자열도 글꼴마다 배치가 다르므로 글꼴 이름을 키에 넣습니다. 이름에는 '\x1F'가 들어갈 수 없습니다.
		const Core::FString Key{FontName + '\x1F' + static_cast<char>(Alignment) + Text};

		if (!mLayouts.contains(Key)) {
			if (mLayouts.size() >= 128) {
				mLayouts.clear();
			}

			mLayouts.emplace(Key, Font.mAtlas.BuildVertices(Text, Alignment));
		}

		const Core::TArray<Renderer::FTextVertex>& Vertices{mLayouts.at(Key)};

		if (Vertices.empty()) {
			return false;
		}

		const Uint32 Count{static_cast<Uint32>(Vertices.size())};
		Core::FString Error{};

		if (!mVertices.Upload(Context, Vertices, Error)) {
			Core::ErrorHandler::Report("Text", Error, Core::ErrorHandler::EErrorLevel::Error);

			return false;
		}

		mConstants.Update(Context, Constants);

		ID3D11ShaderResourceView* Atlas{Font.mTexture->GetShaderResourceView()};
		ID3D11SamplerState* Sampler{mSampler.Get()};

		Context->IASetInputLayout(mLayout.Get());
		Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		mVertices.Bind(Context, 0);
		Context->VSSetShader(mVertexShader.Get(), nullptr, 0);
		Context->PSSetShader(mPixelShader.Get(), nullptr, 0);
		mConstants.Bind(Context, RenderCore::EShaderStage::Vertex | RenderCore::EShaderStage::Pixel, 0);
		Context->PSSetShaderResources(0, 1, &Atlas);
		Context->PSSetSamplers(0, 1, &Sampler);
		Context->Draw(Count, 0);
		Renderer::RendererStats::Triangles.Add(Count / 3);

		ID3D11ShaderResourceView* Empty{};

		Context->PSSetShaderResources(0, 1, &Empty);

		return true;
	}

    /**
     * @brief 아틀라스와 정점 및 상수 버퍼의 사용량을 반환합니다.
     */
    std::size_t Renderer::FTextRenderer::GetResourceBytes() const {
        std::size_t Bytes{mVertices.GetResourceBytes() + sizeof(FTextConstants)};

        if (mDefaultFont != nullptr && mDefaultFont->mTexture != nullptr) {
            Bytes += mDefaultFont->mTexture->GetResourceBytes();
        }

        for (const auto& [Name, Font] : mFonts) {
            if (Font != nullptr && Font->mTexture != nullptr) {
                Bytes += Font->mTexture->GetResourceBytes();
            }
        }

        return Bytes;
    }

    /**
     * @brief 문자 평면에서 문자열이 차지하는 경계 사각형을 계산합니다.
     */
    bool Renderer::FTextRenderer::GetBounds(const Core::FString& Text, FVector2& Minimum, FVector2& Maximum, const Core::FString& FontName, Engine::EWidgetHorizontalAlignment Alignment) {
        const FFont* Font{Text.size() <= 65536 ? ResolveFont(FontName, Text) : nullptr};

        if (Font == nullptr) {
            return false;
        }

        const Core::TArray<Renderer::FTextVertex> Vertices{Font->mAtlas.BuildVertices(Text, Alignment)};

        if (Vertices.empty()) {
            return false;
        }

        Minimum = Vertices.front().mPosition;
        Maximum = Minimum;

        for (const Renderer::FTextVertex& Vertex : Vertices) {
            Minimum = {std::min(Minimum.x, Vertex.mPosition.x), std::min(Minimum.y, Vertex.mPosition.y)};
            Maximum = {std::max(Maximum.x, Vertex.mPosition.x), std::max(Maximum.y, Vertex.mPosition.y)};
        }

        return true;
    }

}
