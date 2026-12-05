/**
 * @file FDecalPass.cpp
 * @brief 깊이로 복원한 표면에 데칼을 투영하고 GBuffer의 색상·노멀을 갱신합니다.
 * @ingroup Renderer
 */

#include "Core/Types.h"
#include "FDecalPass.h"

#include "Core/Math/FBox.h"
#include "Core/Stats.h"
#include "Engine/FDecalSceneProxy.h"
#include "Engine/FSceneViewFamily.h"
#include "FMeshPass.h"
#include "RenderTarget.h"

#include <algorithm>
#include <bit>
#include <cmath>

namespace Renderer {

    bool Renderer::FDecalPass::Initialize(ID3D11Device* Device, const D3D11_BLEND_DESC& ColorBlend) {
        // 상자의 뒷면이 표면보다 뒤(같음 포함)인 픽셀만 셰이더를 돌립니다.
        D3D11_DEPTH_STENCIL_DESC Test{};
        Test.DepthEnable = true;
        Test.DepthFunc = D3D11_COMPARISON_GREATER_EQUAL;
        Test.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        Test.StencilEnable = true;
        Test.StencilReadMask = Renderer::GBuffer::ReceivesDecals;
        Test.FrontFace = {D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_COMPARISON_EQUAL};
        Test.BackFace = Test.FrontFace;

        // 뒷면만 그리므로 카메라가 상자 안에 있어도 동작합니다. 원평면 너머의 뒷면이 잘리지 않게 깊이 클리핑을 끕니다.
        D3D11_RASTERIZER_DESC Rasterizer{};
        Rasterizer.FillMode = D3D11_FILL_SOLID;
        Rasterizer.CullMode = D3D11_CULL_FRONT;
        Rasterizer.DepthClipEnable = false;
        D3D11_RASTERIZER_DESC Mirrored{Rasterizer};
        Mirrored.CullMode = D3D11_CULL_BACK;

        D3D11_SAMPLER_DESC Sampler{};
        Sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        Sampler.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
        Sampler.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        Sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        Sampler.MaxLOD = D3D11_FLOAT32_MAX;

        D3D11_BLEND_DESC Blend{ColorBlend};
        Blend.IndependentBlendEnable = true;
        Blend.RenderTarget[1] = Blend.RenderTarget[0];
        Blend.RenderTarget[1].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE;

        Core::FString Error{};

        return mConstants.Create(Device, Error) && SUCCEEDED(Device->CreateDepthStencilState(&Test, mTestReceiver.GetAddressOf())) && SUCCEEDED(Device->CreateRasterizerState(&Rasterizer, mRasterizer.GetAddressOf())) && SUCCEEDED(Device->CreateRasterizerState(&Mirrored, mMirroredRasterizer.GetAddressOf())) && SUCCEEDED(Device->CreateSamplerState(&Sampler, mSampler.GetAddressOf())) && SUCCEEDED(Device->CreateBlendState(&Blend, mBlend.GetAddressOf()));
    }

    bool Renderer::FDecalPass::CreateShaders(ID3D11Device* Device, std::span<const Uint8> VertexCode, std::span<const Uint8> PixelCode) {
        Microsoft::WRL::ComPtr<ID3D11VertexShader> Vertex{};
        Microsoft::WRL::ComPtr<ID3D11PixelShader> Pixel{};

        if (FAILED(Device->CreateVertexShader(VertexCode.data(), VertexCode.size(), nullptr, Vertex.GetAddressOf())) || FAILED(Device->CreatePixelShader(PixelCode.data(), PixelCode.size(), nullptr, Pixel.GetAddressOf()))) {
            return false;
        }

        mVertexShader = std::move(Vertex);
        mPixelShader = std::move(Pixel);

        return true;
    }

