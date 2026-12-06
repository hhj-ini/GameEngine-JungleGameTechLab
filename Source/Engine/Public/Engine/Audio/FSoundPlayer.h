#pragma once

#include "Core/Types.h"
#include "Core/Math/FVector.h"

#include <filesystem>

namespace Engine {

    class UWorld;

    /**
     * @brief 소리 종류입니다. 종류마다 우선순위·동시 재생 수·넘칠 때 규칙이 다릅니다(FSoundPlayer::GetKindRule).
     * @details 언리얼은 소리마다 USoundConcurrency 에셋(MaxCount, ResolutionRule)과 Priority를 답니다. 우리는 종류 6개로 묶어 표 하나로 둡니다.
     */
    enum class ESoundKind : Uint8 {
        UI,      ///< 버튼·확인 같은 화면 소리. 기본값입니다.
        Voice,   ///< 저절로 나는 대사(생산 완료 등). 다른 대사·응답이 나는 중이면 새 것을 버립니다(10마리 동시 생산 → 첫 대사만).
        Combat,  ///< 공격이 맞는 소리·스킬.
        Death,   ///< 죽는 소리.
        Loop,    ///< 걷는 동안 반복하는 소리(고양이).
        Alert,   ///< 본진 피격·승리 같은 알림. 가장 중요합니다.
        Reply,   ///< 내가 클릭·명령한 유닛의 응답. 나는 중인 대사·응답을 끊고 바로 냅니다(클릭이 씹힌 느낌을 막음).
        Warning, ///< 공격 예고(공룡 경고 등). 멀리서 나도 최소 40%로 들립니다.
        AttackCue, ///< 유닛의 공격 준비 소리. 위치 감쇠를 적용하고 타격음과 동시 재생 수를 따로 셉니다.
    };

    /**
     * @brief 짧은 효과음(.wav)을 겹쳐 재생합니다. 언리얼 UGameplayStatics::PlaySound2D의 아주 작은 버전입니다.
     * @details Windows에 기본으로 있는 XAudio2를 씁니다. 배경 음악(Lua Audio.PlayMusic, MCI)과는 따로 돕니다.
     *          재생 요청은 세 번 거릅니다. 예: 전투 중 요청 30개 → 실제로는 최대 MaxTotalVoices(16)개.
     *          1) 같은 파일은 MaxInstancesPerSound(1)개까지(끊고 들어가는 응답은 예외). 2) 같은 종류는 표의 MaxCount까지(넘치면 새 것 버림 또는 가장 오래된 것 끊기).
     *          3) 전체가 MaxTotalVoices를 넘으면 우선순위가 더 낮은 소리 중 가장 오래된 것을 끊고, 없으면 새 것을 버립니다.
     */
    class FSoundPlayer {
    public:
        /** @brief 종류 하나의 규칙입니다. 언리얼 FSoundConcurrencySettings의 MaxCount·ResolutionRule과 USoundBase::Priority를 합친 것입니다. */
        struct FKindRule {
            Int32 Priority{};       ///< 클수록 중요합니다. 전체 상한에 걸리면 낮은 것부터 끊습니다.
            Int32 MaxCount{};       ///< 이 종류가 동시에 날 수 있는 수입니다.
            bool StopOldest{};      ///< 넘치면 true: 가장 오래된 같은 무리를 끊고 재생, false: 새 것을 버림(언리얼 PreventNew).
            ESoundKind Group{};     ///< 동시 재생 수를 같이 세는 무리입니다. 예: Reply의 무리는 Voice라 대사와 응답은 합쳐서 1개입니다.
            float MinGain{};        ///< 거리로 줄여도 이보다 작아지지 않습니다. 1이면 거리와 상관없이 그대로(대답·알림·화면 소리).
        };

        /** @brief 종류별 규칙 표입니다. 예: Voice는 {80, 1, true}라 대답은 늘 하나, 새 대답이 이전 대답을 끊습니다. */
        static FKindRule GetKindRule(ESoundKind Kind);

