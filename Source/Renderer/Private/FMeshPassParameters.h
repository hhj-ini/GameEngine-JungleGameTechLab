/**
 * @file FMeshPassParameters.h
 * @brief 메시 패스를 한 번 그릴 때마다 달라지는 출력 타깃과 뷰 투영을 정의합니다.
 * @ingroup Renderer
 */

#pragma once

#include "Core/ReflectionMacros.h"
#include "Core/Math/FBox.h"
#include "Core/Math/FMatrix.h"
#include "Core/Math/FVector4.h"
#include "Core/Types.h"
#include "FPassTarget.h"

#include <span>

namespace Renderer {

    struct FLandscapeViewLods;
    struct FMeshDrawCommand;

    struct FDirectionalShadowCull {
    public:
        bool Intersects(const FBox& Bounds, bool CastFarShadow) const;

        /**
         * @brief 캐스터를 광원 방향으로 옮겼을 때 캐스케이드 절두체 안의 수신 영역에 닿을 수 있는지 검사합니다.
         * @details 절두체는 바닥 아래의 빈 공간까지 뻗으므로, 화면에 보이는 수신 물체가 있는 범위로 제한해야 먼 캐스터가 걸러집니다.
         * 실제로 닿는 캐스터를 버리지 않는 보수적 판정입니다.
         * @param[in] Center mOrigin 기준 캐스터 경계의 중심입니다.
         * @param[in] Extent 필터 여유를 더한 캐스터 경계의 반 크기입니다.
         * @return 닿을 수 있으면 true입니다.
         */
        bool CanReachReceivers(const FVector& Center, const FVector& Extent) const;

    public:
        Core::TStaticArray<FVector4, 19> mPlanes{};
        Index_t mPlaneCount{};
        FVector mOrigin{};
        float mMinimumScreenRadiusSquared{};
        bool mFarCascade{};

        /**
         * @brief mOrigin 기준 캐스케이드 절두체의 여섯 면이며 법선이 안쪽을 향합니다.
         */
        Core::TStaticArray<FVector4, 6> mViewPlanes{};

        /**
         * @brief 광원이 비추는 월드 방향입니다.
         */
        FVector mDirection{};

        /**
         * @brief mOrigin 기준으로 화면에 보이는 그림자 수신 물체를 모두 감싸는 상자입니다.
         */
        FBox mReceivers{};

        /**
         * @brief 그림자 필터가 이웃 텍셀을 읽는 폭만큼 캐스터를 넓히는 거리입니다.
         */
        float mFilterMargin{};

        /**
         * @brief mReceivers가 유효한지 여부이며 false면 절두체만으로 판정합니다.
         */
        bool mHasReceivers{};
    };

    /**
     * @brief 메시 패스를 한 번 그릴 때마다 달라지는 출력 타깃과 뷰 투영 묶음입니다.
     */
    struct FMeshPassParameters {
    public:

        /**
         * @brief 패스 결과를 기록할 출력 타깃입니다.
         */
        Renderer::FPassTarget mTarget{};

        /**
         * @brief 호출자가 소유하는 출력 컬러 렌더 타깃 뷰 목록입니다.
         */
        std::span<ID3D11RenderTargetView* const> mColorAttachments{};

        /**
         * @brief 정점 변환과 프러스텀 컬링에 함께 사용하는 월드→클립 행렬입니다.
         */
        FMatrix mViewProjection{};

        /**
         * @brief 패스에 사용하는 래스터라이저 상태입니다.
         */
        ID3D11RasterizerState* mRasterizer{};

        const FDirectionalShadowCull* mDirectionalShadowCull{};

        // BeginRenderingViewFamily()가 소유하는 테이블을 패스들이 공유합니다.
        const FLandscapeViewLods* mLandscapeLods{};

        // 디버그 표시가 켜진 뷰의 불투명 지형 드로를 수집합니다.
        Core::TArray<FMeshDrawCommand>* mLandscapeDebugCommands{};
    };

}
