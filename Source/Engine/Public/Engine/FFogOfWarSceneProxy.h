/**
 * @file FFogOfWarSceneProxy.h
 * @brief 게임이 렌더 장면에 넘기는 전장의 안개(시야) 마스크와 표현 설정입니다.
 * @ingroup Engine
 */

#pragma once

#include "Core/Math/FVector2.h"
#include "Core/Math/FVector4.h"

#include <memory>

namespace Asset {
    class UTexture2D;
}

namespace Engine {

    /**
     * @brief 월드 XY 평면에 깔린 시야 마스크 텍스처와, 이를 화면에 입히는 밝기 설정입니다.
     * @details 마스크의 R 채널은 0이 "한 번도 못 봄", 0.5가 "봤지만 지금은 안 보임", 1이 "지금 보임"입니다.
     *          후처리 패스가 픽셀마다 깊이로 월드 위치를 복원해 마스크를 읽고 장면 컬러를 어둡게 합니다.
     */
    struct FFogOfWarSceneProxy {
    public:
        /**
         * @brief 시야 마스크입니다. 게임이 픽셀을 바꿀 때마다 렌더러가 GPU 자원을 다시 만듭니다.
         */
        std::shared_ptr<Asset::UTexture2D> mMask{};

        /**
         * @brief 마스크 왼쪽 아래(최소 X, 최소 Y) 모서리의 월드 XY(m)입니다.
         */
        FVector2 mOrigin{};

        /**
         * @brief 마스크가 덮는 월드 XY 크기(m)입니다.
         */
        FVector2 mSize{1.0f, 1.0f};

        /**
         * @brief 한 번도 못 본 곳의 밝기 배율입니다. 0이면 완전히 검습니다.
         */
        float mUnexploredBrightness{0.0f};

        /**
         * @brief 봤지만 지금은 안 보이는 곳의 밝기 배율입니다.
         */
        float mExploredBrightness{0.45f};

        /**
         * @brief 봤지만 지금은 안 보이는 곳을 회색에 가깝게 만드는 정도입니다. 0은 원색, 1은 완전한 흑백입니다.
         */
        float mExploredDesaturation{0.5f};

        /**
         * @brief 봤지만 지금은 안 보이는 곳에 곱하는 색조입니다. RGB만 씁니다.
         */
        FVector4 mExploredTint{0.82f, 0.9f, 1.0f, 1.0f};
    };

}
