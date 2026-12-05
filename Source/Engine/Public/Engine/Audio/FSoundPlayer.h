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
         * @brief wav를 멈출 때까지 반복 재생하고, 멈출 때 쓸 번호를 돌려줍니다. 실패하면 0입니다.
         * @details 언리얼 SpawnSound2D가 돌려준 UAudioComponent를 나중에 Stop()하는 것과 같은 쓰임입니다.
         *          예: 고양이가 걷기 시작하면 PlayLoopingSound2D → 멈추면 StopSound(번호). 동시 재생 수 제한은 같습니다.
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

        static constexpr Int32 MaxInstancesPerSound{3};
    };

}
