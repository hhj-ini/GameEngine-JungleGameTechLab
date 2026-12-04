/**
 * @file FFlowField.cpp
 * @brief 흐름장의 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Units/FFlowField.h"
#include "Core/Math/FBox.h"
#include "Engine/Navigation/NavigationPath.h"
#include "Engine/Navigation/UNavigationSystem.h"
#include "Engine/UWorld.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <limits>

namespace TowerDefense {

    namespace {
        /**
         * @brief 칸 중심을 NavMesh에 투영했을 때 수평으로 이만큼(m) 안에 떨어져야 그 칸을 "걸을 수 있음"으로 칩니다.
         * @details 엔진 경로 요청은 점을 수평 0.7m까지 끌어다 붙여 줍니다. 그대로 쓰면 벽 바로 옆 칸까지 걸을 수 있다고 나오므로 더 좁게 봅니다.
         */
        constexpr float MaxProjectionOffset{0.25f};

        /**
         * @brief 바닥 높이를 찾을 때 위에서 아래로 이 간격(m)으로 내려가며 시험합니다. 엔진이 위아래 0.45m까지 찾아 주므로 그보다 작게 둡니다.
         */
        constexpr float HeightProbeStep{0.4f};
    }

    bool TowerDefense::FFlowField::BuildGrid(const Engine::UWorld& World, float CellSize) {
        const auto* Navigation{World.GetSubsystem<Engine::UNavigationSystem>()};

        if (Navigation == nullptr || CellSize <= 0.0f) {
            return false;
        }

        // NavMesh 범위 상자들을 하나로 합칩니다. 예: Test_B는 X −10~10, Y −18~18, Z −1.5~3.5.
        const auto Bounds{Navigation->GetNavigationBounds()};

        if (Bounds.empty()) {
            return false;
        }

        FVector Minimum{Bounds[0].mMinimum};
        FVector Maximum{Bounds[0].mMaximum};

        for (const FBox& Box : Bounds) {
            Minimum = {std::min(Minimum.x, Box.mMinimum.x), std::min(Minimum.y, Box.mMinimum.y), std::min(Minimum.z, Box.mMinimum.z)};
            Maximum = {std::max(Maximum.x, Box.mMaximum.x), std::max(Maximum.y, Box.mMaximum.y), std::max(Maximum.z, Box.mMaximum.z)};
        }

        mOrigin = {Minimum.x, Minimum.y, 0.0f};
        mCellSize = CellSize;
        mWidth = static_cast<Int32>(std::ceil((Maximum.x - Minimum.x) / CellSize));
        mHeight = static_cast<Int32>(std::ceil((Maximum.y - Minimum.y) / CellSize));

        if (mWidth <= 0 || mHeight <= 0) {
            return false;
        }

        mCost.assign(static_cast<size_t>(mWidth) * mHeight, WallCost);
        mGroundZ.assign(mCost.size(), 0.0f);

        // 칸마다 중심이 NavMesh 위인지 봅니다. 위면 비용 1, 아니면 벽(255)으로 둡니다.
        for (Int32 CellY{}; CellY < mHeight; ++CellY) {
            for (Int32 CellX{}; CellX < mWidth; ++CellX) {
                const size_t Index{static_cast<size_t>(CellY) * mWidth + CellX};
                float GroundZ{};

                if (IsWalkable(World, GetCellCenter(CellX, CellY), Minimum.z, Maximum.z, GroundZ)) {
                    mCost[Index] = 1;
                    mGroundZ[Index] = GroundZ;
                }
            }
        }

        return true;
    }

    bool TowerDefense::FFlowField::IsWalkable(const Engine::UWorld& World, const FVector& Center, float MinZ, float MaxZ, float& OutZ) {
        const auto* Navigation{World.GetSubsystem<Engine::UNavigationSystem>()};

        // 바닥 높이를 모르므로 범위 위에서부터 0.4m씩 내려가며 시험합니다. 처음 붙는 높이가 그 칸의 가장 위 바닥입니다(경사·언덕도 됨).
        for (float Z{MaxZ}; Z >= MinZ; Z -= HeightProbeStep) {
            const FVector Probe{Center.x, Center.y, Z};

            // 엔진에 "점이 NavMesh 위인가" 함수가 없어서, 제자리로 가는 경로를 요청해 시작점이 어디로 붙는지 봅니다.
            const Engine::FNavigationPath Path{Navigation->FindPath(Probe, Probe)};

            if (Path.mStatus != Engine::ENavigationPathStatus::Complete || Path.mPoints.empty()) {
                continue;
            }

            FVector Offset{Path.mPoints[0] - Probe};
            Offset.z = 0.0f;

            if (Offset.Length() <= MaxProjectionOffset) {
                OutZ = Path.mPoints[0].z;
                return true;
            }
            return false;   // 이 높이에서 NavMesh를 찾았지만 칸 중심에서 멀리 붙었습니다 → 벽 옆이나 장애물 안.
        }

        return false;
    }

    bool TowerDefense::FFlowField::BuildDistance(const FVector& Goal) {
        if (mCost.empty()) {
            return false;
        }

        // 목표 칸을 정합니다. 목표가 벽 칸이면(예: 본진 상자 안) 가장 가까운 걸을 수 있는 칸으로 옮깁니다.
        mGoalIndex = WorldToIndex(Goal);

        if (mCost[mGoalIndex] == WallCost) {
            float Best{std::numeric_limits<float>::max()};
            Int32 BestIndex{-1};

            for (Int32 Index{}; Index < static_cast<Int32>(mCost.size()); ++Index) {
                if (mCost[Index] == WallCost) {
                    continue;
                }

                FVector Offset{GetCellCenter(Index % mWidth, Index / mWidth) - Goal};
                Offset.z = 0.0f;

                if (Offset.LengthSquared() < Best) {
                    Best = Offset.LengthSquared();
                    BestIndex = Index;
                }
            }

            if (BestIndex < 0) {
                return false;
            }
            mGoalIndex = BestIndex;
        }

        // 너비 우선 탐색(BFS): 줄(큐)에서 칸을 하나 꺼내, 아직 안 간 이웃에 "내 거리 + 1"을 적고 줄 뒤에 넣습니다.
        // 줄은 거리 순서대로 차므로(0들 → 1들 → 2들 …) 처음 적힌 값이 곧 가장 짧은 거리입니다.
        mDistance.assign(mCost.size(), Unreached);
        mDistance[mGoalIndex] = 0;

        std::deque<Int32> Queue{mGoalIndex};
        constexpr Int32 OffsetX[]{1, -1, 0, 0};
        constexpr Int32 OffsetY[]{0, 0, 1, -1};

        while (!Queue.empty()) {
            const Int32 Index{Queue.front()};
            Queue.pop_front();

            const Int32 CellX{Index % mWidth};
            const Int32 CellY{Index / mWidth};

            for (Int32 Direction{}; Direction < 4; ++Direction) {
                const Int32 NextX{CellX + OffsetX[Direction]};
                const Int32 NextY{CellY + OffsetY[Direction]};

                if (NextX < 0 || NextX >= mWidth || NextY < 0 || NextY >= mHeight) {
                    continue;
                }

                const Int32 Next{NextY * mWidth + NextX};

                // 벽이거나 이미 거리가 적힌 칸은 건너뜁니다.
                if (mCost[Next] == WallCost || mDistance[Next] != Unreached) {
                    continue;
                }

                mDistance[Next] = static_cast<std::uint16_t>(mDistance[Index] + 1);
                Queue.push_back(Next);
            }
        }

        return true;
    }

    Int32 TowerDefense::FFlowField::WorldToIndex(const FVector& Location) const {
        const Int32 CellX{std::clamp(static_cast<Int32>(std::floor((Location.x - mOrigin.x) / mCellSize)), 0, mWidth - 1)};
        const Int32 CellY{std::clamp(static_cast<Int32>(std::floor((Location.y - mOrigin.y) / mCellSize)), 0, mHeight - 1)};
        return CellY * mWidth + CellX;
    }

    std::string TowerDefense::FFlowField::DistanceToText() const {
        std::string Text;

        for (Int32 CellX{mWidth - 1}; CellX >= 0; --CellX) {
            for (Int32 CellY{}; CellY < mHeight; ++CellY) {
                const size_t Index{static_cast<size_t>(CellY) * mWidth + CellX};
                char Buffer[8]{};

                if (mCost[Index] == WallCost) {
                    std::snprintf(Buffer, sizeof(Buffer), "  #");
                } else if (mDistance.empty() || mDistance[Index] == Unreached) {
                    std::snprintf(Buffer, sizeof(Buffer), "  ?");
                } else {
                    std::snprintf(Buffer, sizeof(Buffer), "%3u", static_cast<unsigned>(mDistance[Index]));
                }
                Text += Buffer;
            }
            Text += '\n';
        }
        return Text;
    }

    FVector TowerDefense::FFlowField::GetCellCenter(Int32 CellX, Int32 CellY) const {
        return {mOrigin.x + (CellX + 0.5f) * mCellSize, mOrigin.y + (CellY + 0.5f) * mCellSize, 0.0f};
    }

    Int32 TowerDefense::FFlowField::CountWalkable() const {
        return static_cast<Int32>(std::count(mCost.begin(), mCost.end(), Uint8{1}));
    }

    std::string TowerDefense::FFlowField::ToAscii() const {
        std::string Text;

        // 위에서 내려다본 그림: 윗줄이 X가 가장 큰 줄(앞), 왼쪽 열이 Y가 가장 작은 쪽입니다.
        for (Int32 CellX{mWidth - 1}; CellX >= 0; --CellX) {
            for (Int32 CellY{}; CellY < mHeight; ++CellY) {
                Text += mCost[static_cast<size_t>(CellY) * mWidth + CellX] == WallCost ? '#' : '.';
            }
            Text += '\n';
        }
        return Text;
    }

}
