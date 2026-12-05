#include "FParticleRenderer.h"
#include "RendererStats.h"
#include "Asset/UMaterial.h"
#include "Engine/FSceneView.h"
#include "CoreUObject/Reflection/NewObject.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Renderer {

    namespace {

        constexpr Uint32 DefaultTextureSize{64};

        constexpr Uint32 NoiseTextureSize{256};

        /**
         * @brief ParticleCommon.hlsli의 노이즈 텍스처·샘플러 슬롯이며, 다른 패스가 쓰지 않는 번호입니다.
         */
        constexpr UINT NoiseTextureSlot{21};

        constexpr UINT WrapSamplerSlot{10};

        /**
         * @brief 격자 한 점의 0~1 난수입니다. 실행할 때마다 같은 값입니다.
         */
        float LatticeValue(Uint32 X, Uint32 Y, Uint32 Period) {
            Uint32 Hash{X * 374761393u + Y * 668265263u + Period * 2246822519u};

            Hash = (Hash ^ (Hash >> 13)) * 1274126177u;
            Hash ^= Hash >> 16;

            return static_cast<float>(Hash & 0xFFFFu) / 65535.0f;
        }

        /**
         * @brief 격자를 반복하는 값 노이즈를 여러 크기로 겹친 뒤, 값이 0~255에 고르게 퍼지도록 순위로 바꿉니다.
         * @details 고르게 퍼져 있어야 잘라 내는 비율이 지워지는 넓이와 비례합니다.
         */
        Core::TArray<Uint8> MakeNoisePixels() {
            constexpr Uint32 Count{NoiseTextureSize * NoiseTextureSize};
            Core::TArray<std::pair<float, Uint32>> Values(Count);

            for (Uint32 Y{}; Y < NoiseTextureSize; ++Y) {
                for (Uint32 X{}; X < NoiseTextureSize; ++X) {
                    float Value{};
                    float Amplitude{1.0f};

                    for (Uint32 Period{4}; Period <= 32; Period *= 2) {
                        const float PositionX{static_cast<float>(X * Period) / static_cast<float>(NoiseTextureSize)};
                        const float PositionY{static_cast<float>(Y * Period) / static_cast<float>(NoiseTextureSize)};
                        const Uint32 Left{static_cast<Uint32>(PositionX)};
                        const Uint32 Top{static_cast<Uint32>(PositionY)};
                        const auto Ease{[](float T) {
                            return T * T * T * (T * (T * 6.0f - 15.0f) + 10.0f);
                        }};
                        const float BlendX{Ease(PositionX - static_cast<float>(Left))};
                        const float BlendY{Ease(PositionY - static_cast<float>(Top))};
                        const Uint32 Right{(Left + 1) % Period};
                        const Uint32 Bottom{(Top + 1) % Period};
                        const float Upper{std::lerp(LatticeValue(Left, Top, Period), LatticeValue(Right, Top, Period), BlendX)};
                        const float Lower{std::lerp(LatticeValue(Left, Bottom, Period), LatticeValue(Right, Bottom, Period), BlendX)};

                        Value += std::lerp(Upper, Lower, BlendY) * Amplitude;
                        Amplitude *= 0.55f;
                    }

                    Values[Y * NoiseTextureSize + X] = {Value, Y * NoiseTextureSize + X};
                }
            }

            std::ranges::sort(Values);

            Core::TArray<Uint8> Pixels(static_cast<Index_t>(Count) * 4, Uint8{255});

            for (Uint32 Rank{}; Rank < Count; ++Rank) {
                const Index_t Offset{static_cast<Index_t>(Values[Rank].second) * 4};
                const Uint8 Level{static_cast<Uint8>(Rank / (Count / 256))};

                Pixels[Offset] = Level;
                Pixels[Offset + 1] = Level;
                Pixels[Offset + 2] = Level;
            }

            return Pixels;
        }

        /**
         * @brief 파티클이 이보다 적은 묶음은 256칸을 두 번 세는 것보다 비교 정렬이 쌉니다.
         */
        constexpr std::size_t RadixSortThreshold{128};

        /**
         * @brief 거리 키를 나누는 칸의 마지막 번호입니다.
         */
        constexpr float MaximumSortKey{65535.0f};

        /**
         * @brief 되돌아가는 꼭짓점에서 폭을 이 배율까지 줄입니다.
         */
        constexpr float MinimumPinch{0.1f};

        // 90°보다 더 꺾인 점에서 폭 배율을 줄여, 되돌아가는 꼭짓점에서 폭이 진행 방향으로 누워 띠가 접히는 것을 막습니다.
        float ComputePinch(std::span<const Engine::FParticleTrailPoint> Points, Index_t Index) {
            if (Index == 0 || Index + 1 >= Points.size()) {
                return 1.0f;
            }

            const FVector In{Points[Index].mPosition - Points[Index - 1].mPosition};
            const FVector Out{Points[Index + 1].mPosition - Points[Index].mPosition};

            if (In.Length() < 0.0001f || Out.Length() < 0.0001f) {
                return 1.0f;
            }

            const float Cosine{In.Normalized().Dot(Out.Normalized())};

            return Cosine >= 0.0f ? 1.0f : MinimumPinch + (1.0f - MinimumPinch) * (Cosine + 1.0f);
        }

    }

    Renderer::FParticleRenderer::FParticleRenderer() = default;

    Renderer::FParticleRenderer::~FParticleRenderer() = default;

    bool Renderer::FParticleRenderer::Initialize(ID3D11Device* Device) {
        D3D11_SAMPLER_DESC Sampler{};
        Sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        Sampler.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
        Sampler.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        Sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        Sampler.MaxLOD = D3D11_FLOAT32_MAX;

        Core::FString Error{};

        // 띠는 길이 방향으로 텍스처를 반복하므로 U만 감쌉니다.
        D3D11_SAMPLER_DESC TrailSampler{Sampler};
        TrailSampler.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;

        D3D11_SAMPLER_DESC WrapSampler{TrailSampler};
        WrapSampler.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;

        if (!mConstants.Create(Device, Error) || FAILED(Device->CreateSamplerState(&Sampler, mSampler.GetAddressOf())) || FAILED(Device->CreateSamplerState(&TrailSampler, mTrailSampler.GetAddressOf())) || FAILED(Device->CreateSamplerState(&WrapSampler, mWrapSampler.GetAddressOf()))) {
            return false;
        }

        // 머티리얼이 없어도 보이도록 스프라이트는 가장자리로 갈수록 투명해지는 흰 원, 띠는 폭 방향으로만 투명해지는 흰 띠를 씁니다.
        const auto MakeTexture{[Device](bool Trail) -> std::unique_ptr<Asset::UTexture2D> {
            Core::TArray<Uint8> Pixels(static_cast<Index_t>(DefaultTextureSize) * DefaultTextureSize * 4);

            for (Uint32 Y{}; Y < DefaultTextureSize; ++Y) {
                for (Uint32 X{}; X < DefaultTextureSize; ++X) {
                    const float U{Trail ? 0.0f : (static_cast<float>(X) + 0.5f) / static_cast<float>(DefaultTextureSize) * 2.0f - 1.0f};
                    const float V{(static_cast<float>(Y) + 0.5f) / static_cast<float>(DefaultTextureSize) * 2.0f - 1.0f};
                    const float Falloff{std::clamp(1.0f - std::sqrt(U * U + V * V), 0.0f, 1.0f)};
                    const Index_t Offset{(static_cast<Index_t>(Y) * DefaultTextureSize + X) * 4};

                    Pixels[Offset] = 255;
                    Pixels[Offset + 1] = 255;
                    Pixels[Offset + 2] = 255;
                    Pixels[Offset + 3] = static_cast<Uint8>(std::lround(255.0f * Falloff * Falloff));
                }
            }

            auto Texture{CoreUObject::NewObject<Asset::UTexture2D>()};

            if (!Texture->SetPixels(DefaultTextureSize, DefaultTextureSize, Asset::ETextureFormat::RGBA8, std::move(Pixels)) || !Texture->CreateResources(Device)) {
                return nullptr;
            }

            return Texture;
        }};

        mDefaultTexture = MakeTexture(false);
        mDefaultTrailTexture = MakeTexture(true);
        mNoiseTexture = CoreUObject::NewObject<Asset::UTexture2D>();

        // 노이즈 값은 색이 아니라 수치라 sRGB 변환 없이 읽습니다.
        if (!mNoiseTexture->SetPixels(NoiseTextureSize, NoiseTextureSize, Asset::ETextureFormat::RGBA8, MakeNoisePixels()) || !mNoiseTexture->SetSRGB(false) || !mNoiseTexture->CreateResources(Device)) {
            return false;
        }

        return mDefaultTexture != nullptr && mDefaultTrailTexture != nullptr;
    }

    bool Renderer::FParticleRenderer::CreateShaders(ID3D11Device* Device, std::span<const Uint8> VertexCode, std::span<const Uint8> PixelCode) {
        Microsoft::WRL::ComPtr<ID3D11VertexShader> Vertex{};
        Microsoft::WRL::ComPtr<ID3D11PixelShader> Pixel{};

        if (FAILED(Device->CreateVertexShader(VertexCode.data(), VertexCode.size(), nullptr, Vertex.GetAddressOf())) || FAILED(Device->CreatePixelShader(PixelCode.data(), PixelCode.size(), nullptr, Pixel.GetAddressOf()))) {
            return false;
        }

        mVertexShader = std::move(Vertex);
        mPixelShader = std::move(Pixel);

        return true;
    }

    bool Renderer::FParticleRenderer::HasShaders() const {
        return mVertexShader != nullptr && mPixelShader != nullptr;
    }

    bool Renderer::FParticleRenderer::CreateTrailShaders(ID3D11Device* Device, std::span<const Uint8> VertexCode, std::span<const Uint8> PixelCode) {
        Microsoft::WRL::ComPtr<ID3D11VertexShader> Vertex{};
        Microsoft::WRL::ComPtr<ID3D11PixelShader> Pixel{};

        if (FAILED(Device->CreateVertexShader(VertexCode.data(), VertexCode.size(), nullptr, Vertex.GetAddressOf())) || FAILED(Device->CreatePixelShader(PixelCode.data(), PixelCode.size(), nullptr, Pixel.GetAddressOf()))) {
            return false;
        }

        mTrailVertexShader = std::move(Vertex);
        mTrailPixelShader = std::move(Pixel);

        return true;
    }

    bool Renderer::FParticleRenderer::DrawTrail(ID3D11DeviceContext* Context, const Engine::FParticleTrailBatch& Batch, const Engine::FSceneView& View) {
        if (mTrailVertexShader == nullptr || mTrailPixelShader == nullptr || Batch.mStripEnds.empty()) {
            return false;
        }

        // 띠 단위로 정렬합니다. 반투명이라 먼 띠부터 쌓습니다.
        const bool Sorted{Batch.mSortMode == Engine::EParticleSortMode::ViewProjDepth || Batch.mSortMode == Engine::EParticleSortMode::DistanceToView};

        mSortKeys.resize(Batch.mStripEnds.size());

        for (Index_t Strip{}; Strip < Batch.mStripEnds.size(); ++Strip) {
            const Uint32 Begin{Strip > 0 ? Batch.mStripEnds[Strip - 1] : 0u};
            float Key{};

            if (Sorted && Begin < Batch.mPoints.size()) {
                const FVector Delta{Batch.mPoints[Begin].mPosition - View.mLocation};

                Key = Batch.mSortMode == Engine::EParticleSortMode::ViewProjDepth ? Delta.Dot(View.mForward) : Delta.LengthSquared();
            }

            mSortKeys[Strip] = {Key, static_cast<Uint32>(Strip)};
        }

        if (Sorted) {
            std::ranges::stable_sort(mSortKeys, [](const auto& A, const auto& B) {
                return A.first > B.first;
            });
        }

        mTrailScratch.clear();

        for (const auto& Entry : mSortKeys) {
            const Uint32 Strip{Entry.second};
            const Uint32 Begin{Strip > 0 ? Batch.mStripEnds[Strip - 1] : 0u};
            const Uint32 End{Batch.mStripEnds[Strip]};

            if (End > Begin + 1 && End <= Batch.mPoints.size()) {
                AppendStrip(std::span<const Engine::FParticleTrailPoint>{Batch.mPoints.data() + Begin, End - Begin}, std::max<Uint32>(Batch.mSheets, 1), View);
            }
        }

        if (mTrailScratch.empty() || !BindCommon(Context, Batch.mMaterial.Get(), View, {1.0f, 1.0f, 1.0f, 1.0f}, Batch.mEffect, true)) {
            return false;
        }

        Core::FString Error{};

        if (!mTrailVertices.Upload(Context, std::span<const FTrailVertex>{mTrailScratch}, Error)) {
            return false;
        }

        Context->VSSetShader(mTrailVertexShader.Get(), nullptr, 0);
        Context->PSSetShader(mTrailPixelShader.Get(), nullptr, 0);
        mTrailVertices.Bind(Context, RenderCore::EShaderStage::Vertex, 1);
        Context->Draw(static_cast<UINT>(mTrailScratch.size()), 0);
        Renderer::RendererStats::Triangles.Add(static_cast<double>(mTrailScratch.size() / 3));

        UnbindTextures(Context);
        RenderCore::TStructuredBuffer<FTrailVertex, RenderCore::EBufferUpdate::Dynamic>::Unbind(Context, RenderCore::EShaderStage::Vertex, 1);

        return true;
    }

    bool Renderer::FParticleRenderer::Draw(ID3D11DeviceContext* Context, const Engine::FParticleSpriteBatch& Batch, const Engine::FSceneView& View) {
        if (!HasShaders() || Batch.mInstances.empty()) {
            return false;
        }

        const float Horizontal{static_cast<float>(std::max<Uint32>(Batch.mSubImagesHorizontal, 1))};
        const float Vertical{static_cast<float>(std::max<Uint32>(Batch.mSubImagesVertical, 1))};

        if (!BindCommon(Context, Batch.mMaterial.Get(), View, {Horizontal, Vertical, 1.0f / Horizontal, 1.0f / Vertical}, Batch.mEffect, false)) {
            return false;
        }

        // 정렬하지 않는 묶음은 렌더 데이터를 그대로 올려 복사를 한 번 줄입니다.
        std::span<const Engine::FParticleSpriteInstance> Instances{Batch.mInstances};

        if (Batch.mSortMode != Engine::EParticleSortMode::None) {
            SortInstances(Batch, View);
            Instances = mScratch;
        }

        Core::FString Error{};

        if (!mInstances.Upload(Context, Instances, Error)) {
            return false;
        }

        Context->VSSetShader(mVertexShader.Get(), nullptr, 0);
        Context->PSSetShader(mPixelShader.Get(), nullptr, 0);
        mInstances.Bind(Context, RenderCore::EShaderStage::Vertex, 1);
        Context->DrawInstanced(6, static_cast<UINT>(Instances.size()), 0, 0);
        Renderer::RendererStats::Triangles.Add(2.0 * static_cast<double>(Instances.size()));

        UnbindTextures(Context);
        RenderCore::TStructuredBuffer<Engine::FParticleSpriteInstance, RenderCore::EBufferUpdate::Dynamic>::Unbind(Context, RenderCore::EShaderStage::Vertex, 1);

        return true;
    }

    std::size_t Renderer::FParticleRenderer::GetResourceBytes() const {
        return sizeof(FConstants) + mInstances.GetResourceBytes() + mTrailVertices.GetResourceBytes() + (mDefaultTexture != nullptr ? mDefaultTexture->GetResourceBytes() : 0) + (mDefaultTrailTexture != nullptr ? mDefaultTrailTexture->GetResourceBytes() : 0) + (mNoiseTexture != nullptr ? mNoiseTexture->GetResourceBytes() : 0);
    }

    bool Renderer::FParticleRenderer::BindCommon(ID3D11DeviceContext* Context, Asset::UMaterial* Material, const Engine::FSceneView& View, const FVector4& SubImageSize, const Engine::FParticleUVEffect& Effect, bool Trail) {
        Microsoft::WRL::ComPtr<ID3D11Device> Device{};

        Context->GetDevice(Device.GetAddressOf());

        Asset::UTexture2D* Texture{Trail ? mDefaultTrailTexture.get() : mDefaultTexture.get()};
        FConstants Constants{};

        if (Material != nullptr && Material->CreateResources(Device.Get(), Context)) {
            Constants.mTint = Material->GetBaseColor();

            if (Material->GetBaseColorTexture() != nullptr) {
                Texture = Material->GetBaseColorTexture();
            }
        }

        if (Texture == nullptr || (!Texture->HasResources() && !Texture->CreateResources(Device.Get()))) {
            return false;
        }

        Constants.mViewProjection = View.mViewProjection;
        Constants.mCameraRight = {View.mView(0, 0), View.mView(1, 0), View.mView(2, 0), 0.0f};
        Constants.mCameraUp = {View.mView(0, 1), View.mView(1, 1), View.mView(2, 1), 0.0f};
        Constants.mSubImageSize = SubImageSize;

        Asset::UTexture2D* Noise{};

        if (Effect.mEnabled) {
            Noise = mNoiseTexture.get();

            if (Asset::UMaterial* Custom{Effect.mNoiseMaterial.Get()}; Custom != nullptr && Custom->CreateResources(Device.Get(), Context)) {
                Asset::UTexture2D* CustomTexture{Custom->GetBaseColorTexture()};

                if (CustomTexture != nullptr && (CustomTexture->HasResources() || CustomTexture->CreateResources(Device.Get()))) {
                    Noise = CustomTexture;
                }
            }

            Constants.mTextureTransform = {Effect.mTiling.x, Effect.mTiling.y, Effect.mOffset.x, Effect.mOffset.y};
            Constants.mNoiseTransform = {Effect.mNoiseTiling.x, Effect.mNoiseTiling.y, Effect.mNoiseOffset.x, Effect.mNoiseOffset.y};
            Constants.mNoiseEffect = {Effect.mDistortion, Effect.mBrightness, Effect.mErosion, Effect.mSoftness};
            Constants.mNoiseFlags = {1.0f, Effect.mWrapTexture ? 1.0f : 0.0f, Effect.mDissolveWithAlpha ? 1.0f : 0.0f, Effect.mRandomOffset ? 1.0f : 0.0f};
        }

        mConstants.Update(Context, Constants);

        ID3D11ShaderResourceView* Resource{Texture->GetShaderResourceView()};
        ID3D11SamplerState* Sampler{Trail ? mTrailSampler.Get() : mSampler.Get()};

        Context->IASetInputLayout(nullptr);
        Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        mConstants.Bind(Context, RenderCore::EShaderStage::Vertex | RenderCore::EShaderStage::Pixel, 0);
        Context->PSSetShaderResources(0, 1, &Resource);
        Context->PSSetSamplers(0, 1, &Sampler);

        if (Noise != nullptr) {
            ID3D11ShaderResourceView* NoiseResource{Noise->GetShaderResourceView()};
            ID3D11SamplerState* Wrap{mWrapSampler.Get()};

            Context->PSSetShaderResources(NoiseTextureSlot, 1, &NoiseResource);
            Context->PSSetSamplers(WrapSamplerSlot, 1, &Wrap);
        }

        return true;
    }

    void Renderer::FParticleRenderer::UnbindTextures(ID3D11DeviceContext* Context) {
        ID3D11ShaderResourceView* Empty{};

        Context->PSSetShaderResources(0, 1, &Empty);
        Context->PSSetShaderResources(NoiseTextureSlot, 1, &Empty);
    }

    void Renderer::FParticleRenderer::AppendStrip(std::span<const Engine::FParticleTrailPoint> Points, Uint32 Sheets, const Engine::FSceneView& View) {
        const Index_t Count{Points.size()};
        const FVector CameraUp{View.mView(0, 1), View.mView(1, 1), View.mView(2, 1)};

        const auto MakeVertex{[](const FVector& Position, const Engine::FParticleTrailPoint& Point, float V) {
            FTrailVertex Vertex{};

            Vertex.mPosition[0] = Position.x;
            Vertex.mPosition[1] = Position.y;
            Vertex.mPosition[2] = Position.z;
            Vertex.mU = Point.mU;
            Vertex.mV = V;
            Vertex.mColor[0] = Point.mColor.x;
            Vertex.mColor[1] = Point.mColor.y;
            Vertex.mColor[2] = Point.mColor.z;
            Vertex.mColor[3] = Point.mColor.w;

            return Vertex;
        }};

        Core::TArray<FTrailVertex> Bottom(Count);
        Core::TArray<FTrailVertex> Top(Count);

        for (Uint32 Sheet{}; Sheet < Sheets; ++Sheet) {
            // 판은 180° 돌리면 같은 모양이라 π를 판 수로 나눕니다.
            const float Angle{std::numbers::pi_v<float> / static_cast<float>(Sheets) * static_cast<float>(Sheet)};
            const float Cosine{std::cos(Angle)};
            const float Sine{std::sin(Angle)};

            for (Index_t Index{}; Index < Count; ++Index) {
                const Engine::FParticleTrailPoint& Point{Points[Index]};
                // 휘어진 경로는 점마다 진행 방향이 달라 앞뒤 점으로 접선을 구합니다.
                FVector Tangent{Points[std::min(Index + 1, Count - 1)].mPosition - Points[Index > 0 ? Index - 1 : 0].mPosition};

                Tangent = Tangent.Length() < 0.0001f ? FVector{1.0f, 0.0f, 0.0f} : Tangent.Normalized();

                // 접선과 시선 둘 다에 수직이면 판이 카메라를 향합니다.
                FVector Right{Tangent.Cross(Point.mPosition - View.mLocation)};

                Right = Right.Length() < 0.0001f ? CameraUp : Right.Normalized();

                const FVector Up{Tangent.Cross(Right)};
                const FVector Offset{(Right * Cosine + Up * Sine) * (Point.mHalfWidth * ComputePinch(Points, Index))};

                Bottom[Index] = MakeVertex(Point.mPosition - Offset, Point, 1.0f);
                Top[Index] = MakeVertex(Point.mPosition + Offset, Point, 0.0f);
            }

            for (Index_t Index{}; Index + 1 < Count; ++Index) {
                mTrailScratch.push_back(Bottom[Index]);
                mTrailScratch.push_back(Top[Index]);
                mTrailScratch.push_back(Bottom[Index + 1]);
                mTrailScratch.push_back(Bottom[Index + 1]);
                mTrailScratch.push_back(Top[Index]);
                mTrailScratch.push_back(Top[Index + 1]);
            }
        }
    }

    void Renderer::FParticleRenderer::SortInstances(const Engine::FParticleSpriteBatch& Batch, const Engine::FSceneView& View) {
        const Engine::EParticleSortMode Mode{Batch.mSortMode};

        mSortKeys.resize(Batch.mInstances.size());

        for (Index_t Index{}; Index < Batch.mInstances.size(); ++Index) {
            const Engine::FParticleSpriteInstance& Instance{Batch.mInstances[Index]};
            const FVector Delta{FVector{Instance.mPosition[0], Instance.mPosition[1], Instance.mPosition[2]} - View.mLocation};
            float Key{};

            switch (Mode) {
            case Engine::EParticleSortMode::ViewProjDepth:
                Key = Delta.Dot(View.mForward);
                break;
            case Engine::EParticleSortMode::DistanceToView:
                Key = Delta.LengthSquared();
                break;
            default:
                Key = static_cast<float>(Instance.mCounter);
                break;
            }

            mSortKeys[Index] = {Key, static_cast<Uint32>(Index)};
        }

        // 거리와 깊이는 먼 것부터 그려야 알파 합성이 맞습니다. 나이순은 순번으로 정합니다.
        const bool ByDistance{Mode == Engine::EParticleSortMode::ViewProjDepth || Mode == Engine::EParticleSortMode::DistanceToView};

        mScratch.resize(mSortKeys.size());

        if (ByDistance && mSortKeys.size() >= RadixSortThreshold) {
            RadixSortFarFirst();

            for (Index_t Index{}; Index < mRadixItems.size(); ++Index) {
                mScratch[Index] = Batch.mInstances[mRadixItems[Index].second];
            }

            return;
        }

        if (Mode == Engine::EParticleSortMode::AgeOldestFirst) {
            std::ranges::sort(mSortKeys, [](const auto& A, const auto& B) {
                return A.first < B.first;
            });
        } else {
            std::ranges::sort(mSortKeys, [](const auto& A, const auto& B) {
                return A.first > B.first;
            });
        }

        for (Index_t Index{}; Index < mSortKeys.size(); ++Index) {
            mScratch[Index] = Batch.mInstances[mSortKeys[Index].second];
        }
    }

    void Renderer::FParticleRenderer::RadixSortFarFirst() {
        float Minimum{mSortKeys.front().first};
        float Maximum{Minimum};

        for (const auto& Entry : mSortKeys) {
            Minimum = std::min(Minimum, Entry.first);
            Maximum = std::max(Maximum, Entry.first);
        }

        const float Scale{Maximum > Minimum ? MaximumSortKey / (Maximum - Minimum) : 0.0f};

        mRadixItems.resize(mSortKeys.size());
        mRadixScratch.resize(mSortKeys.size());

        for (Index_t Index{}; Index < mSortKeys.size(); ++Index) {
            // 먼 파티클이 작은 키를 갖게 뒤집습니다. 유한하지 않은 값은 비교에서 걸러져 0이 됩니다.
            const float Scaled{(Maximum - mSortKeys[Index].first) * Scale};
            const Uint32 Key{Scaled > 0.0f ? static_cast<Uint32>(std::min(Scaled, MaximumSortKey)) : 0u};

            mRadixItems[Index] = {Key, mSortKeys[Index].second};
        }

        for (Uint32 Shift{}; Shift < 16; Shift += 8) {
            Uint32 Offsets[256]{};

            for (const auto& Item : mRadixItems) {
                ++Offsets[(Item.first >> Shift) & 0xFFu];
            }

            Uint32 Total{};

            for (Uint32& Offset : Offsets) {
                const Uint32 Count{Offset};

                Offset = Total;
                Total += Count;
            }

            for (const auto& Item : mRadixItems) {
                mRadixScratch[Offsets[(Item.first >> Shift) & 0xFFu]++] = Item;
            }

            mRadixItems.swap(mRadixScratch);
        }
    }

}
