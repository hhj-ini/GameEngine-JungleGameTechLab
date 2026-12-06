#pragma once

#include "Core/Math/FMatrix.h"
#include "Core/Math/FVector2.h"

#include <filesystem>
#include <memory>
#include <string_view>

namespace TowerDefense {

    /** 소리 종류마다 겹침과 화면 밖 처리 규칙이 다르다. */
    enum class ETDSoundKind {
        UI,      ///< 메뉴·명령 신호. 새 신호가 이전 신호를 끊는다.
        Combat,  ///< 타격·발사. 화면 밖이면 생략하고, 같은 소리는 50ms 안에 다시 나지 않는다. 동시에 12개까지.
        Warning, ///< 공격 예고. 화면 밖이어도 작게 들린다.
        Voice,   ///< 전장 대사. 선택 응답은 끊고, 이미 다른 전장 대사가 들리면 생략한다.
        SelectionVoice, ///< 직접 클릭한 유닛의 응답. 이전 대사를 끊고 재생한다.
    };

    /**
     * Content/Audio 아래의 16비트 PCM WAV를 한 판에 한 번 읽어 두고 재생한다.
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

        /** 화면 안 판정에 쓸 카메라. HUD가 그릴 때마다 갱신한다. */
        void SetView(const FMatrix& ViewProjection, const FVector2& Size);

        /**
         * @param Event    이벤트 이름 또는 Content 기준 WAV 경로. 경로는 파일 이름으로 이벤트를 찾는다.
         * @param Volume   효과음 설정값(0~100).
         * @param Location 전장 위치. 없으면 화면 안으로 본다.
         * @param Cooldown 같은 이벤트를 다시 재생하기까지 기다릴 초. 대사의 반복을 막을 때 쓴다.
         * @param Pitch    재생 속도 배율. 1이 아닌 값을 주면 타격음의 ±5% 피치 흔들기를 하지 않는다.
         */
        void Play(std::wstring_view Event, int Volume, ETDSoundKind Kind, const FVector* Location = nullptr, float Cooldown = 0.f, float Pitch = 1.f);

    private:
        struct FImpl;
        std::unique_ptr<FImpl> mImpl;
    };
}
