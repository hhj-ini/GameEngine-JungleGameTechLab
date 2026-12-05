/**
 * @file FBloomSettings.h
 * @brief 콘솔에서 조절하는 블룸 옵션을 정의합니다.
 * @ingroup RenderCore
 */

#pragma once

namespace RenderCore {

    /**
     * @brief 장면 컬러의 HDR 밝기를 퍼뜨리는 블룸 옵션입니다.
     * @ingroup RenderCore
     */
    struct FBloomSettings {
    public:
        /**
         * @brief 장면에 더하는 블룸의 세기입니다. 0이면 블룸 패스를 실행하지 않습니다.
         */
        float mIntensity{1.0f};

        /**
         * @brief RGB 중 가장 큰 선형 값이 이보다 큰 만큼만 퍼집니다. 1이면 화면 범위를 넘는 빛만 번집니다.
         */
        float mThreshold{1.0f};
    };

}
