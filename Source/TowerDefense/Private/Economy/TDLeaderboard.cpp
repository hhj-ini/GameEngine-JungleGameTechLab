#include "TowerDefense/Economy/TDLeaderboard.h"

#include "Core/FAtomicFileWriter.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace TowerDefense {
    namespace {
        std::filesystem::path LeaderboardPath() {
            wchar_t* folder{};
            size_t size{};
            if (_wdupenv_s(&folder, &size, L"LOCALAPPDATA") || !folder)
                return {};
            const std::filesystem::path path{folder};
            std::free(folder);
            return path / "Macaw" / "TowerDefense" / "leaderboard.txt";
        }

        // 점수가 높을수록, 같으면 먼저 세운 기록일수록 앞에 둡니다.
        bool Ranks(const FTDLeaderboardEntry& a, const FTDLeaderboardEntry& b) {
            return a.Score != b.Score ? a.Score > b.Score : a.RecordedAt < b.RecordedAt;
        }
    } // namespace

    void FTDLeaderboard::Load() {
        mEntries.clear();
        const auto path{LeaderboardPath()};
        if (path.empty())
            return;
        std::ifstream input{path};
        Core::FString line;
        // 한 줄: 점수 승리 처치 웨이브 기록시각 맵경로
        while (std::getline(input, line)) {
            std::istringstream fields{line};
            FTDLeaderboardEntry entry;
            int victory{};
            if (!(fields >> entry.Score >> victory >> entry.Kills >> entry.Waves >> entry.RecordedAt))
                continue;
            fields >> std::ws;
            std::getline(fields, entry.Map);
            if (entry.Map.empty() || entry.Score < 0)
                continue;
            entry.Victory = victory != 0;
            mEntries.push_back(std::move(entry));
        }
        std::stable_sort(mEntries.begin(), mEntries.end(), Ranks);
        if (mEntries.size() > MaxEntries)
            mEntries.resize(MaxEntries);
    }

    Int32 FTDLeaderboard::Submit(const FTDLeaderboardEntry& Entry, bool& Saved) {
        Load();
        const auto at{std::upper_bound(mEntries.begin(), mEntries.end(), Entry, Ranks)};
        const size_t index{static_cast<size_t>(at - mEntries.begin())};
        mEntries.insert(at, Entry);

        // 이전처럼 맵별로 저장한 파일도 모든 맵을 합친 상위 MaxEntries개만 남깁니다.
        if (mEntries.size() > MaxEntries)
            mEntries.resize(MaxEntries);
        Saved = Save();
        return index < MaxEntries ? static_cast<Int32>(index + 1) : 0;
    }

    bool FTDLeaderboard::Save() const {
        Core::FAtomicFileWriter writer;
        Core::FString error;
        const auto path{LeaderboardPath()};
        if (path.empty() || !writer.Open(path, error))
            return false;
        auto& stream{writer.GetStream()};
        for (const auto& entry : mEntries) {
            stream << entry.Score << ' ' << (entry.Victory ? 1 : 0) << ' ' << entry.Kills << ' ' << entry.Waves << ' '
                   << entry.RecordedAt << ' ' << entry.Map << '\n';
        }
        return writer.Commit(error);
    }

}
