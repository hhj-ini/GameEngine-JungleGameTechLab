#include "TowerDefense/Audio/TDSoundBank.h"

#include "Core/Log/Log.h"
#include "Core/Math/MathUtility.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <cwctype>
#include <format>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>
#include <windows.h>
#include <mmsystem.h>
#include <wrl/client.h>
#include <xaudio2.h>

#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "xaudio2.lib")

namespace TowerDefense {
    namespace {
        constexpr int VoicesPerClip = 4;
        constexpr int MaxCombatSounds = 12;
        constexpr double CombatRepeatGap = 0.05;
        constexpr double WarningRepeatGap = 0.1;
        constexpr float CombatPitchSpread = 0.05f;
        constexpr float OffscreenWarningGain = 0.4f;
        constexpr float ScreenMargin = 0.1f;

        double Now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

        std::string Narrow(const std::filesystem::path& path) {
            const auto text = path.u8string();
            return {text.begin(), text.end()};
        }

        // "Trainee_KeyHit_02" → "Trainee_KeyHit". 번호 꼬리가 없으면 그대로 둔다.
        std::wstring EventName(std::wstring stem) {
            const auto size = stem.size();
            if (size > 3 && stem[size - 3] == L'_' && std::iswdigit(stem[size - 2]) && std::iswdigit(stem[size - 1]))
                stem.resize(size - 3);
            return stem;
        }

        // 16비트 PCM만 받는다. WAVE_FORMAT_EXTENSIBLE로 저장된 16비트 PCM도 받는다.
        bool ReadPCM(const std::filesystem::path& path, WAVEFORMATEX& format, std::vector<BYTE>& samples, std::string& error) {
            auto name = path.wstring();
            HMMIO input = mmioOpenW(name.data(), nullptr, MMIO_READ | MMIO_ALLOCBUF);
            if (!input) {
                error = "열 수 없다";
                return false;
            }
            struct FClose {
                HMMIO Handle;
                ~FClose() { mmioClose(Handle, 0); }
            } close{input};

            MMCKINFO riff{}, chunk{};
            riff.fccType = mmioFOURCC('W', 'A', 'V', 'E');
            chunk.ckid = mmioFOURCC('f', 'm', 't', ' ');
            if (mmioDescend(input, &riff, nullptr, MMIO_FINDRIFF) || mmioDescend(input, &chunk, &riff, MMIO_FINDCHUNK) || chunk.cksize < 16) {
                error = "WAV 형식이 아니다";
                return false;
            }
            std::vector<BYTE> header(chunk.cksize);
            if (mmioRead(input, reinterpret_cast<char*>(header.data()), static_cast<LONG>(header.size())) != static_cast<LONG>(header.size())
                || mmioAscend(input, &chunk, 0)) {
                error = "fmt 청크를 읽지 못했다";
                return false;
            }
            format = {};
            std::memcpy(&format, header.data(), 16);
            if (format.wFormatTag == 0xFFFE && header.size() >= 28) {
                DWORD subFormat{};
                std::memcpy(&subFormat, header.data() + 24, sizeof(subFormat));
                if (subFormat == WAVE_FORMAT_PCM) format.wFormatTag = WAVE_FORMAT_PCM;
            }
            format.cbSize = 0;
            if (format.wFormatTag != WAVE_FORMAT_PCM || format.wBitsPerSample != 16) {
                error = std::format("16비트 PCM이 아니다(형식 {}, {}비트)", format.wFormatTag, format.wBitsPerSample);
                return false;
            }

            chunk = {};
            chunk.ckid = mmioFOURCC('d', 'a', 't', 'a');
            if (mmioDescend(input, &chunk, &riff, MMIO_FINDCHUNK) || !chunk.cksize || chunk.cksize > XAUDIO2_MAX_BUFFER_BYTES) {
                error = "data 청크가 없거나 너무 크다";
                return false;
            }
            samples.resize(chunk.cksize);
            if (mmioRead(input, reinterpret_cast<char*>(samples.data()), static_cast<LONG>(samples.size())) != static_cast<LONG>(samples.size())) {
                error = "소리 데이터를 다 읽지 못했다";
                return false;
            }
            return true;
        }
    } // namespace

