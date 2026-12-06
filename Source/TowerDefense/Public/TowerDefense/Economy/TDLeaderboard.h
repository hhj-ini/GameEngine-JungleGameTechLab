/**
 * @file TDLeaderboard.h
 * @brief 한 판의 점수를 모든 맵을 합친 상위 기록으로 남기는 로컬 리더보드입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "Core/Types.h"

#include <cstdint>

namespace TowerDefense {

    /** @brief 결과 화면과 같은 점수 공식입니다. 적 일반 유닛 처치 × 10 + 완료 웨이브 × 100 + 승리 시 500. */
    inline constexpr Int32 ComputeMatchScore(Int32 Kills, Int32 Waves, bool Victory) {
        return Kills * 10 + Waves * 100 + (Victory ? 500 : 0);
    }

    /** @brief 리더보드의 한 줄입니다. RecordedAt은 기록한 시각(유닉스 초)이고 같은 판을 가리키는 식별자로도 씁니다. */
    struct FTDLeaderboardEntry {
        Int32 Score{};
        bool Victory{};
        Int32 Kills{};
        Int32 Waves{};
        std::int64_t RecordedAt{};
        Core::FString Map{}; ///< 기록한 장면의 콘텐츠 상대 경로입니다. 예) "Maps/MapGame.masset"
    };

    /**
     * @brief %LOCALAPPDATA%/Macaw/TowerDefense/leaderboard.txt에 모든 맵을 합쳐 상위 MaxEntries개의 기록을 보관합니다.
     * @details 에디터 PIE와 게임 실행 파일이 같은 파일을 씁니다. 같은 점수면 먼저 세운 기록이 위에 남습니다.
     */
    class FTDLeaderboard {
    public:
        static constexpr size_t MaxEntries{10};

        /** @brief 파일에서 기록을 다시 읽습니다. 파일이 없으면 빈 리더보드입니다. */
        void Load();

        /**
         * @brief 기록을 넣고 파일에 저장합니다.
         * @return 전체 순위(1부터)입니다. 상위에 들지 못했으면 0입니다.
         * @param[out] Saved 파일 저장에 성공했는지 돌려줍니다.
         */
        Int32 Submit(const FTDLeaderboardEntry& Entry, bool& Saved);

        /** @brief 기록을 높은 순서로 돌려줍니다. */
        const Core::TArray<FTDLeaderboardEntry>& GetEntries() const { return mEntries; }

    private:
        bool Save() const;
        Core::TArray<FTDLeaderboardEntry> mEntries{};
    };

}
