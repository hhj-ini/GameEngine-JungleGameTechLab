/**
 * @file FSoundPlayer.cpp
 * @brief XAudio2로 짧은 wav 효과음을 겹쳐 재생합니다.
 * @ingroup Engine
 */

#include "Engine/Audio/FSoundPlayer.h"
#include "Asset/FAssetManager.h"
#include "Core/FilePath.h"
#include "Core/Log/Log.h"
#include "Engine/UWorld.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <xaudio2.h>

#include <algorithm>
#include <cstring>
#include <fstream>
#include <mutex>

#pragma comment(lib, "xaudio2.lib")
#pragma comment(lib, "ole32.lib")

namespace Engine {

    DEFINE_LOG_CATEGORY_STATIC(LogSound, Log, All);

    namespace {

        // 읽어 둔 wav 하나: 형식(채널·샘플레이트·비트)과 PCM 바이트입니다. 같은 파일은 한 번만 읽습니다.
        struct FWave {
            WAVEFORMATEX Format{};
            Core::TArray<BYTE> Samples{};
        };

        struct FVoice {
            IXAudio2SourceVoice* Voice{};
            Core::FString Path{};
            Uint32 Id{};   ///< 반복 재생을 멈출 때 찾는 번호입니다. 한 번 재생은 0입니다.
        };

        struct FAudioState {
            IXAudio2* Engine{};
            IXAudio2MasteringVoice* Master{};
            bool Failed{};
            std::unordered_map<Core::FString, std::unique_ptr<FWave>> Waves{};
            Core::TArray<FVoice> Voices{};
            std::mutex Mutex{};
            Uint32 NextId{};
        };

        FAudioState& GetState() {
            static FAudioState State{};
            return State;
        }

        // RIFF 청크를 훑어 "fmt "와 "data"만 꺼냅니다. 16비트 PCM wav만 받습니다(예: 모노 22kHz 16bit).
        bool ReadWave(const std::filesystem::path& File, FWave& Out) {
            std::ifstream Stream{File, std::ios::binary};
            const Core::TArray<char> Bytes{std::istreambuf_iterator<char>{Stream}, std::istreambuf_iterator<char>{}};

            if (Bytes.size() < 12 || std::memcmp(Bytes.data(), "RIFF", 4) != 0 || std::memcmp(Bytes.data() + 8, "WAVE", 4) != 0) {
                return false;
            }

            bool HasFormat{};
            size_t Offset{12};

            while (Offset + 8 <= Bytes.size()) {
                Uint32 Size{};
                std::memcpy(&Size, Bytes.data() + Offset + 4, 4);
                const char* Body{Bytes.data() + Offset + 8};

                if (Offset + 8 + Size > Bytes.size()) {
                    break;
                }

                if (std::memcmp(Bytes.data() + Offset, "fmt ", 4) == 0 && Size >= 16) {
                    std::memcpy(&Out.Format, Body, 16);
                    Out.Format.cbSize = 0;
                    HasFormat = Out.Format.wFormatTag == WAVE_FORMAT_PCM;
                } else if (std::memcmp(Bytes.data() + Offset, "data", 4) == 0) {
                    Out.Samples.assign(Body, Body + Size);
                }

                Offset += 8 + Size + (Size & 1);
            }

            return HasFormat && !Out.Samples.empty();
        }

        bool EnsureDevice(FAudioState& State) {
            if (State.Engine != nullptr || State.Failed) {
                return State.Engine != nullptr;
            }

            // XAudio2는 COM 위에서 돕니다. 이미 다른 방식으로 초기화돼 있으면(RPC_E_CHANGED_MODE) 그대로 씁니다.
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);

            if (FAILED(XAudio2Create(&State.Engine, 0, XAUDIO2_DEFAULT_PROCESSOR)) || FAILED(State.Engine->CreateMasteringVoice(&State.Master))) {
                MACAW_LOG(LogSound, Warning, "Cannot open the audio device; sound effects are off.");
                State.Failed = true;

                if (State.Engine != nullptr) {
                    State.Engine->Release();
                    State.Engine = nullptr;
                }
                return false;
            }

            return true;
        }

