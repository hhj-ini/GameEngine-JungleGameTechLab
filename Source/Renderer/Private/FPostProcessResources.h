/**
 * @file FPostProcessResources.h
 * @brief 높이 안개, 피사계 심도, FXAA와 깊이 시각화에 필요한 후처리 자원을 관리합니다.
 * @ingroup Renderer
 */

#pragma once

#include "Core/Types.h"
#include "Core/ReflectionMacros.h"
#include "RenderCore/TConstantBuffer.h"

#include <d3d11.h>
#include <wrl/client.h>
#include <span>

namespace Asset {
    class UTexture2D;
}

namespace RenderCore {
    struct FBloomSettings;
}

namespace Engine {
    struct FSceneViewFamily;
    struct FHeightFogSceneProxy;
    struct FFogOfWarSceneProxy;
}

namespace Renderer {

    struct FPostProcessConstants;

    class FDXRenderTarget;

    /**
     * @brief 전체 화면 삼각형으로 장면 후처리 패스를 실행합니다.
     */
    class FPostProcessResources {
    public:

        /**
         * @brief 기본 설정으로 FPostProcessResources 객체를 초기화합니다.
         */
        FPostProcessResources();

        /**
         * @brief 객체 수명을 끝내고 소유한 자원을 정리합니다.
         */
        ~FPostProcessResources();

    public:

        /**
         * @brief 상수 버퍼·선형 Clamp 샘플러·깊이 비활성 상태와 면 제거 없는 래스터라이저를 생성합니다.
         * @param[in] Device GPU 자원을 생성하거나 조회할 Direct3D 11 장치입니다.
         * @return 모든 GPU 자원을 생성하면 true이며 하나라도 생성에 실패하면 false입니다.
         */
        bool Initialize(ID3D11Device* Device);

        /**
         * @brief 정점·픽셀 바이트 코드로 후처리 셰이더를 생성하고 둘 다 성공한 경우에만 교체합니다.
         * @param[in] Device GPU 자원을 생성하거나 조회할 Direct3D 11 장치입니다.
         * @param[in] VertexCode 전체 화면 삼각형 정점 셰이더의 컴파일된 바이트 코드입니다.
         * @param[in] PixelCode 후처리 픽셀 셰이더의 컴파일된 바이트 코드입니다.
         * @return 두 셰이더를 생성하면 true이며 실패하면 기존 셰이더를 유지하고 false입니다.
         */
        bool CreateShaders(ID3D11Device* Device, std::span<const Uint8> VertexCode, std::span<const Uint8> PixelCode);

        /** @brief 세 DOF 픽셀 셰이더가 모두 준비되면 교체합니다. */
        bool CreateDepthOfFieldShaders(ID3D11Device* Device, std::span<const Uint8> SeparateCode, std::span<const Uint8> BlurCode, std::span<const Uint8> CompositeCode);

        /** @brief 블룸 축소·확대와 하이라이트 합성 픽셀 셰이더가 모두 준비되면 교체합니다. */
        bool CreateBloomShaders(ID3D11Device* Device, std::span<const Uint8> DownsampleCode, std::span<const Uint8> UpsampleCode, std::span<const Uint8> HighlightCode);

        /**
         * @brief 높이 안개와 DOF를 순서대로 합성하고, HDR 장면에 블룸을 더해 화면 범위로 옮긴 뒤 최종 복사·버퍼 시각화·FXAA를 실행합니다.
         * @param[in] Context GPU 명령을 기록하고 읽기·쓰기 상태를 설정할 Direct3D 11 컨텍스트입니다.
         * @param[in,out] Target 입력 컬러·깊이와 교대 컬러·최종 출력을 소유한 렌더 타깃입니다.
         * @param[in] Family 카메라·버퍼 모드·ShowFlag를 포함한 현재 뷰의 렌더 요청입니다.
         * @param[in] Fogs 순서대로 합성할 장면의 높이 안개 프록시 목록입니다.
         * @param[in] Bloom 블룸 세기와 문턱값입니다.
         * @param[in] FogOfWar 시야 마스크이며 없으면 nullptr입니다. 높이 안개 다음, DOF 앞에서 적용합니다.
         * @return 제출한 전체 화면 드로 수이며 역행렬을 구하지 못해 원본을 복사하면 0입니다.
         * @note 버퍼 시각화에는 안개와 FXAA를 적용하지 않습니다. 뷰포트 크기는 호출자가 미리 설정해야 합니다.
         */
        Uint32 Render(ID3D11DeviceContext* Context, Renderer::FDXRenderTarget& Target, const Engine::FSceneViewFamily& Family, std::span<const Engine::FHeightFogSceneProxy> Fogs, const RenderCore::FBloomSettings& Bloom, const Engine::FFogOfWarSceneProxy* FogOfWar = nullptr);

