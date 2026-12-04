/**
 * @file FFlowField.h
 * @brief 흐름장(flow field)입니다. 목표 하나에 대해 격자 칸마다 "어느 쪽으로 가면 되는지"를 미리 계산해 여러 유닛이 공유합니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "Core/Math/FVector.h"
#include "Core/Types.h"

#include <cstdint>
#include <string>
#include <vector>

namespace Engine {
    class UWorld;
}

namespace TowerDefense {

    /**
     * @brief 흐름장입니다. (소유: B)
     * @details 언리얼 엔진에는 흐름장 기능이 없어서 직접 구현합니다. 계산은 3단계입니다.
     *          1) 격자: NavMesh 범위를 CellSize(m) 칸으로 나누고 칸마다 걸을 수 있는지(벽인지) 정합니다.  ← 지금 단계
     *          2) 거리장: 목표 칸에서 퍼져 나가며 칸마다 "목표까지 몇 칸"인지 매깁니다.
     *          3) 방향장: 칸마다 거리가 가장 작은 이웃 쪽을 화살표로 저장합니다.
     */
    class FFlowField {
    public:
        /**
         * @brief 벽 칸의 비용입니다. 걸을 수 있는 칸은 1입니다.
         */
        static constexpr Uint8 WallCost{255};

        /**
         * @brief 1단계: 월드의 NavMesh 범위를 덮는 격자를 만들고 칸마다 벽인지 정합니다.
         * @param[in] World NavMesh가 있는 월드입니다.
         * @param[in] CellSize 칸 한 변의 길이(m)입니다. 예: 1이면 20×36m 맵은 20×36 = 720칸.
         * @return NavMesh 범위가 없거나 칸이 하나도 없으면 false입니다.
         */
        bool BuildGrid(const Engine::UWorld& World, float CellSize);

        /**
         * @brief 목표에서 아직 닿지 않은 칸의 거리 값입니다.
         */
        static constexpr std::uint16_t Unreached{0xFFFF};

        /**
         * @brief 2단계: 목표 칸에서 시작해 너비 우선 탐색으로 칸마다 "목표까지 몇 칸"을 매깁니다.
         * @details 상하좌우 4방향으로 한 칸에 1씩 늘립니다. 예: 목표 칸 0 → 바로 옆 1 → 그 옆 2.
         *          벽은 건너뛰므로 벽 너머 칸은 돌아가는 만큼 숫자가 커집니다. 목표에서 이어지지 않은 칸은 Unreached로 남습니다.
         *          목표 칸이 벽이면(예: 건물 중심) 가장 가까운 걸을 수 있는 칸을 목표로 씁니다.
         * @param[in] Goal 목표 월드 위치입니다. 높이는 쓰지 않습니다.
         * @return 격자가 없거나 걸을 수 있는 칸이 없으면 false입니다.
         */
        bool BuildDistance(const FVector& Goal);

        /**
         * @brief 거리장을 숫자 그림으로 돌려줍니다. ToAscii와 같은 방향이고, 칸마다 3글자입니다. 벽은 '#', 닿지 않은 칸은 '?'입니다.
         */
        std::string DistanceToText() const;

        /**
         * @brief 격자를 글자 그림으로 돌려줍니다. 윗줄이 +X(앞), 오른쪽이 +Y입니다. '.'은 걸을 수 있는 칸, '#'은 벽입니다.
         */
        std::string ToAscii() const;

        Int32 GetWidth() const { return mWidth; }
        Int32 GetHeight() const { return mHeight; }
        Int32 CountWalkable() const;

    private:
        /**
         * @brief 칸 (X칸, Y칸)의 중심 월드 좌표입니다. 높이(z)는 0입니다.
         */
        FVector GetCellCenter(Int32 CellX, Int32 CellY) const;

        /**
         * @brief 월드 위치가 들어 있는 칸의 인덱스입니다. 격자 밖이면 가장 가까운 가장자리 칸으로 붙입니다.
         */
        Int32 WorldToIndex(const FVector& Location) const;

        /**
         * @brief 칸 중심이 NavMesh 위인지 봅니다. 위라면 OutZ에 그 바닥 높이를 넣습니다.
         */
        static bool IsWalkable(const Engine::UWorld& World, const FVector& Center, float MinZ, float MaxZ, float& OutZ);

        FVector mOrigin{};       ///< 격자 (0,0) 칸의 모서리(최소 X·Y)입니다.
        float mCellSize{1.0f};   ///< 칸 한 변(m)입니다.
        Int32 mWidth{};          ///< X 방향 칸 수입니다.
        Int32 mHeight{};         ///< Y 방향 칸 수입니다.
        std::vector<Uint8> mCost{};    ///< 칸 비용입니다. 1 = 걸을 수 있음, WallCost = 벽. 인덱스 = Y × mWidth + X.
        std::vector<float> mGroundZ{}; ///< 걸을 수 있는 칸의 바닥 높이(m)입니다.
        std::vector<std::uint16_t> mDistance{}; ///< 2단계 결과: 목표까지 칸 수입니다. 닿지 않으면 Unreached.
        Int32 mGoalIndex{-1};          ///< 목표 칸의 인덱스입니다.
    };

}
