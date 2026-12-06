#include "TowerDefense/Audio/TDSoundBank.h"

#include "Core/Log/Log.h"
#include "Core/Math/FRay.h"
#include "Core/Math/MathUtility.h"
#include "Engine/Audio/FSoundPlayer.h"

#include <algorithm>
#include <chrono>
#include <cwctype>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

// 뱅크는 "무엇을 낼지"만 고르고, 실제 재생과 겹침 규칙(상한·우선순위·거리)은 엔진 FSoundPlayer 하나가 맡는다.
// 예전에는 뱅크가 XAudio2 장치를 따로 열어서 두 장치가 서로의 소리 수를 몰랐다(전투 12개 + 엔진 16개가 따로 겹침).

namespace TowerDefense {
    namespace {
        constexpr double CombatRepeatGap = 0.05;
        constexpr double WarningRepeatGap = 0.1;
        constexpr float CombatPitchSpread = 0.05f;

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

        // 뱅크 종류 → 엔진 종류. 클릭 응답(SelectionVoice)은 엔진의 Reply(끊고 들어감), 저절로 나는 대사는 Voice(비어 있을 때만).
        Engine::ESoundKind ToEngineKind(ETDSoundKind kind) {
            switch (kind) {
            case ETDSoundKind::UI: return Engine::ESoundKind::UI;
            case ETDSoundKind::Combat: return Engine::ESoundKind::Combat;
            case ETDSoundKind::Death: return Engine::ESoundKind::Death;
            case ETDSoundKind::Warning: return Engine::ESoundKind::Warning;
            case ETDSoundKind::Voice: return Engine::ESoundKind::Voice;
            case ETDSoundKind::SelectionVoice: return Engine::ESoundKind::Reply;
            }
            return Engine::ESoundKind::UI;
        }
    } // namespace

    struct FTDSoundBank::FImpl {
        struct FEvent {
            std::vector<std::filesystem::path> Clips{};   ///< 변형 파일들. 예: Trainee_KeyHit_01.wav, _02.wav
            double LastPlayed{-1e9};
            int LastClip{-1};
        };

        std::unordered_map<std::wstring, FEvent> Events{};
        std::set<std::wstring> ReportedMissing{};
        Uint32 ActiveUI{};   ///< 마지막 UI 신호의 엔진 재생 번호. 새 신호가 오면 이것을 끊는다.
        std::optional<FMatrix> View{};
        FVector2 ViewSize{};
        std::mt19937 Random{std::random_device{}()};

        // 화면 중앙을 지나는 광선으로 엔진과 같은 거리 배율을 구한다(15m 100% → 40m 무음). 카메라를 아직 모르면 1.
        float DistanceGain(const FVector& location) const {
            if (!View || ViewSize.x <= 0 || ViewSize.y <= 0) return 1.f;
            FRay ray{};
            if (!Core::Math::Deproject(ViewSize * 0.5f, ViewSize, *View, ray)) return 1.f;
            return Engine::FSoundPlayer::GetDistanceGain(ray.mOrigin, ray.mDirection, location);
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

        // 파일 내용은 엔진이 처음 재생할 때 읽어 둔다(16비트 PCM이 아니면 그때 로그를 남긴다).
        for (const auto& path : files) I.Events[EventName(path.stem().wstring())].Clips.push_back(path);
    }

    FTDSoundBank::~FTDSoundBank() = default;

    void FTDSoundBank::SetView(const FMatrix& ViewProjection, const FVector2& Size) {
        mImpl->View = ViewProjection;
        mImpl->ViewSize = Size;
    }

    void FTDSoundBank::Play(std::wstring_view Event, int Volume, ETDSoundKind Kind, const FVector* Location, float Cooldown, float Pitch) {
        auto& I = *mImpl;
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
            Engine::FSoundPlayer::StopSound(I.ActiveUI);
            I.ActiveUI = 0;
        }
        if (Volume <= 0) return;

        // 거리 배율. 종류의 최소 음량보다 작아지지 않는다(대사·응답·UI는 1, 공격 예고는 0.4). 예: 전투 소리 27.5m → 0.5, 45m → 재생 안 함.
        const Engine::ESoundKind engineKind = ToEngineKind(Kind);
        const float minGain = Engine::FSoundPlayer::GetKindRule(engineKind).MinGain;
        const float gain = Location && minGain < 1.f ? std::max(I.DistanceGain(*Location), minGain) : 1.f;
        if (gain <= 0.f) return;

        const double gap = Kind == ETDSoundKind::Combat ? CombatRepeatGap : Kind == ETDSoundKind::Warning ? WarningRepeatGap : 0.0;
        if (now - event.LastPlayed < std::max(gap, static_cast<double>(Cooldown))) return;

        // 호출한 쪽이 피치를 정했으면(GPT 글자 음계, Gemini 딩→링 5도) 음정이 의미가 있으므로 흔들지 않는다.
        const float variation = Kind == ETDSoundKind::Combat && Pitch == 1.f ? 1.f + std::uniform_real_distribution<float>{-CombatPitchSpread, CombatPitchSpread}(I.Random) : 1.f;
        const int index = I.PickClip(event);
        const Uint32 id = Engine::FSoundPlayer::PlayFile(event.Clips[index], Volume / 100.f * gain, engineKind, Pitch * variation);
        if (!id) return;   // 엔진 규칙(상한·우선순위)에 걸려 버려졌다.

        event.LastPlayed = now;
        event.LastClip = index;
        if (Kind == ETDSoundKind::UI) I.ActiveUI = id;
    }
}
