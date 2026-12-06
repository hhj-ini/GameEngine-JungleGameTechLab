#pragma once

#include "Core/Math/FMatrix.h"
#include "Core/Math/FVector2.h"

#include <filesystem>
#include <memory>
#include <string_view>

namespace TowerDefense {

    /** 소리 종류. 겹침·거리 규칙은 엔진 FSoundPlayer의 종류 표(GetKindRule)를 따른다. */
    enum class ETDSoundKind {
        UI,      ///< 메뉴·명령 신호. 새 신호가 이전 신호를 끊는다.
        Combat,  ///< 타격·발사. 화면 중앙에서 멀수록 작게(40m 밖 생략), 같은 소리는 50ms 안에 다시 나지 않는다. 엔진 Combat.
        Warning, ///< 공격 예고. 멀어도 최소 40%로 들린다. 엔진 Warning.
        Voice,   ///< 전장 대사. 이미 다른 대사·응답이 들리면 생략한다. 엔진 Voice.
        SelectionVoice, ///< 직접 클릭한 유닛의 응답. 이전 대사를 끊고 재생한다. 엔진 Reply.
        Death,   ///< 죽는 소리. 전투보다 우선순위가 높아 전투 소리에 묻히지 않는다. 엔진 Death.
    };

    /**
     * Content/Audio 아래의 16비트 PCM WAV 이름을 한 판에 한 번 모아 두고, 이벤트 이름으로 골라 엔진 FSoundPlayer로 재생한다.
     * 고르기(변형·음높이 흔들기·반복 간격)는 뱅크가, 겹침 규칙(상한·우선순위·거리)은 엔진이 맡는다.
     *
     * 파일 이름에서 확장자와 `_01` 같은 두 자리 번호 꼬리를 뗀 것이 이벤트 이름이다.
     * `Trainee_KeyHit_01.wav`, `Trainee_KeyHit_02.wav`는 모두 `Trainee_KeyHit`으로 묶이고,
     * 재생할 때 직전과 다른 변형 하나를 고른다. 하위 폴더도 읽는다.
     */
    class FTDSoundBank {
    public:
        explicit FTDSoundBank(const std::filesystem::path& Directory);
        ~FTDSoundBank();
        FTDSoundBank(const FTDSoundBank&) = delete;
        FTDSoundBank& operator=(const FTDSoundBank&) = delete;

        /** 거리 배율에 쓸 카메라(화면 중앙 광선을 여기서 구한다). HUD가 그릴 때마다 갱신한다. */
        void SetView(const FMatrix& ViewProjection, const FVector2& Size);

        /**
         * @param Event    이벤트 이름 또는 Content 기준 WAV 경로. 경로는 파일 이름으로 이벤트를 찾는다.
         * @param Volume   효과음 설정값(0~100).
         * @param Location 전장 위치. 없으면 거리로 줄이지 않는다.
         * @param Cooldown 같은 이벤트를 다시 재생하기까지 기다릴 초. 대사의 반복을 막을 때 쓴다.
         * @param Pitch    재생 속도 배율. 1이 아닌 값을 주면 타격음의 ±5% 피치 흔들기를 하지 않는다.
         */
        void Play(std::wstring_view Event, int Volume, ETDSoundKind Kind, const FVector* Location = nullptr, float Cooldown = 0.f, float Pitch = 1.f);

    private:
        struct FImpl;
        std::unique_ptr<FImpl> mImpl;
    };
}
