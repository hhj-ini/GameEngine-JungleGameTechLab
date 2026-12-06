/**
 * @file FFlowField.h
 * @brief 흐름장(flow field)입니다. 목표 하나에 대해 격자 칸마다 "어느 쪽으로 가면 되는지"를 미리 계산해 여러 유닛이 공유합니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "Core/Math/FBox.h"
#include "Core/Math/FVector.h"
#include "Core/Types.h"

#include <cstdint>
#include <functional>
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
         * @brief 바뀐 상자(예: 새 타워 자리) 안의 칸만 NavMesh 위인지 다시 보고, 거리·방향은 전체를 다시 계산합니다.
         * @details 칸 검사는 칸마다 경로 요청을 여러 번 하는 무거운 일이라 바뀐 곳만 합니다. 예: 1.6m 타워 + 여유 1m → 약 16칸.
         *          거리는 한 칸이 막혀도 그 뒤 먼 칸까지 바뀌므로 전체를 다시 퍼뜨립니다(칸마다 숫자 몇 개라 가볍습니다).
         * @return 바뀐 칸 수입니다. 흐름장이 아직 없으면 -1.
         */
        Int32 RefreshArea(const Engine::UWorld& World, const FBox& Area);

        /**
         * @brief 목표에서 아직 닿지 않은 칸의 거리 값입니다.
         */
        static constexpr std::uint16_t Unreached{0xFFFF};

        /**
         * @brief 2단계: 목표 칸에서 시작해 너비 우선 탐색으로 칸마다 "목표까지 몇 칸"을 매깁니다.
         * @details 상하좌우 4방향으로 한 칸에 1씩 늘립니다. 예: 목표 칸 0 → 바로 옆 1 → 그 옆 2.
         *          벽은 건너뛰므로 벽 너머 칸은 돌아가는 만큼 숫자가 커집니다. 목표에서 이어지지 않은 칸은 Unreached로 남습니다.
         *          목표 칸이 벽이면(예: 건물 중심) 가장 가까운 걸을 수 있는 칸을 목표로 씁니다.
         *          GoalArea를 주면 그 상자(+ AreaMargin) 안에 중심이 있는 걸을 수 있는 칸을 모두 목표(0)로 씁니다.
         *          예: 본진 상자 반폭 1.75m, 여백 1m → 본진에 맞닿은 둘레 칸이 모두 0. 적은 각자 가장 가까운 본진 가장자리로 갑니다.
         * @param[in] Goal 목표 월드 위치입니다. 높이는 쓰지 않습니다. GoalArea가 없거나 그 안에 걸을 수 있는 칸이 없을 때 씁니다.
         * @param[in] GoalArea 목표 영역(예: 본진 상자)입니다. nullptr이면 Goal 한 칸만 목표입니다.
         * @param[in] AreaMargin 목표 영역을 수평으로 이만큼(m) 넓혀 봅니다. 장애물 둘레의 NavMesh 구멍(약 0.35m)보다 커야 합니다.
         * @return 격자가 없거나 걸을 수 있는 칸이 없으면 false입니다.
         */
        bool BuildDistance(const FVector& Goal, const FBox* GoalArea = nullptr, float AreaMargin = 1.0f);

        /**
         * @brief 거리장을 숫자 그림으로 돌려줍니다. ToAscii와 같은 방향이고, 칸마다 3글자입니다. 벽은 '#', 닿지 않은 칸은 '?'입니다.
         */
        std::string DistanceToText() const;

        /**
         * @brief 화살표가 없는 칸(목표 칸, 벽, 닿지 않은 칸)의 방향 값입니다.
         */
        static constexpr Uint8 NoDirection{255};

        /**
         * @brief 3단계: 칸마다 8방향 이웃 중 거리가 가장 작은 쪽을 화살표로 저장합니다.
         * @details 예: 내 거리 5, 위 4, 오른쪽위 3이면 오른쪽위(대각선)를 고릅니다. 같으면 곧은 방향을 먼저 씁니다.
         *          대각선은 옆의 두 곧은 칸이 모두 걸을 수 있을 때만 씁니다. 하나라도 벽이면 화살표가 벽 모서리를 가로질러 유닛이 벽에 비비기 때문입니다.
         * @return 거리장이 없으면 false입니다.
         */
        bool BuildDirection();

        /**
         * @brief 월드 위치가 있는 칸의 화살표를 길이 1 수평 벡터로 돌려줍니다. 화살표가 없으면 (0,0,0)입니다. 4단계 이동에서 씁니다.
         */
        FVector GetDirection(const FVector& Location) const;

        /**
         * @brief 월드 위치가 있는 칸의 "목표까지 칸 수"입니다. 4단계에서 도착 판정에 씁니다. 거리장이 없으면 Unreached입니다.
         */
        std::uint16_t GetDistance(const FVector& Location) const;

        /**
         * @brief BuildDistance에 넘긴 목표 위치입니다. 이동 요청이 이 흐름장의 목표로 가는 것인지 가릴 때 씁니다.
         */
        const FVector& GetGoal() const { return mGoal; }

        /**
         * @brief BuildDistance에 넘긴 목표 영역(예: 본진 상자)입니다. 없었으면 nullptr입니다. 마지막 몇 걸음을 가장자리에 붙일 때 씁니다.
         */
        const FBox* GetGoalArea() const { return mHasGoalArea ? &mGoalArea : nullptr; }

        /**
         * @brief 방향장을 화살표 그림으로 돌려줍니다. ToAscii와 같은 방향(위 = +X, 오른쪽 = +Y)입니다. 목표 칸은 'G', 벽은 '#', 닿지 않은 칸은 '?'입니다.
         */
        std::string DirectionToText() const;

        /**
         * @brief 격자를 글자 그림으로 돌려줍니다. 윗줄이 +X(앞), 오른쪽이 +Y입니다. '.'은 걸을 수 있는 칸, '#'은 벽입니다.
         */
        std::string ToAscii() const;

        /**
         * @brief Index 칸의 화살표를 월드 기준으로 돌려줍니다. 5단계 화면 그리기에서 씁니다.
         * @param[out] OutStart 칸 중심입니다. 높이는 그 칸의 바닥 높이입니다.
         * @param[out] OutDirection 길이 1 수평 방향입니다. 예: '↗'이면 (0.707, 0.707, 0).
         * @return 화살표가 없는 칸(목표, 벽, 닿지 않은 칸)이면 false입니다.
         */
        bool GetArrow(Int32 Index, FVector& OutStart, FVector& OutDirection) const;

        Int32 GetCellCount() const { return mWidth * mHeight; }
        float GetCellSize() const { return mCellSize; }
        Int32 GetWidth() const { return mWidth; }
        Int32 GetHeight() const { return mHeight; }
        Int32 CountWalkable() const;

        /**
         * @brief 목표에서 이어진 칸 중 가장 먼 칸의 "목표까지 칸 수"입니다. 거리장이 없으면 0입니다.
         */
        std::uint16_t GetMaxDistance() const;

        /**
         * @brief 월드 위치가 격자 안이고, 걸을 수 있으며, 목표에서 이어진 칸이면 true입니다. 그때 바닥 높이를 OutGroundZ에 넣습니다.
         * @details 격자 밖이나 벽, 목표에서 끊긴 칸이면 false입니다. 스폰 자리를 정할 때 씁니다.
         */
        bool GetWalkableGround(const FVector& Location, float& OutGroundZ) const;

        /**
         * @brief 스폰 후보 칸을 모읍니다. 목표까지 MinDistance칸 이상이고, 둘레 Clearance칸이 모두 걸을 수 있으며 목표에서 이어진 칸입니다.
         * @details 한 무리가 벽에 끼지 않게 둘레가 트인 칸만 씁니다. 예: Clearance 2면 5×5칸이 모두 걸을 수 있어야 합니다.
         * @param[in] MinDistance 목표까지 최소 칸 수입니다. 아군 본진에서 먼 곳만 고르는 데 씁니다.
         * @param[in] Clearance 칸 둘레에서 걸을 수 있어야 하는 칸 수입니다.
         * @param[out] OutCells 칸 중심(XY)과 바닥 높이(Z)입니다.
         */
        void CollectOpenCells(std::uint16_t MinDistance, Int32 Clearance, std::vector<FVector>& OutCells) const;

        /**
         * @brief Center 둘레의 나선(해바라기 씨 배열)을 따라 걸을 수 있는 자리를 하나 찾습니다. 무리를 겹치지 않게 펼칠 때 씁니다.
         * @details Cursor번째 자리부터 보고, 벽이면 건너뛰어 다음 자리를 봅니다. 쓴 자리 다음 번호를 Cursor에 남깁니다.
         *          예: 간격 1.2m면 0번 자리는 중심, 1번은 중심에서 약 0.8m, 2번은 약 1.3m...
         * @param[in] Center 나선 중심 월드 위치입니다.
         * @param[in,out] Cursor 다음에 볼 자리 번호입니다.
         * @param[in] Spacing 이웃 자리 사이 간격(m)입니다.
         * @param[out] OutFoot 찾은 자리의 발 위치입니다(바닥 높이 포함).
         * @return 200자리 안에서 걸을 수 있는 자리를 못 찾으면 false입니다.
         */
        bool FindSpawnSlot(const FVector& Center, Int32& Cursor, float Spacing, FVector& OutFoot) const;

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
         * @brief 격자 그림 공통 틀입니다. 제목·좌표 안내 한 줄, 줄마다 앞에 X 눈금, 맨 아래 범례를 붙입니다. 칸 글자는 Cell이 정합니다.
         */
        std::string FormatGrid(const char* Title, const char* Legend, const std::function<std::string(size_t)>& Cell) const;

        /**
         * @brief 칸 중심이 NavMesh 위인지 봅니다. 위라면 OutZ에 그 바닥 높이를 넣습니다.
         */
        static bool IsWalkable(const Engine::UWorld& World, const FVector& Center, float MinZ, float MaxZ, float& OutZ);

        FVector mOrigin{};       ///< 격자 (0,0) 칸의 모서리(최소 X·Y)입니다.
        float mCellSize{1.0f};   ///< 칸 한 변(m)입니다.
        Int32 mWidth{};          ///< X 방향 칸 수입니다.
        Int32 mHeight{};         ///< Y 방향 칸 수입니다.
        float mProbeMinZ{};      ///< 바닥 높이를 찾는 범위(NavMesh 범위 상자의 Z)입니다. RefreshArea가 다시 씁니다.
        float mProbeMaxZ{};
        std::vector<Uint8> mCost{};    ///< 칸 비용입니다. 1 = 걸을 수 있음, WallCost = 벽. 인덱스 = Y × mWidth + X.
        std::vector<float> mGroundZ{}; ///< 걸을 수 있는 칸의 바닥 높이(m)입니다.
        std::vector<std::uint16_t> mDistance{}; ///< 2단계 결과: 목표까지 칸 수입니다. 닿지 않으면 Unreached.
        Int32 mGoalIndex{-1};          ///< 목표 칸의 인덱스입니다.
        FVector mGoal{};               ///< 목표 월드 위치입니다.
        FBox mGoalArea{};              ///< 목표 영역입니다. mHasGoalArea일 때만 씁니다.
        bool mHasGoalArea{};
        std::vector<Uint8> mDirection{}; ///< 3단계 결과: 칸마다 8방향 중 하나(0~7) 또는 NoDirection.
    };

}
