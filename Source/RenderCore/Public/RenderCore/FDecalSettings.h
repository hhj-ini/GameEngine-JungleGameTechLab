/**
 * @file FDecalSettings.h
 * @brief 콘솔에서 조절하는 데칼 렌더링 옵션을 정의합니다.
 * @ingroup RenderCore
 */

#pragma once

#include "Core/Types.h"

namespace RenderCore {

    /**
     * @brief 콘솔에서 조절하는 데칼 렌더링 옵션입니다. 각 값은 0이면 해당 제한을 끕니다.
     * @ingroup RenderCore
     */
    struct FDecalSettings {
    public:
        /**
         * @brief 화면에서 차지하는 지름(픽셀)이 이보다 작은 데칼은 그리지 않습니다.
         */
        Uint32 mMinScreenPixels{4};

        /**
         * @brief 카메라에서 이 거리(m)보다 먼 데칼은 그리지 않습니다.
         */
        Uint32 mMaxDistance{250};

        /**
         * @brief 한 뷰에 그리는 데칼 수의 상한입니다. 넘으면 화면에서 큰 것부터 남깁니다.
         */
        Uint32 mMaxCount{2048};

        /**
         * @brief 카메라에서 이 거리(m)에 가까워지면 데칼 노멀을 약하게 하고, 넘으면 끕니다.
         */
        Uint32 mNormalDistance{80};
    };

}
