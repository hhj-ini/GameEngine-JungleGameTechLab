/**
 * @file FSoundPlayer.cpp
 * @brief XAudio2로 짧은 wav 효과음을 겹쳐 재생합니다.
 * @ingroup Engine
 */

#include "Engine/Audio/FSoundPlayer.h"
#include "Asset/FAssetManager.h"
#include "Core/FilePath.h"
#include "Core/Log/Log.h"
#include "Engine/APlayerCameraManager.h"
#include "Engine/UWorld.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <xaudio2.h>

#include <algorithm>
#include <cmath>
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
            Uint32 Id{};   ///< 재생마다 1씩 커지는 번호입니다. 작을수록 먼저(오래전에) 시작한 소리이고, 반복 재생을 멈출 때도 씁니다.
            ESoundKind Kind{ESoundKind::UI};
            ESoundKind Group{ESoundKind::UI};   ///< 동시 재생 수를 같이 세는 무리(FKindRule::Group)입니다.
            Int32 Priority{};
        };

        struct FAudioState {
            IXAudio2* Engine{};
            IXAudio2MasteringVoice* Master{};
            bool Failed{};
            std::unordered_map<Core::FString, std::unique_ptr<FWave>> Waves{};
            Core::TArray<FVoice> Voices{};
            std::mutex Mutex{};
            Uint32 NextId{};

            // Shutdown 없이 프로그램이 끝나도 안전하게: 멤버(Waves)가 해제되기 전에 XAudio2 처리 스레드를 먼저 멈춥니다.
            // 멈추지 않으면 재생 중인 목소리(반복 소리 등)가 이미 해제된 샘플 버퍼를 읽어 종료 때 접근 위반이 납니다.
            ~FAudioState() {
                if (Engine != nullptr) {
                    Engine->StopEngine();
                }
            }
        };

        FAudioState& GetState() {
            static FAudioState State{};
            return State;
        }

        // RIFF 청크를 훑어 "fmt "와 "data"만 꺼냅니다. 16비트 PCM wav만 받습니다(예: 모노 22kHz 16bit).
        // 확장 형식(WAVE_FORMAT_EXTENSIBLE, 0xFFFE)으로 저장된 16비트 PCM도 받습니다. 속 형식 번호가 24바이트 뒤에 있습니다.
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

                    if (Out.Format.wFormatTag == 0xFFFE && Size >= 28) {
                        Uint32 SubFormat{};
                        std::memcpy(&SubFormat, Body + 24, 4);
                        if (SubFormat == WAVE_FORMAT_PCM) {
                            Out.Format.wFormatTag = WAVE_FORMAT_PCM;
                        }
                    }
                    HasFormat = Out.Format.wFormatTag == WAVE_FORMAT_PCM && Out.Format.wBitsPerSample == 16;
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

        // Index번 목소리를 바로 끊고 목록에서 뺍니다. 종류·전체 상한에 걸려 자리를 비울 때 씁니다.
        void StopVoiceAt(FAudioState& State, size_t Index) {
            const FVoice Item{State.Voices[Index]};
            Item.Voice->Stop(0);
            Item.Voice->DestroyVoice();
            State.Voices.erase(State.Voices.begin() + static_cast<std::ptrdiff_t>(Index));
            MACAW_LOG(LogSound, Log, "Cut '{}' to make room.", Item.Path);
        }

        // Pick이 true인 목소리 중 가장 오래된(Id가 가장 작은) 것의 자리를 찾습니다. 없으면 -1입니다.
        template <typename TPick>
        std::ptrdiff_t FindOldest(const FAudioState& State, TPick Pick) {
            std::ptrdiff_t Found{-1};

            for (size_t I{}; I < State.Voices.size(); ++I) {
                if (Pick(State.Voices[I]) && (Found < 0 || State.Voices[I].Id < State.Voices[static_cast<size_t>(Found)].Id)) {
                    Found = static_cast<std::ptrdiff_t>(I);
                }
            }
            return Found;
        }

        // 무리 상한과 전체 상한을 보고 자리를 만듭니다. 자리가 있으면 true, 이번 소리를 버려야 하면 false입니다.
        // 예: 대사(Voice)가 나는 중에 응답(Reply, 같은 무리 상한 1, 끊기) → 그 대사를 끊고 true.
        //     응답이 나는 중에 대사(Voice, 새 것 버림) → false. Combat(상한 6, 새 것 버림)이 6개 → false.
        //     전체 16개가 꽉 찼고 새 소리가 Death(50) → Combat(40)·Loop(20) 중 가장 낮은 우선순위의 가장 오래된 것을 끊고 true.
        bool MakeRoom(FAudioState& State, const Core::FString& Path, ESoundKind Kind) {
            const FSoundPlayer::FKindRule Rule{FSoundPlayer::GetKindRule(Kind)};
            const auto SameGroup{std::count_if(State.Voices.begin(), State.Voices.end(), [&](const FVoice& Item) { return Item.Group == Rule.Group; })};

            if (SameGroup >= Rule.MaxCount) {
                if (!Rule.StopOldest) {
                    MACAW_LOG(LogSound, Log, "Skip '{}': {} sounds of the same group already playing.", Path, SameGroup);
                    return false;
                }
                StopVoiceAt(State, static_cast<size_t>(FindOldest(State, [&](const FVoice& Item) { return Item.Group == Rule.Group; })));
            }

            if (static_cast<Int32>(State.Voices.size()) < FSoundPlayer::MaxTotalVoices) {
                return true;
            }

            // 꽉 찼으면 나보다 우선순위가 낮은 것 중 가장 낮은 우선순위를 고르고, 그중 가장 오래된 것을 끊습니다.
            Int32 Lowest{Rule.Priority};
            for (const FVoice& Item : State.Voices) {
                Lowest = std::min(Lowest, Item.Priority);
            }

            if (Lowest >= Rule.Priority) {
                MACAW_LOG(LogSound, Log, "Skip '{}': {} voices playing and none is less important.", Path, State.Voices.size());
                return false;
            }

            StopVoiceAt(State, static_cast<size_t>(FindOldest(State, [&](const FVoice& Item) { return Item.Priority == Lowest; })));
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

        // 모든 재생이 거치는 본문입니다. Key는 같은 소리를 알아보는 이름(캐시·같은 파일 3개 세기), Resolve는 처음 읽을 때만 부르는 파일 찾기입니다.
        // 시작하면 재생 번호를 돌려주고, 실패하거나 규칙에 걸려 버렸으면 0입니다.
        template <typename TResolve>
        Uint32 StartKey(const Core::FString& Path, TResolve Resolve, float Volume, bool Loop, ESoundKind Kind, float Pitch) {
            if (Path.empty()) {
                return 0;
            }

            FAudioState& State{GetState()};
            const std::scoped_lock Lock{State.Mutex};

            if (!EnsureDevice(State)) {
                return 0;
            }

            ReleaseFinishedVoices(State);

            // 같은 소리가 이미 MaxInstancesPerSound개 나고 있으면 이번 것은 버립니다(언리얼 Concurrency의 "새 소리 막기"와 같음).
            // 예: 고양이 3마리가 0.1초 차이로 공격 → 오이이아이는 첫 번째 하나만. 끊고 들어가는 종류(응답)는 무리 규칙이 앞 것을 끊으니 여기서 막지 않습니다.
            const auto Playing{std::count_if(State.Voices.begin(), State.Voices.end(), [&](const FVoice& Item) { return Item.Path == Path; })};

            if (Playing >= FSoundPlayer::MaxInstancesPerSound && !FSoundPlayer::GetKindRule(Kind).StopOldest) {
                MACAW_LOG(LogSound, Verbose, "Skip '{}': already {} playing.", Path, Playing);
                return 0;
            }

            auto Found{State.Waves.find(Path)};

            if (Found == State.Waves.end()) {
                Core::FString Error{};
                const std::filesystem::path File{Resolve(Error)};
                auto Wave{std::make_unique<FWave>()};

                if (File.empty() || !ReadWave(File, *Wave)) {
                    MACAW_LOG(LogSound, Warning, "Cannot read sound '{}' (16-bit PCM wav only). {}", Path, Error);
                    Wave.reset();
                }

                // 실패한 경로도 nullptr로 기억해 두어 매번 디스크를 읽지 않습니다.
                Found = State.Waves.emplace(Path, std::move(Wave)).first;
            }

            const FWave* Wave{Found->second.get()};

            if (Wave == nullptr || !MakeRoom(State, Path, Kind)) {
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
            // 음높이: 1.05면 5% 높고 빠르게. XAudio2 기본 목소리는 2배까지 받습니다.
            Voice->SetFrequencyRatio(std::clamp(Pitch, XAUDIO2_MIN_FREQ_RATIO, XAUDIO2_DEFAULT_FREQ_RATIO));

            if (FAILED(Voice->SubmitSourceBuffer(&Buffer)) || FAILED(Voice->Start(0))) {
                MACAW_LOG(LogSound, Warning, "Cannot start '{}'.", Path);
                Voice->DestroyVoice();
                return 0;
            }

            const Uint32 Id{++State.NextId == 0 ? ++State.NextId : State.NextId};
            const FSoundPlayer::FKindRule Rule{FSoundPlayer::GetKindRule(Kind)};
            State.Voices.push_back({Voice, Path, Id, Kind, Rule.Group, Rule.Priority});
            MACAW_LOG(LogSound, Log, "Play '{}'{} ({} voices now).", Path, Loop ? " looping" : "", State.Voices.size());
            return Id;
        }

        // Content 기준 경로(예: "Audio/Spawn.wav")로 재생합니다. 파일 위치는 월드의 에셋 관리자로 찾습니다.
        Uint32 StartVoice(const Engine::UWorld* World, const Core::FString& Path, float Volume, bool Loop, ESoundKind Kind) {
            if (World == nullptr || World->GetAssets() == nullptr) {
                return 0;
            }

            return StartKey(Path, [&](Core::FString& Error) { return World->GetAssets()->ResolvePath(Core::FilePath::FromUtf8(Path), Error); }, Volume, Loop, Kind, 1.0f);
        }

    }

    FSoundPlayer::FKindRule FSoundPlayer::GetKindRule(ESoundKind Kind) {
        // 우선순위: 알림 > 공격 예고 > 응답 > 대사 > 화면 > 죽음 > 전투 > 걷기. 전투 중에도 내 명령 응답과 알림은 묻히지 않습니다.
        // 응답과 대사는 같은 무리(Voice)라 합쳐서 1개: 응답은 끊고 들어가고, 대사는 비어 있을 때만 납니다.
        //                     우선순위 상한 끊기  무리                  최소 음량
        switch (Kind) {
        case ESoundKind::Alert:   return {100, 1, false, ESoundKind::Alert,   1.0f};
        case ESoundKind::Warning: return {90,  2, false, ESoundKind::Warning, 0.4f};
        case ESoundKind::Reply:   return {85,  1, true,  ESoundKind::Voice,   1.0f};
        case ESoundKind::Voice:   return {80,  1, false, ESoundKind::Voice,   1.0f};
        case ESoundKind::UI:      return {70,  4, false, ESoundKind::UI,      1.0f};
        case ESoundKind::AttackCue: return {55, 3, false, ESoundKind::AttackCue, 0.0f};
        case ESoundKind::Death:   return {50,  4, false, ESoundKind::Death,   0.0f};
        case ESoundKind::Combat:  return {40,  6, false, ESoundKind::Combat,  0.0f};
        case ESoundKind::Loop:    return {20,  1, false, ESoundKind::Loop,    1.0f};
        }
        return {0, 1, false, Kind, 1.0f};
    }

    bool FSoundPlayer::PlaySound2D(const Engine::UWorld* World, const Core::FString& Path, float Volume, ESoundKind Kind) {
        return StartVoice(World, Path, Volume, false, Kind) != 0;
    }

    Uint32 FSoundPlayer::PlayFile(const std::filesystem::path& File, float Volume, ESoundKind Kind, float Pitch) {
        const auto Text{File.u8string()};
        return StartKey(Core::FString{Text.begin(), Text.end()}, [&](Core::FString&) { return File; }, Volume, false, Kind, Pitch);
    }

    float FSoundPlayer::GetDistanceGain(const Engine::UWorld* World, const FVector& Location) {
        const auto* Camera{World != nullptr ? World->GetPlayerCameraManager() : nullptr};

        if (Camera == nullptr) {
            return 1.0f;
        }

        return GetDistanceGain(Camera->GetCameraLocation(), Camera->GetCameraRotation().ForwardVector(), Location);
    }

    float FSoundPlayer::GetDistanceGain(const FVector& From, const FVector& Forward, const FVector& Location) {
        // 카메라 정면 광선이 소리 높이(z)의 평면과 만나는 점이 화면 중앙입니다.
        // 예: 카메라 (0, -20, 24)가 아래로 비스듬히 봄 → 땅 z 0과 (0, 0, 0)에서 만남. 소리가 (0, 30, 0)이면 d = 30m → 배율 0.4.
        if (Forward.z > -0.05f) {
            return 1.0f;   // 거의 수평으로 보면 땅과 만나는 점이 너무 멀어 감쇠하지 않습니다.
        }

        const FVector Focus{From + Forward * ((Location.z - From.z) / Forward.z)};
        const float Dx{Location.x - Focus.x};
        const float Dy{Location.y - Focus.y};
        const float Distance{std::sqrt(Dx * Dx + Dy * Dy)};

        return std::clamp(1.0f - (Distance - FullVolumeDistance) / (SilentDistance - FullVolumeDistance), 0.0f, 1.0f);
    }

    bool FSoundPlayer::PlaySoundAtLocation(const Engine::UWorld* World, const Core::FString& Path, const FVector& Location, float Volume, ESoundKind Kind) {
        // 종류의 최소 음량보다 작아지지 않습니다. 대답·알림·화면 소리는 1이라 어디서 났든 그대로, 공격 예고는 최소 40%.
        const float MinGain{GetKindRule(Kind).MinGain};
        const float Gain{MinGain >= 1.0f ? 1.0f : std::max(GetDistanceGain(World, Location), MinGain)};

        if (Gain <= 0.0f) {
            return false;   // 화면에서 40m 넘게 떨어진 전투는 재생하지 않아 자리를 아낍니다.
        }

        return PlaySound2D(World, Path, Volume * Gain, Kind);
    }

    Uint32 FSoundPlayer::PlayLoopingSound2D(const Engine::UWorld* World, const Core::FString& Path, float Volume) {
        return StartVoice(World, Path, Volume, true, ESoundKind::Loop);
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