        /**
         * @brief 이미 찾은 wav 파일을 재생합니다. 월드가 없는 곳(팀 사운드 뱅크)이 씁니다. 거리 배율은 Volume에 미리 곱해 옵니다.
         * @param Pitch 재생 속도 배율입니다. 1.05면 5% 높고 빠르게 납니다(0.5~2).
         * @return 재생 번호(StopSound에 씀). 실패하거나 규칙에 걸려 버렸으면 0입니다.
         */
        static Uint32 PlayFile(const std::filesystem::path& File, float Volume, ESoundKind Kind, float Pitch = 1.0f);

        /**
         * @brief Content 기준 경로의 wav를 한 번 재생합니다. 예: PlaySound2D(World, "Audio/Thunder.wav", 0.8f, ESoundKind::Combat)
         * @return 재생을 시작했으면 true. 경로가 비었거나, 파일이 없거나, 동시 재생 수를 넘으면 false입니다.
         */
        static bool PlaySound2D(const Engine::UWorld* World, const Core::FString& Path, float Volume = 1.0f, ESoundKind Kind = ESoundKind::UI);

        /**
         * @brief Location에서 난 소리를 화면 중앙과의 거리만큼 줄여 재생합니다. 좌우 패닝 없는 단순 감쇠입니다.
         * @details 화면 중앙 = 카메라 정면 광선이 Location 높이의 땅과 만나는 점. 그 점과의 수평 거리 d로 볼륨을 곱합니다.
         *          d ≤ FullVolumeDistance(15m) → 100%, d ≥ SilentDistance(40m) → 재생 안 함, 사이는 직선으로 줄어듦. 예: 27.5m → 50%.
         *          종류의 MinGain보다는 작아지지 않습니다(대답·알림·화면 소리는 1이라 그대로, 공격 예고는 0.4). 언리얼 Sound Attenuation(Linear)의 단순화입니다.
         */
        static bool PlaySoundAtLocation(const Engine::UWorld* World, const Core::FString& Path, const FVector& Location, float Volume = 1.0f, ESoundKind Kind = ESoundKind::Combat);

        /** @brief PlaySoundAtLocation이 쓰는 거리 배율(0~1)입니다. 카메라가 없거나 수평으로 보고 있으면 1입니다. */
        static float GetDistanceGain(const Engine::UWorld* World, const FVector& Location);

        /**
         * @brief 화면 중앙을 지나는 광선(카메라 위치와 방향)으로 거리 배율을 구합니다. 카메라 관리자가 없는 곳(사운드 뱅크)이 씁니다.
         * @details 예: 광선이 (0, 0, 0)에서 땅과 만나고 소리가 (0, 27.5, 0)이면 d = 27.5m → 0.5.
         */
        static float GetDistanceGain(const FVector& ViewOrigin, const FVector& ViewDirection, const FVector& Location);

        /**
         * @brief wav를 멈출 때까지 반복 재생하고, 멈출 때 쓸 번호를 돌려줍니다. 실패하면 0입니다. 종류는 Loop입니다.
         * @details 언리얼 SpawnSound2D가 돌려준 UAudioComponent를 나중에 Stop()하는 것과 같은 쓰임입니다.
         *          예: 고양이가 걷기 시작하면 PlayLoopingSound2D → 멈추면 StopSound(번호).
         */
        static Uint32 PlayLoopingSound2D(const Engine::UWorld* World, const Core::FString& Path, float Volume = 1.0f);

        /**
         * @brief PlayLoopingSound2D가 돌려준 번호의 소리를 멈춥니다. 이미 끝났거나 0이면 아무것도 하지 않습니다.
         */
        static void StopSound(Uint32 SoundId);

        /**
         * @brief 재생 중인 소리를 모두 멈추고 오디오 장치를 닫습니다.
         */
        static void Shutdown();

        /** 같은 파일 동시 재생 수. 1이면 오이이아이(2초) 3마리가 동시에 때려도 한 번만 나서 앞뒤가 섞이지 않습니다. */
        static constexpr Int32 MaxInstancesPerSound{1};
        static constexpr Int32 MaxTotalVoices{16};
        static constexpr float FullVolumeDistance{15.0f};
        static constexpr float SilentDistance{40.0f};
    };

}
