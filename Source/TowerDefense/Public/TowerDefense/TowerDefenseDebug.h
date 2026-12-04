/**
 * @file TowerDefenseDebug.h
 * @brief 게임 화면 디버그 표시(회피 선, 진형 선, 흐름장 화살표, 머리 위 상태 글자)를 빌드 설정에 따라 넣고 빼는 스위치입니다.
 * @ingroup TowerDefense
 * @details 언리얼 EngineDefines.h의 UE_ENABLE_DEBUG_DRAWING과 같은 역할입니다.
 *          언리얼: Shipping·Test 빌드에서는 디버그 그리기를 컴파일에서 뺍니다(에디터는 예외).
 *          우리: 빌드 설정이 Debug·Release 둘뿐이라 Debug(_DEBUG)에서만 켜고 Release에서는 뺍니다. (단순화: 에디터 Release 빌드도 빠집니다)
 */

#pragma once

#if defined(_DEBUG)
#define TD_ENABLE_DEBUG_DRAW 1
#else
#define TD_ENABLE_DEBUG_DRAW 0
#endif