    void Renderer::FDecalPass::CollectVisible(ID3D11Device* Device, const Engine::FSceneViewFamily& Family, std::span<const Engine::FDecalSceneProxy> Decals, const RenderCore::FDecalSettings& Settings, Uint32 Height) {
        const Engine::FSceneView& View{Family.mView};
        const bool AllowColor{Family.mViewMode != Engine::EViewMode::WorldNormal};
        const bool AllowNormals{Family.mViewMode == Engine::EViewMode::Lit_Phong || Family.mViewMode == Engine::EViewMode::Lit_Lambert || Family.mViewMode == Engine::EViewMode::WorldNormal};
        const float PixelScale{std::abs(View.mProjection(1, 1)) * static_cast<float>(Height)};
        const FBox UnitBox{{-1.0f, -1.0f, -1.0f}, {1.0f, 1.0f, 1.0f}};

        mVisible.clear();

        for (const Engine::FDecalSceneProxy& Decal : Decals) {
            const FMatrix& World{Decal.mDecalToWorld};
            const FMatrix DecalToClip{World * View.mViewProjection};

            if (!Renderer::FMeshPass::IsVisible(DecalToClip, UnitBox)) {
                continue;
            }

            const FVector AxisX{World(0, 0), World(0, 1), World(0, 2)};
            const FVector AxisY{World(1, 0), World(1, 1), World(1, 2)};
            const FVector AxisZ{World(2, 0), World(2, 1), World(2, 2)};
            const float Radius{std::sqrt(AxisX.LengthSquared() + AxisY.LengthSquared() + AxisZ.LengthSquared())};
            const float Distance{std::sqrt((FVector{World(3, 0), World(3, 1), World(3, 2)} - View.mLocation).LengthSquared())};
            const float Nearest{std::max(0.0f, Distance - Radius)};
            const float ScreenPixels{View.mOrthographic ? Radius * PixelScale : Radius * PixelScale / std::max(Distance, Radius)};

            if (ScreenPixels < static_cast<float>(Settings.mMinScreenPixels) || (Settings.mMaxDistance > 0 && !View.mOrthographic && Nearest > static_cast<float>(Settings.mMaxDistance))) {
                continue;
            }

            float NormalStrength{AllowNormals && Decal.mNormalMap != nullptr ? Decal.mNormalStrength : 0.0f};

            if (Settings.mNormalDistance > 0 && !View.mOrthographic) {
                // 경계에서 갑자기 사라지지 않도록 마지막 20% 구간에서 약해집니다.
                const float Limit{static_cast<float>(Settings.mNormalDistance)};
                NormalStrength *= std::clamp((Limit - Nearest) / (Limit * 0.2f), 0.0f, 1.0f);
            }

            Asset::UTexture2D* Color{Decal.mTexture};
            Asset::UTexture2D* Normal{AllowNormals ? static_cast<Asset::UTexture2D*>(Decal.mNormalMap) : nullptr};
            const bool DrawColor{AllowColor && Color != nullptr};

            if ((!DrawColor && NormalStrength <= 0.0f) || (Color != nullptr && !Color->HasResources() && !Color->CreateResources(Device))) {
                continue;
            }

            if (Normal != nullptr && !Normal->HasResources() && !Normal->CreateResources(Device)) {
                Normal = nullptr;
                NormalStrength = 0.0f;
            }

            FVisibleDecal Visible{};
            Visible.mInstance = {Decal.mWorldToDecal, DecalToClip, FVector4{Decal.mOpacity, NormalStrength, Color != nullptr ? 1.0f : 0.0f, DrawColor ? 1.0f : 0.0f}};
            Visible.mColor = Color;
            Visible.mNormal = Normal;
            Visible.mScreenPixels = ScreenPixels;
            Visible.mOrder = static_cast<Uint32>(mVisible.size());
            Visible.mMirrored = AxisX.Cross(AxisY).Dot(AxisZ) < 0.0f;
            mVisible.push_back(Visible);
        }

        if (Settings.mMaxCount > 0 && mVisible.size() > Settings.mMaxCount) {
            std::nth_element(mVisible.begin(), mVisible.begin() + Settings.mMaxCount, mVisible.end(), [](const FVisibleDecal& A, const FVisibleDecal& B) {
                return A.mScreenPixels > B.mScreenPixels;
            });
            mVisible.resize(Settings.mMaxCount);
            // 장면의 정렬 순서(겹치는 순서)를 되돌립니다.
            std::sort(mVisible.begin(), mVisible.end(), [](const FVisibleDecal& A, const FVisibleDecal& B) {
                return A.mOrder < B.mOrder;
            });
        }
    }

    void Renderer::FDecalPass::BuildBatches() {
        mBatches.clear();

        for (Uint32 Index{}; Index < mVisible.size(); ++Index) {
            FVisibleDecal& Visible{mVisible[Index]};
            Uint32 Slot{};
            FBatch* Batch{!mBatches.empty() && mBatches.back().mMirrored == Visible.mMirrored ? &mBatches.back() : nullptr};

            if (Batch != nullptr) {
                while (Slot < Batch->mSlots && (Batch->mColors[Slot] != Visible.mColor || Batch->mNormals[Slot] != Visible.mNormal)) {
                    ++Slot;
                }
            }

            if (Batch == nullptr || Slot == TextureSlotCount) {
                mBatches.push_back({});
                Batch = &mBatches.back();
                Batch->mFirst = Index;
                Batch->mMirrored = Visible.mMirrored;
                Slot = 0;
            }

            if (Slot == Batch->mSlots) {
                Batch->mColors[Slot] = Visible.mColor;
                Batch->mNormals[Slot] = Visible.mNormal;
                ++Batch->mSlots;
            }

            Visible.mInstance.mTextureSlot = {Slot, 0u, 0u, 0u};
            ++Batch->mCount;
        }
    }

