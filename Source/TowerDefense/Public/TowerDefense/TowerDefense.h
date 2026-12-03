/**
 * @file TowerDefense.h
 * @brief TowerDefense 게임 모듈의 진입 헤더입니다. 게임 코드는 엔진(Source/Engine)이 아니라 이 모듈에 둡니다.
 * @ingroup TowerDefense
 */

#pragma once

namespace TowerDefense {

    /**
     * @brief 모듈이 빌드와 링크에 연결됐는지 확인할 때 쓰는 모듈 이름을 반환합니다.
     * @return "TowerDefense" 문자열입니다.
     */
    const char* GetModuleName();

}