        /**
         * @brief 원본 텍스처를 목적 텍스처의 출력 영역에 샘플링하여 그립니다.
         * @param Context 드로·복사 명령을 제출할 D3D11 장치 컨텍스트입니다.
         * @param Source 복사하거나 읽을 원본 데이터입니다.
         * @param Destination 렌더 결과를 기록할 출력 텍스처입니다.
         */
        void RenderTexture(ID3D11DeviceContext* Context, const Asset::UTexture2D& Source, Asset::UTexture2D& Destination, ID3D11BlendState* Blend);

    private:
        /**
         * @brief 절반 해상도에서 전경과 배경을 분리 및 블러하고 전체 해상도에 합성합니다.
         * @param[in,out] Constants 레이어별 블러 패스마다 Settings.x를 바꿔 다시 올립니다.
         */
        bool RenderDepthOfField(ID3D11DeviceContext* Context, Renderer::FDXRenderTarget& Target, Renderer::FPostProcessConstants& Constants, const Asset::UTexture2D& Source, Asset::UTexture2D& Destination);

        /**
         * @brief HDR 입력에 블룸을 더하고 1을 넘는 밝기를 흰색 쪽으로 옮겨 0~1 선형 컬러를 만듭니다.
         * @details 블룸 문턱값이 1 이상이면 1 이하의 픽셀만 있는 장면은 값이 바뀌지 않습니다.
         * @param[in] Constants 패스마다 크기와 설정을 바꿔 올리는 상수 사본입니다.
         * @param[in] Bloom 블룸을 끄면 nullptr입니다.
         * @return 제출한 전체 화면 드로 수입니다.
         */
        Uint32 RenderHighlights(ID3D11DeviceContext* Context, Renderer::FDXRenderTarget& Target, Renderer::FPostProcessConstants Constants, const RenderCore::FBloomSettings* Bloom, const Asset::UTexture2D& Source, Asset::UTexture2D& Destination);

        /**
         * @brief 입력 컬러·깊이를 읽어 다른 컬러 타깃에 전체 화면 삼각형을 그리고 SRV·RTV 바인딩을 해제합니다.
         * @param[in] Context GPU 명령을 기록하고 읽기·쓰기 상태를 설정할 Direct3D 11 컨텍스트입니다.
         * @param[in] Source 샘플링할 입력 컬러 텍스처이며 Destination과 다른 자원이어야 합니다.
         * @param[in] Destination 후처리 결과를 기록할 컬러 텍스처이며 Source와 다른 자원이어야 합니다.
         * @param[in] Depth ShaderResourceView로 읽을 장면 깊이 텍스처입니다.
         */
        void Draw(ID3D11DeviceContext* Context, const Asset::UTexture2D* Source, Asset::UTexture2D* Destination, const Asset::UTexture2D* Depth);

        void Draw(ID3D11DeviceContext* Context, ID3D11PixelShader* PixelShader, std::span<ID3D11RenderTargetView* const> Outputs, std::span<ID3D11ShaderResourceView* const> Inputs, ID3D11BlendState* Blend = nullptr);

    private:

        /**
         * @brief 정점 버퍼 없이 정점 ID로 전체 화면 삼각형을 생성하는 셰이더입니다.
         */
        Microsoft::WRL::ComPtr<ID3D11VertexShader> mVertexShader{};

        /**
         * @brief 복사·안개·깊이 또는 DOF 가중치 시각화·FXAA를 수행하는 픽셀 셰이더입니다.
         */
        Microsoft::WRL::ComPtr<ID3D11PixelShader> mPixelShader{};

        Microsoft::WRL::ComPtr<ID3D11PixelShader> mSeparateDepthOfField{};
        Microsoft::WRL::ComPtr<ID3D11PixelShader> mBlurDepthOfField{};
        Microsoft::WRL::ComPtr<ID3D11PixelShader> mCompositeDepthOfField{};
        Microsoft::WRL::ComPtr<ID3D11PixelShader> mDownsampleBloom{};
        Microsoft::WRL::ComPtr<ID3D11PixelShader> mUpsampleBloom{};
        Microsoft::WRL::ComPtr<ID3D11PixelShader> mComposeHighlights{};

        /** @brief 작은 블룸 단계를 큰 단계에 더하는 블렌드 상태입니다. */
        Microsoft::WRL::ComPtr<ID3D11BlendState> mBloomBlend{};

        /**
         * @brief FPostProcessConstants를 픽셀 셰이더 b0에 전달하는 GPU 상수 버퍼입니다.
         */
        RenderCore::TConstantBuffer<Renderer::FPostProcessConstants> mConstants{};

        /**
         * @brief SceneColor를 선형 필터와 가장자리 고정 주소 모드로 읽는 샘플러입니다.
         */
        Microsoft::WRL::ComPtr<ID3D11SamplerState> mSampler{};

        /**
         * @brief 전체 화면 후처리에서 깊이 검사와 깊이 쓰기를 비활성화하는 상태입니다.
         */
        Microsoft::WRL::ComPtr<ID3D11DepthStencilState> mDepthDisabled{};

        /**
         * @brief 전체 화면 삼각형을 면 제거 없이 채우는 래스터라이저 상태입니다.
         */
        Microsoft::WRL::ComPtr<ID3D11RasterizerState> mRasterizer{};
    };

}