    struct FTDSoundBank::FImpl {
        struct FSlot {
            IXAudio2SourceVoice* Voice{};
            double Ends{};
            ETDSoundKind Kind{};
        };
        struct FClip {
            std::vector<BYTE> Samples{};
            double Seconds{};
            std::vector<FSlot> Slots{};
        };
        struct FEvent {
            std::vector<FClip> Clips{};
            double LastPlayed{-1e9};
            int LastClip{-1};
        };

        Microsoft::WRL::ComPtr<IXAudio2> Audio{};
        IXAudio2MasteringVoice* Output{};
        std::unordered_map<std::wstring, FEvent> Events{};
        std::set<std::wstring> ReportedMissing{};
        FSlot* ActiveUI{};
        FSlot* ActiveVoice{};
        std::optional<FMatrix> View{};
        FVector2 ViewSize{};
        std::mt19937 Random{std::random_device{}()};

        static void Silence(FSlot& slot) {
            slot.Voice->Stop();
            slot.Voice->FlushSourceBuffers();
            slot.Ends = 0;
        }

        bool IsOnScreen(const FVector& location) const {
            if (!View || ViewSize.x <= 0 || ViewSize.y <= 0) return true;
            FVector2 screen{};
            if (!Core::Math::Project(location, *View, ViewSize, screen)) return false;
            const float marginX = ViewSize.x * ScreenMargin, marginY = ViewSize.y * ScreenMargin;
            return screen.x >= -marginX && screen.x <= ViewSize.x + marginX && screen.y >= -marginY && screen.y <= ViewSize.y + marginY;
        }

        int CountPlaying(ETDSoundKind kind, double now) const {
            int count = 0;
            for (const auto& [name, event] : Events)
                for (const auto& clip : event.Clips)
                    for (const auto& slot : clip.Slots)
                        if (slot.Kind == kind && slot.Ends > now) ++count;
            return count;
        }

        int PickClip(FEvent& event) {
            const int count = static_cast<int>(event.Clips.size());
            if (count == 1) return 0;
            if (event.LastClip < 0) return std::uniform_int_distribution<int>{0, count - 1}(Random);
            // 직전 변형은 빼고 고른다.
            int index = std::uniform_int_distribution<int>{0, count - 2}(Random);
            if (index >= event.LastClip) ++index;
            return index;
        }
    };

    FTDSoundBank::FTDSoundBank(const std::filesystem::path& Directory) : mImpl{std::make_unique<FImpl>()} {
        auto& I = *mImpl;
        if (FAILED(XAudio2Create(I.Audio.GetAddressOf())) || FAILED(I.Audio->CreateMasteringVoice(&I.Output))) {
            UE_LOG(LogTemp, Warning, "[Sound] XAudio2를 시작하지 못해 효과음을 끈다");
            I.Output = nullptr;
            return;
        }

        std::vector<std::filesystem::path> files;
        std::error_code error;
        for (std::filesystem::recursive_directory_iterator it{Directory, std::filesystem::directory_options::skip_permission_denied, error}, end;
             !error && it != end; it.increment(error)) {
            const auto& path = it->path();
            auto extension = path.extension().wstring();
            std::transform(extension.begin(), extension.end(), extension.begin(), ::towlower);
            // 배경음은 HUD가 MCI로 따로 튼다.
            if (it->is_regular_file() && extension == L".wav" && path.stem() != L"FieldTheme") files.push_back(path);
        }
        std::sort(files.begin(), files.end());

        for (const auto& path : files) {
            FImpl::FClip clip;
            WAVEFORMATEX format{};
            std::string reason;
            if (!ReadPCM(path, format, clip.Samples, reason)) {
                UE_LOG(LogTemp, Warning, "[Sound] {}: {}", Narrow(path), reason);
                continue;
            }
            clip.Seconds = static_cast<double>(clip.Samples.size()) / format.nAvgBytesPerSec;
            for (int i = 0; i < VoicesPerClip; ++i) {
                IXAudio2SourceVoice* voice{};
                if (SUCCEEDED(I.Audio->CreateSourceVoice(&voice, &format))) clip.Slots.push_back({voice});
            }
            if (!clip.Slots.empty()) I.Events[EventName(path.stem().wstring())].Clips.push_back(std::move(clip));
        }
    }