    bool Renderer::FDecalPass::UploadInstances(ID3D11Device* Device, ID3D11DeviceContext* Context) {
        const Uint32 Count{static_cast<Uint32>(mVisible.size())};

        if (Count > mInstanceCapacity) {
            const Uint32 Capacity{std::bit_ceil(std::max(Count, 256u))};
            D3D11_BUFFER_DESC Description{};
            Description.ByteWidth = Capacity * static_cast<Uint32>(sizeof(FInstance));
            Description.Usage = D3D11_USAGE_DYNAMIC;
            Description.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            Description.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            Description.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
            Description.StructureByteStride = sizeof(FInstance);
            Microsoft::WRL::ComPtr<ID3D11Buffer> Buffer{};
            Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> View{};

            if (FAILED(Device->CreateBuffer(&Description, nullptr, Buffer.GetAddressOf())) || FAILED(Device->CreateShaderResourceView(Buffer.Get(), nullptr, View.GetAddressOf()))) {
                return false;
            }

            mInstanceBuffer = std::move(Buffer);
            mInstanceView = std::move(View);
            mInstanceCapacity = Capacity;
        }

        D3D11_MAPPED_SUBRESOURCE Mapped{};

        if (FAILED(Context->Map(mInstanceBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &Mapped))) {
            return false;
        }

        FInstance* Destination{static_cast<FInstance*>(Mapped.pData)};

        for (const FVisibleDecal& Visible : mVisible) {
            *Destination++ = Visible.mInstance;
        }

        Context->Unmap(mInstanceBuffer.Get(), 0);

        return true;
    }

