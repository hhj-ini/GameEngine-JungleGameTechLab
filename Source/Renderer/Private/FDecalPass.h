/**
 * @file FDecalPass.h
 * @brief 깊이로 복원한 표면에 데칼을 투영하고 GBuffer의 색상·노멀을 갱신합니다.
 * @ingroup Renderer
 */

#pragma once

#include "Core/Math/FMatrix.h"
#include "Core/Math/FVector4.h"
#include "RenderCore/FDecalSettings.h"
#include "RenderCore/TConstantBuffer.h"
#include "Core/Types.h"

#include <d3d11.h>
#include <span>
#include <wrl/client.h>

namespace Asset {
    class UTexture2D;
}

namespace Engine {
    struct FDecalSceneProxy;
    struct FSceneViewFamily;
}

namespace Renderer {

    class FDXRenderTarget;

    /**
     * @brief 깊이로 복원한 표면에 데칼을 투영하고 GBuffer의 색상·노멀을 갱신합니다.
     * @ingroup Renderer
     */
    class FDecalPass {
    private:

        /**
         * @brief 깊이 복원에 사용하는 CPU·셰이더 공유 상수 배치입니다.
         * @ingroup Renderer
         */
        struct FConstants {
            FMatrix mInverseViewProjection{};

            /**
             * @brief XY가 화면 너비·높이의 역수입니다.
             */
            FVector4 mInverseScreenSize{};

            /**
             * @brief X가 이번 묶음의 첫 인스턴스 번호입니다.
             */
            Core::TStaticArray<Uint32, 4> mBatchStart{};
        };

        static_assert(sizeof(FConstants) == 96);

        /**
         * @brief 데칼 하나의 인스턴스 데이터이며 Decal.hlsl의 FDecalInstance와 배치가 같아야 합니다.
         * @ingroup Renderer
         */
        struct FInstance {
            FMatrix mWorldToDecal{};
            FMatrix mDecalToClip{};

            /**
             * @brief 불투명도, 노멀 강도, 색상 텍스처 존재, 색상 출력 순서입니다.
             */
            FVector4 mParameters{};

            /**
             * @brief X가 묶음 안의 텍스처 칸입니다.
             */
            Core::TStaticArray<Uint32, 4> mTextureSlot{};
        };

        static_assert(sizeof(FInstance) == 160);

        /**
         * @brief 한 번의 드로에 묶을 수 있는 색상·노멀 텍스처 쌍의 수이며 Decal.hlsl과 같아야 합니다.
         */
        static constexpr Uint32 TextureSlotCount{8};

        /**
         * @brief 한 번의 드로로 그리는 연속한 데칼 구간입니다.
         */
        struct FBatch {
            Core::TStaticArray<Asset::UTexture2D*, TextureSlotCount> mColors{};
            Core::TStaticArray<Asset::UTexture2D*, TextureSlotCount> mNormals{};
            Uint32 mSlots{};
            Uint32 mFirst{};
            Uint32 mCount{};
            bool mMirrored{};
        };

        /**
         * @brief 컬링을 통과해 이번 뷰에 그릴 데칼입니다.
         * @ingroup Renderer
         */
        struct FVisibleDecal {
            FInstance mInstance{};
            Asset::UTexture2D* mColor{};
            Asset::UTexture2D* mNormal{};
            float mScreenPixels{};
            Uint32 mOrder{};
            bool mMirrored{};
        };

    public:

        /**
         * @brief 데칼 투영의 상수 버퍼와 블렌드·샘플러·깊이 상태를 만듭니다.
         * @param Device 리소스를 생성할 D3D11 장치입니다.
         * @param ColorBlend 색상 출력에 사용할 블렌드 설정입니다.
         * @return 필요한 GPU 상태를 모두 생성했으면 true입니다.
         */
        bool Initialize(ID3D11Device* Device, const D3D11_BLEND_DESC& ColorBlend);