    FTDSoundBank::~FTDSoundBank() {
        auto& I = *mImpl;
        for (auto& [name, event] : I.Events)
            for (auto& clip : event.Clips)
                for (auto& slot : clip.Slots) slot.Voice->DestroyVoice();
        if (I.Output) I.Output->DestroyVoice();
    }

    void FTDSoundBank::SetView(const FMatrix& ViewProjection, const FVector2& Size) {
        mImpl->View = ViewProjection;
        mImpl->ViewSize = Size;
    }

    void FTDSoundBank::Play(std::wstring_view Event, int Volume, ETDSoundKind Kind, const FVector* Location, float Cooldown, float Pitch) {
        auto& I = *mImpl;
        if (!I.Output) return;
        std::wstring key{Event};
        if (key.ends_with(L".wav")) key = EventName(std::filesystem::path(key).stem().wstring());
        const auto found = I.Events.find(key);
        if (found == I.Events.end()) {
            if (I.ReportedMissing.insert(key).second)
                UE_LOG(LogTemp, Warning, "[Sound] '{}' 소리가 Content/Audio에 없다", Narrow(key));
            return;
        }
        auto& event = found->second;
        const double now = Now();

        // 새 UI 신호는 소리를 꺼 둔 상태여도 이전 신호를 끊는다.
        if (Kind == ETDSoundKind::UI && I.ActiveUI) {
            FImpl::Silence(*I.ActiveUI);
            I.ActiveUI = nullptr;
        }
        if (Volume <= 0) return;

        float gain = 1.f;
        if (Location && !I.IsOnScreen(*Location)) {
            if (Kind != ETDSoundKind::Warning) return;
            gain = OffscreenWarningGain;
        }
        const double gap = Kind == ETDSoundKind::Combat ? CombatRepeatGap : Kind == ETDSoundKind::Warning ? WarningRepeatGap : 0.0;
        if (now - event.LastPlayed < std::max(gap, static_cast<double>(Cooldown))) return;
        if ((Kind == ETDSoundKind::Voice || Kind == ETDSoundKind::SelectionVoice) && I.ActiveVoice && I.ActiveVoice->Ends > now) {
            if (Kind == ETDSoundKind::Voice && I.ActiveVoice->Kind == ETDSoundKind::Voice) return;
            FImpl::Silence(*I.ActiveVoice);
        }
        if (Kind == ETDSoundKind::Combat && I.CountPlaying(ETDSoundKind::Combat, now) >= MaxCombatSounds) return;

        const int index = I.PickClip(event);
        auto& clip = event.Clips[index];
        // 쉬고 있는 목소리를 쓰고, 다 바쁘면 가장 먼저 끝날 소리를 끊는다.
        auto& slot = *std::min_element(clip.Slots.begin(), clip.Slots.end(), [](const auto& a, const auto& b) { return a.Ends < b.Ends; });
        if (slot.Ends > now) FImpl::Silence(slot);

        // 호출한 쪽이 피치를 정했으면(GPT 글자 음계, Gemini 딩→링 5도) 음정이 의미가 있으므로 흔들지 않는다.
        const float variation = Kind == ETDSoundKind::Combat && Pitch == 1.f ? 1.f + std::uniform_real_distribution<float>{-CombatPitchSpread, CombatPitchSpread}(I.Random) : 1.f;
        const float pitch = std::clamp(Pitch * variation, XAUDIO2_MIN_FREQ_RATIO, XAUDIO2_DEFAULT_FREQ_RATIO);
        XAUDIO2_BUFFER buffer{};
        buffer.Flags = XAUDIO2_END_OF_STREAM;
        buffer.AudioBytes = static_cast<UINT32>(clip.Samples.size());
        buffer.pAudioData = clip.Samples.data();
        slot.Voice->SetFrequencyRatio(pitch);
        slot.Voice->SetVolume(Volume / 100.f * gain);
        if (FAILED(slot.Voice->SubmitSourceBuffer(&buffer)) || FAILED(slot.Voice->Start())) return;

        slot.Ends = now + clip.Seconds / pitch;
        slot.Kind = Kind;
        event.LastPlayed = now;
        event.LastClip = index;
        if (Kind == ETDSoundKind::UI) I.ActiveUI = &slot;
        if (Kind == ETDSoundKind::Voice || Kind == ETDSoundKind::SelectionVoice) I.ActiveVoice = &slot;
    }
}