    Uint32 Renderer::FDecalPass::Render(ID3D11Device* Device, ID3D11DeviceContext* Context, Renderer::FDXRenderTarget& Target, const Engine::FSceneViewFamily& Family, std::span<const Engine::FDecalSceneProxy> Decals, const RenderCore::FDecalSettings& Settings) {
        static Core::FStat DrawnStat{"render", "Decals drawn"};
        static Core::FStat CulledStat{"render", "Decals culled"};
        FConstants Constants{};

        if (!Family.mView.mViewProjection.TryInverse(Constants.mInverseViewProjection)) {
            return 0;
        }

        const Uint32 Width{Target.GetWidth()};
        const Uint32 Height{Target.GetHeight()};
        // t0~t10은 조명 데이터처럼 패스를 넘어 유지되는 바인딩이 있어 데칼 전용 슬롯을 씁니다.
        constexpr UINT InstanceSlot{14};
        constexpr UINT ReceiverSlot{12};
        constexpr UINT ColorSlot{20};
        Constants.mInverseScreenSize = {1.0f / static_cast<float>(Width), 1.0f / static_cast<float>(Height), 0.0f, 0.0f};

        CollectVisible(Device, Family, Decals, Settings, Height);
        DrawnStat.Add(static_cast<double>(mVisible.size()));
        CulledStat.Add(static_cast<double>(Decals.size() - mVisible.size()));

        BuildBatches();

        if (mVisible.empty() || !UploadInstances(Device, Context)) {
            return 0;
        }

        Asset::UTexture2D* SurfaceNormals{Target.GetGBuffer()[Renderer::GBuffer::NormalAttachment].get()};
        const Core::TStaticArray<ID3D11RenderTargetView*, 2> Outputs{Target.GetGBuffer().front()->GetRenderTargetView(), SurfaceNormals->GetRenderTargetView()};
        ID3D11ShaderResourceView* Depth{Target.GetSceneDepth()->GetShaderResourceView()};
        ID3D11SamplerState* Sampler{mSampler.Get()};

        // 노멀을 쓰는 데칼이 있으면 수신 표면의 원래 노멀을 한 번만 복사합니다.
        Asset::UTexture2D* ReceiverSource{};

        if (std::any_of(mVisible.begin(), mVisible.end(), [](const FVisibleDecal& Visible) { return Visible.mInstance.mParameters.y > 0.0f; })) {
            ReceiverSource = Target.GetDecalNormalSource(Device);

            if (ReceiverSource != nullptr) {
                Context->OMSetRenderTargets(0, nullptr, nullptr);
                Context->CopyResource(ReceiverSource->GetTexture(), SurfaceNormals->GetTexture());
            }
        }

        Context->OMSetRenderTargets(static_cast<UINT>(Outputs.size()), Outputs.data(), Target.GetReadOnlyDepthView());
        Context->OMSetDepthStencilState(mTestReceiver.Get(), Renderer::GBuffer::ReceivesDecals);
        Context->OMSetBlendState(mBlend.Get(), nullptr, 0xFFFFFFFFu);
        Context->IASetInputLayout(nullptr);
        Context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        Context->VSSetShader(mVertexShader.Get(), nullptr, 0);
        Context->PSSetShader(mPixelShader.Get(), nullptr, 0);
        Context->PSSetSamplers(0, 1, &Sampler);
        // 이후 패스가 기대하는 정점 단계 바인딩을 되돌릴 수 있게 보관합니다.
        Microsoft::WRL::ComPtr<ID3D11Buffer> PreviousVertexConstants{};
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> PreviousVertexResource{};
        Microsoft::WRL::ComPtr<ID3D11RasterizerState> PreviousRasterizer{};
        Context->VSGetConstantBuffers(0, 1, PreviousVertexConstants.GetAddressOf());
        Context->VSGetShaderResources(InstanceSlot, 1, PreviousVertexResource.GetAddressOf());
        Context->RSGetState(PreviousRasterizer.GetAddressOf());
        mConstants.Bind(Context, RenderCore::EShaderStage::Vertex | RenderCore::EShaderStage::Pixel, 0);
        Context->VSSetShaderResources(InstanceSlot, 1, mInstanceView.GetAddressOf());
        Context->PSSetShaderResources(InstanceSlot, 1, mInstanceView.GetAddressOf());
        Context->PSSetShaderResources(1, 1, &Depth);
        Core::TStaticArray<ID3D11ShaderResourceView*, TextureSlotCount * 2> PreviousTextures{};
        Context->PSGetShaderResources(ColorSlot, static_cast<UINT>(PreviousTextures.size()), PreviousTextures.data());

        if (ReceiverSource != nullptr) {
            const Core::TStaticArray<ID3D11ShaderResourceView*, 2> Receivers{ReceiverSource->GetShaderResourceView(), Target.GetStencilResource()};
            Context->PSSetShaderResources(ReceiverSlot, static_cast<UINT>(Receivers.size()), Receivers.data());
        }

        Uint32 DrawCalls{};

        for (const FBatch& Batch : mBatches) {
            Core::TStaticArray<ID3D11ShaderResourceView*, TextureSlotCount * 2> Textures{};

            for (Uint32 Slot{}; Slot < Batch.mSlots; ++Slot) {
                Textures[Slot] = Batch.mColors[Slot] != nullptr ? Batch.mColors[Slot]->GetShaderResourceView() : nullptr;
                Textures[TextureSlotCount + Slot] = ReceiverSource != nullptr && Batch.mNormals[Slot] != nullptr ? Batch.mNormals[Slot]->GetShaderResourceView() : nullptr;
            }

            Context->PSSetShaderResources(ColorSlot, static_cast<UINT>(Textures.size()), Textures.data());
            Context->RSSetState(Batch.mMirrored ? mMirroredRasterizer.Get() : mRasterizer.Get());
            Constants.mBatchStart = {Batch.mFirst, 0u, 0u, 0u};
            mConstants.Update(Context, Constants);
            Context->DrawInstanced(36, Batch.mCount, 0, 0);
            ++DrawCalls;
        }

        Context->PSSetShaderResources(ColorSlot, static_cast<UINT>(PreviousTextures.size()), PreviousTextures.data());

        for (ID3D11ShaderResourceView* Previous : PreviousTextures) {
            if (Previous != nullptr) {
                Previous->Release();
            }
        }

        const Core::TStaticArray<ID3D11ShaderResourceView*, 4> Empty{};
        Context->PSSetShaderResources(1, 1, Empty.data());
        Context->PSSetShaderResources(ReceiverSlot, 3, Empty.data());
        Context->VSSetShaderResources(InstanceSlot, 1, PreviousVertexResource.GetAddressOf());
        Context->VSSetConstantBuffers(0, 1, PreviousVertexConstants.GetAddressOf());
        Context->RSSetState(PreviousRasterizer.Get());
        Context->OMSetRenderTargets(0, nullptr, nullptr);

        return DrawCalls;
    }

}