        // 다 재생한 목소리(큐에 남은 버퍼 0개)를 정리합니다. 콜백 안에서는 DestroyVoice를 못 부르므로 재생 요청 때 몰아서 합니다.
        void ReleaseFinishedVoices(FAudioState& State) {
            std::erase_if(State.Voices, [](const FVoice& Item) {
                XAUDIO2_VOICE_STATE VoiceState{};
                Item.Voice->GetState(&VoiceState, XAUDIO2_VOICE_NOSAMPLESPLAYED);

                if (VoiceState.BuffersQueued > 0) {
                    return false;
                }

                Item.Voice->DestroyVoice();
                return true;
            });
        }

    }

    namespace {

        // 한 번 재생과 반복 재생이 같이 쓰는 본문입니다. 시작하면 목소리 번호(반복이 아니면 0이 아닌 임의 값)를 돌려주고, 실패하면 0입니다.
        Uint32 StartVoice(const Engine::UWorld* World, const Core::FString& Path, float Volume, bool Loop) {
            if (Path.empty() || World == nullptr || World->GetAssets() == nullptr) {
                return 0;
            }

            FAudioState& State{GetState()};
            const std::scoped_lock Lock{State.Mutex};

            if (!EnsureDevice(State)) {
                return 0;
            }

            ReleaseFinishedVoices(State);

            // 같은 소리가 이미 MaxInstancesPerSound개 나고 있으면 이번 것은 버립니다(언리얼 Concurrency의 "새 소리 막기"와 같음).
            const auto Playing{std::count_if(State.Voices.begin(), State.Voices.end(), [&](const FVoice& Item) { return Item.Path == Path; })};

            if (Playing >= FSoundPlayer::MaxInstancesPerSound) {
                MACAW_LOG(LogSound, Log, "Skip '{}': already {} playing.", Path, Playing);
                return 0;
            }

            auto Found{State.Waves.find(Path)};

            if (Found == State.Waves.end()) {
                Core::FString Error{};
                const std::filesystem::path File{World->GetAssets()->ResolvePath(Core::FilePath::FromUtf8(Path), Error)};
                auto Wave{std::make_unique<FWave>()};

                if (File.empty() || !ReadWave(File, *Wave)) {
                    MACAW_LOG(LogSound, Warning, "Cannot read sound '{}' (16-bit PCM wav only). {}", Path, Error);
                    Wave.reset();
                }

                // 실패한 경로도 nullptr로 기억해 두어 매번 디스크를 읽지 않습니다.
                Found = State.Waves.emplace(Path, std::move(Wave)).first;
            }

            const FWave* Wave{Found->second.get()};

            if (Wave == nullptr) {
                return 0;
            }

            IXAudio2SourceVoice* Voice{};

            if (const HRESULT Result{State.Engine->CreateSourceVoice(&Voice, &Wave->Format)}; FAILED(Result)) {
                MACAW_LOG(LogSound, Warning, "Cannot create a voice for '{}' ({} Hz, {} ch): 0x{:08X}", Path, Wave->Format.nSamplesPerSec, Wave->Format.nChannels, static_cast<Uint32>(Result));
                return 0;
            }

            XAUDIO2_BUFFER Buffer{};
            Buffer.AudioBytes = static_cast<UINT32>(Wave->Samples.size());
            Buffer.pAudioData = Wave->Samples.data();
            Buffer.Flags = XAUDIO2_END_OF_STREAM;
            Buffer.LoopCount = Loop ? XAUDIO2_LOOP_INFINITE : 0;

            Voice->SetVolume(std::clamp(Volume, 0.0f, 2.0f));

            if (FAILED(Voice->SubmitSourceBuffer(&Buffer)) || FAILED(Voice->Start(0))) {
                MACAW_LOG(LogSound, Warning, "Cannot start '{}'.", Path);
                Voice->DestroyVoice();
                return 0;
            }

            const Uint32 Id{++State.NextId == 0 ? ++State.NextId : State.NextId};
            State.Voices.push_back({Voice, Path, Id});
            MACAW_LOG(LogSound, Log, "Play '{}'{} ({} voices now).", Path, Loop ? " looping" : "", State.Voices.size());
            return Id;
        }

    }

    bool FSoundPlayer::PlaySound2D(const Engine::UWorld* World, const Core::FString& Path, float Volume) {
        return StartVoice(World, Path, Volume, false) != 0;
    }

    Uint32 FSoundPlayer::PlayLoopingSound2D(const Engine::UWorld* World, const Core::FString& Path, float Volume) {
        return StartVoice(World, Path, Volume, true);
    }

    void FSoundPlayer::StopSound(Uint32 SoundId) {
        if (SoundId == 0) {
            return;
        }

        FAudioState& State{GetState()};
        const std::scoped_lock Lock{State.Mutex};

        std::erase_if(State.Voices, [SoundId](const FVoice& Item) {
            if (Item.Id != SoundId) {
                return false;
            }

            Item.Voice->Stop(0);
            Item.Voice->DestroyVoice();
            return true;
        });
    }


    void FSoundPlayer::Shutdown() {
        FAudioState& State{GetState()};
        const std::scoped_lock Lock{State.Mutex};

        for (const FVoice& Item : State.Voices) {
            Item.Voice->DestroyVoice();
        }

        State.Voices.clear();
        State.Waves.clear();

        if (State.Master != nullptr) {
            State.Master->DestroyVoice();
            State.Master = nullptr;
        }

        if (State.Engine != nullptr) {
            State.Engine->Release();
            State.Engine = nullptr;
        }
    }

}
