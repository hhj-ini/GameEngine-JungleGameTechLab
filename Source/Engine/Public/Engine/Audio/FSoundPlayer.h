#pragma once

#include "Core/Types.h"

namespace Engine {

    class UWorld;

    /**
     * @brief 짧은 효과음(.wav)을 겹쳐 재생합니다. 언리얼 UGameplayStatics::PlaySound2D의 아주 작은 버전입니다.
     * @details Windows에 기본으로 있는 XAudio2를 씁니다. 배경 음악(Lua Audio.PlayMusic, MCI)과는 따로 돕니다.
     *          같은 소리는 동시에 MaxInstancesPerSound개까지만 납니다. 언리얼 Sound Concurrency의 MaxCount와 같은 역할로,
     *          유닛 20마리가 한꺼번에 때려도 같은 소리가 20겹으로 커지지 않게 막습니다.
     */
    class FSoundPlayer {
    public:
        /**
         * @brief Content 기준 경로의 wav를 한 번 재생합니다. 예: PlaySound2D(World, "Audio/Thunder.wav", 0.8f)
         * @return 재생을 시작했으면 true. 경로가 비었거나, 파일이 없거나, 동시 재생 수를 넘으면 false입니다.
         */
        static bool PlaySound2D(const Engine::UWorld* World, const Core::FString& Path, float Volume = 1.0f);

        /**
         * @brief 재생 중인 소리를 모두 멈추고 오디오 장치를 닫습니다.
         */
        static void Shutdown();

        static constexpr Int32 MaxInstancesPerSound{3};
    };

}