        /**
         * @brief 컴파일된 바이트코드에서 패스의 정점·픽셀 셰이더를 만듭니다.
         * @param Device 리소스를 생성할 D3D11 장치입니다.
         * @param VertexCode 컴파일된 정점 셰이더 바이트코드입니다.
         * @param PixelCode 컴파일된 픽셀 셰이더 바이트코드입니다.
         * @return 두 셰이더를 생성했으면 true입니다.
         */
        bool CreateShaders(ID3D11Device* Device, std::span<const Uint8> VertexCode, std::span<const Uint8> PixelCode);

        /**
         * @brief 데칼 수신 표면에 정렬된 데칼을 투영하여 GBuffer를 갱신합니다.
         * @param Device 리소스를 생성할 D3D11 장치입니다.
         * @param Context 드로·복사 명령을 제출할 D3D11 장치 컨텍스트입니다.
         * @param Target 복사하거나 그릴 렌더 타깃입니다.
         * @param Family 장면 뷰·조명·표시 모드를 제공하는 뷰 패밀리입니다.
         * @param Decals 장면에 등록된 데칼 프록시 목록입니다.
         * @param Settings 생략 기준과 개수 상한입니다.
         * @return 실제로 제출한 드로 호출 수입니다.
         */
        Uint32 Render(ID3D11Device* Device, ID3D11DeviceContext* Context, Renderer::FDXRenderTarget& Target, const Engine::FSceneViewFamily& Family, std::span<const Engine::FDecalSceneProxy> Decals, const RenderCore::FDecalSettings& Settings);

    private:

        /**
         * @brief 화면 밖·너무 작거나 먼 데칼을 걸러 mVisible을 그리는 순서로 채웁니다.
         */
        void CollectVisible(ID3D11Device* Device, const Engine::FSceneViewFamily& Family, std::span<const Engine::FDecalSceneProxy> Decals, const RenderCore::FDecalSettings& Settings, Uint32 Height);

        /**
         * @brief 그리는 순서를 유지한 채 mVisible을 묶음으로 나누고 각 데칼의 텍스처 칸을 정합니다.
         */
        void BuildBatches();

        /**
         * @brief mVisible의 인스턴스 데이터를 GPU 버퍼에 올립니다. 필요하면 버퍼를 키웁니다.
         */
        bool UploadInstances(ID3D11Device* Device, ID3D11DeviceContext* Context);

    private:

        /**
         * @brief 패스별 셰이더 상수를 전송하는 GPU 버퍼입니다.
         */
        RenderCore::TConstantBuffer<FConstants> mConstants{};

        /**
         * @brief 데칼 수신 표면만 통과시키는 깊이·스텐실 상태입니다.
         */
        Microsoft::WRL::ComPtr<ID3D11DepthStencilState> mTestReceiver{};

        /**
         * @brief 상자의 뒷면만 그리는 상태입니다. 좌우가 뒤집힌 데칼은 감김 방향이 반대라 따로 둡니다.
         */
        Microsoft::WRL::ComPtr<ID3D11RasterizerState> mRasterizer{};

        Microsoft::WRL::ComPtr<ID3D11RasterizerState> mMirroredRasterizer{};

        Microsoft::WRL::ComPtr<ID3D11Buffer> mInstanceBuffer{};

        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> mInstanceView{};

        Uint32 mInstanceCapacity{};

        /**
         * @brief 프레임마다 다시 채우는 작업 목록이며 할당을 재사용합니다.
         */
        Core::TArray<FVisibleDecal> mVisible{};

        Core::TArray<FBatch> mBatches{};

        /**
         * @brief 텍스처 샘플링 상태입니다.
         */
        Microsoft::WRL::ComPtr<ID3D11SamplerState> mSampler{};

        /**
         * @brief 데칼 색상 혼합에 사용하는 GPU 블렌드 상태입니다.
         */
        Microsoft::WRL::ComPtr<ID3D11BlendState> mBlend{};

        /**
         * @brief 패스의 정점 셰이더입니다.
         */
        Microsoft::WRL::ComPtr<ID3D11VertexShader> mVertexShader{};

        /**
         * @brief 패스의 픽셀 셰이더입니다.
         */
        Microsoft::WRL::ComPtr<ID3D11PixelShader> mPixelShader{};
    };

}
