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
#include <functional>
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

        /**
         * @brief 8방향 표입니다. 칸 좌표로 (X칸 변화, Y칸 변화)이고, 곧은 방향 4개를 먼저 둡니다(같은 거리면 곧은 쪽을 고르려고).
         *        그림(위 = +X, 오른쪽 = +Y)에서 보이는 화살표도 같이 적습니다.
         */
        struct FStep {
            Int32 X;
            Int32 Y;
            const char* Arrow;
        };

        constexpr FStep Steps[8]{
            {1, 0, "↑"}, {0, 1, "→"}, {-1, 0, "↓"}, {0, -1, "←"},
            {1, 1, "↗"}, {-1, 1, "↘"}, {-1, -1, "↙"}, {1, -1, "↖"},
        };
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

        mProbeMinZ = Minimum.z;
        mProbeMaxZ = Maximum.z;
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

    Int32 TowerDefense::FFlowField::RefreshArea(const Engine::UWorld& World, const FBox& Area) {
        if (mCost.empty()) {
            return -1;
        }

        // 1) 상자에 1m 여유를 둡니다. NavMesh는 장애물 둘레를 몸 반지름만큼 더 깎으므로 상자 바로 바깥 칸도 바뀔 수 있습니다.
        //    예: 타워 상자 X 10~11.6 → 9~12.6, 칸 크기 1m → X 칸 4개.
        constexpr float Margin{1.0f};
        const Int32 MinIndex{WorldToIndex(Area.mMinimum - FVector{Margin, Margin, 0.0f})};
        const Int32 MaxIndex{WorldToIndex(Area.mMaximum + FVector{Margin, Margin, 0.0f})};
        const Int32 MinX{MinIndex % mWidth}, MinY{MinIndex / mWidth};
        const Int32 MaxX{MaxIndex % mWidth}, MaxY{MaxIndex / mWidth};

        // 2) 그 칸들만 다시 검사합니다(BuildGrid와 같은 판정).
        Int32 Changed{};
        for (Int32 CellY{MinY}; CellY <= MaxY; ++CellY) {
            for (Int32 CellX{MinX}; CellX <= MaxX; ++CellX) {
                const size_t Index{static_cast<size_t>(CellY) * mWidth + CellX};
                float GroundZ{};
                const Uint8 Cost{IsWalkable(World, GetCellCenter(CellX, CellY), mProbeMinZ, mProbeMaxZ, GroundZ) ? Uint8{1} : WallCost};
                if (Cost != mCost[Index]) {
                    ++Changed;
                }
                mCost[Index] = Cost;
                mGroundZ[Index] = Cost == WallCost ? 0.0f : GroundZ;
            }
        }

        // 3) 바뀐 칸이 없으면 거리·방향도 그대로입니다.
        if (Changed == 0) {
            return 0;
        }

        // 4) 거리·방향은 전체를 다시 계산합니다. 목표 상자는 복사해서 넘깁니다(BuildDistance가 같은 멤버에 다시 씁니다).
        const FVector Goal{mGoal};
        const bool HasArea{mHasGoalArea};
        const FBox GoalArea{mGoalArea};
        if (!BuildDistance(Goal, HasArea ? &GoalArea : nullptr) || !BuildDirection()) {
            return -1;
        }
        return Changed;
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

    bool TowerDefense::FFlowField::BuildDistance(const FVector& Goal, const FBox* GoalArea, float AreaMargin) {
        if (mCost.empty()) {
            return false;
        }

        // 목표 칸을 정합니다. 목표가 벽 칸이면(예: 본진 상자 안) 가장 가까운 걸을 수 있는 칸으로 옮깁니다.
        mGoal = Goal;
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
        std::deque<Int32> Queue{};

        // 목표 영역이 있으면 그 둘레의 걸을 수 있는 칸을 모두 0으로 시작합니다(출발점이 여럿인 BFS).
        // 예: 본진 상자 X −5.75~−2.25, 여백 1 → 중심 X가 −6.75~−1.25 안인 칸. 상자 안 칸은 벽이라 빠지고 둘레 칸만 남습니다.
        mHasGoalArea = GoalArea != nullptr;

        if (GoalArea != nullptr) {
            mGoalArea = *GoalArea;

            for (Int32 Index{}; Index < static_cast<Int32>(mCost.size()); ++Index) {
                const FVector Center{GetCellCenter(Index % mWidth, Index / mWidth)};

                if (mCost[Index] != WallCost && Center.x >= GoalArea->mMinimum.x - AreaMargin && Center.x <= GoalArea->mMaximum.x + AreaMargin
                    && Center.y >= GoalArea->mMinimum.y - AreaMargin && Center.y <= GoalArea->mMaximum.y + AreaMargin) {
                    mDistance[Index] = 0;
                    Queue.push_back(Index);
                }
            }
        }

        // 영역이 없거나 영역 둘레에 걸을 수 있는 칸이 없으면 목표 한 칸에서 시작합니다.
        if (Queue.empty()) {
            mDistance[mGoalIndex] = 0;
            Queue.push_back(mGoalIndex);
        }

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

    bool TowerDefense::FFlowField::BuildDirection() {
        if (mDistance.size() != mCost.size()) {
            return false;
        }

        mDirection.assign(mCost.size(), NoDirection);

        // (X, Y) 칸이 격자 안이고 걸을 수 있는지입니다.
        const auto IsOpen{[this](Int32 X, Int32 Y) {
            return X >= 0 && X < mWidth && Y >= 0 && Y < mHeight && mCost[static_cast<size_t>(Y) * mWidth + X] != WallCost;
        }};

        for (Int32 Index{}; Index < static_cast<Int32>(mCost.size()); ++Index) {
            // 벽, 목표에서 닿지 않은 칸, 목표 칸(거리 0)은 화살표가 없습니다.
            if (mDistance[Index] == Unreached || mDistance[Index] == 0) {
                continue;
            }

            const Int32 CellX{Index % mWidth};
            const Int32 CellY{Index / mWidth};
            std::uint16_t Best{mDistance[Index]};

            for (Uint8 Step{}; Step < 8; ++Step) {
                const Int32 NextX{CellX + Steps[Step].X};
                const Int32 NextY{CellY + Steps[Step].Y};

                if (!IsOpen(NextX, NextY)) {
                    continue;
                }

                // 대각선이면 옆의 곧은 두 칸이 모두 열려 있어야 합니다. 예: ↗로 가려면 ↑칸과 →칸이 둘 다 벽이 아니어야 함.
                const bool IsDiagonal{Steps[Step].X != 0 && Steps[Step].Y != 0};

                if (IsDiagonal && (!IsOpen(CellX + Steps[Step].X, CellY) || !IsOpen(CellX, CellY + Steps[Step].Y))) {
                    continue;
                }

                // 더 작을 때만 바꿉니다(같으면 앞에 있는 곧은 방향 유지).
                const std::uint16_t NextDistance{mDistance[static_cast<size_t>(NextY) * mWidth + NextX]};

                if (NextDistance < Best) {
                    Best = NextDistance;
                    mDirection[Index] = Step;
                }
            }
        }

        return true;
    }

    std::uint16_t TowerDefense::FFlowField::GetDistance(const FVector& Location) const {
        return mDistance.empty() ? Unreached : mDistance[static_cast<size_t>(WorldToIndex(Location))];
    }

    FVector TowerDefense::FFlowField::GetDirection(const FVector& Location) const {
        if (mDirection.empty()) {
            return {};
        }

        const Uint8 Step{mDirection[WorldToIndex(Location)]};

        if (Step == NoDirection) {
            return {};
        }

        // 칸 좌표 변화가 곧 월드 X·Y 방향입니다. 대각선은 길이가 √2라서 1로 맞춥니다.
        return FVector{static_cast<float>(Steps[Step].X), static_cast<float>(Steps[Step].Y), 0.0f}.Normalized();
    }

    std::string TowerDefense::FFlowField::DirectionToText() const {
        // 칸마다 같은 폭의 기호만 씁니다(화살표·■·★·· 모두 같은 종류라 글꼴이 넓게 그려도 줄이 안 어긋남). 칸 사이에 한 칸씩 띄웁니다.
        return FormatGrid("방향장", "■ 벽   ★ 목표   · 못 감   화살표 = 가야 할 쪽", [this](size_t Index) -> std::string {
            if (mCost[Index] == WallCost) {
                return "■ ";
            }
            if (static_cast<Int32>(Index) == mGoalIndex) {
                return "★ ";
            }
            if (mDirection.empty() || mDirection[Index] == NoDirection) {
                return "· ";
            }
            return std::string{Steps[mDirection[Index]].Arrow} + " ";
        });
    }

    std::string TowerDefense::FFlowField::FormatGrid(const char* Title, const char* Legend, const std::function<std::string(size_t)>& Cell) const {
        char Line[160]{};
        std::snprintf(Line, sizeof(Line), "\n%s %dx%d칸 (1칸 = %.1fm)   위 = +X, 오른쪽 = +Y (왼쪽 끝 Y = %.0f, 오른쪽 끝 Y = %.0f)\n", Title, mWidth, mHeight,
            mCellSize, mOrigin.y, mOrigin.y + mHeight * mCellSize);
        std::string Text{Line};

        // 줄 앞에 그 줄의 X(칸 아래쪽 경계, m)를 붙입니다. 예: " -2 | → → ★ ← ←"
        for (Int32 CellX{mWidth - 1}; CellX >= 0; --CellX) {
            std::snprintf(Line, sizeof(Line), "X%4.0f | ", mOrigin.x + CellX * mCellSize);
            Text += Line;

            for (Int32 CellY{}; CellY < mHeight; ++CellY) {
                Text += Cell(static_cast<size_t>(CellY) * mWidth + CellX);
            }
            Text += '\n';
        }

        Text += "        ";
        Text += Legend;
        Text += '\n';
        return Text;
    }

    Int32 TowerDefense::FFlowField::WorldToIndex(const FVector& Location) const {
        const Int32 CellX{std::clamp(static_cast<Int32>(std::floor((Location.x - mOrigin.x) / mCellSize)), 0, mWidth - 1)};
        const Int32 CellY{std::clamp(static_cast<Int32>(std::floor((Location.y - mOrigin.y) / mCellSize)), 0, mHeight - 1)};
        return CellY * mWidth + CellX;
    }

    std::string TowerDefense::FFlowField::DistanceToText() const {
        return FormatGrid("거리장", "숫자 = 목표까지 칸 수   # 벽   ? 못 감", [this](size_t Index) -> std::string {
            char Buffer[8]{};

            if (mCost[Index] == WallCost) {
                std::snprintf(Buffer, sizeof(Buffer), "  #");
            } else if (mDistance.empty() || mDistance[Index] == Unreached) {
                std::snprintf(Buffer, sizeof(Buffer), "  ?");
            } else {
                std::snprintf(Buffer, sizeof(Buffer), "%3u", static_cast<unsigned>(mDistance[Index]));
            }
            return Buffer;
        });
    }

    bool TowerDefense::FFlowField::GetArrow(Int32 Index, FVector& OutStart, FVector& OutDirection) const {
        if (Index < 0 || Index >= GetCellCount() || mDirection.empty() || mDirection[Index] == NoDirection) {
            return false;
        }

        // 인덱스 = Y × 가로칸수 + X 이므로 거꾸로 X = 나머지, Y = 몫입니다. 예: 가로 20칸, 인덱스 45 → X 5, Y 2.
        const FStep& Step{Steps[mDirection[Index]]};
        OutStart = GetCellCenter(Index % mWidth, Index / mWidth);
        OutStart.z = mGroundZ[Index];
        OutDirection = FVector{static_cast<float>(Step.X), static_cast<float>(Step.Y), 0.0f}.Normalized();
        return true;
    }

    FVector TowerDefense::FFlowField::GetCellCenter(Int32 CellX, Int32 CellY) const {
        return {mOrigin.x + (CellX + 0.5f) * mCellSize, mOrigin.y + (CellY + 0.5f) * mCellSize, 0.0f};
    }

    Int32 TowerDefense::FFlowField::CountWalkable() const {
        return static_cast<Int32>(std::count(mCost.begin(), mCost.end(), Uint8{1}));
    }

    std::uint16_t TowerDefense::FFlowField::GetMaxDistance() const {
        std::uint16_t Max{};

        for (const std::uint16_t Distance : mDistance) {
            if (Distance != Unreached) {
                Max = std::max(Max, Distance);
            }
        }

        return Max;
    }

    bool TowerDefense::FFlowField::GetWalkableGround(const FVector& Location, float& OutGroundZ) const {
        if (mDistance.empty()) {
            return false;
        }

        // WorldToIndex는 격자 밖을 가장자리 칸으로 붙이므로, 밖인지 먼저 직접 봅니다.
        const float LocalX{(Location.x - mOrigin.x) / mCellSize};
        const float LocalY{(Location.y - mOrigin.y) / mCellSize};

        if (LocalX < 0.0f || LocalY < 0.0f || LocalX >= static_cast<float>(mWidth) || LocalY >= static_cast<float>(mHeight)) {
            return false;
        }

        const size_t Index{static_cast<size_t>(WorldToIndex(Location))};

        if (mCost[Index] == WallCost || mDistance[Index] == Unreached) {
            return false;
        }

        OutGroundZ = mGroundZ[Index];
        return true;
    }

    void TowerDefense::FFlowField::CollectOpenCells(std::uint16_t MinDistance, Int32 Clearance, std::vector<FVector>& OutCells) const {
        OutCells.clear();

        if (mDistance.empty()) {
            return;
        }

        for (Int32 CellY{Clearance}; CellY < mHeight - Clearance; ++CellY) {
            for (Int32 CellX{Clearance}; CellX < mWidth - Clearance; ++CellX) {
                const size_t Index{static_cast<size_t>(CellY) * mWidth + CellX};

                if (mCost[Index] == WallCost || mDistance[Index] == Unreached || mDistance[Index] < MinDistance) {
                    continue;
                }

                // 둘레 (2×Clearance+1)² 칸이 모두 걸을 수 있고 목표에서 이어져 있어야 합니다.
                bool Open{true};

                for (Int32 OffsetY{-Clearance}; OffsetY <= Clearance && Open; ++OffsetY) {
                    for (Int32 OffsetX{-Clearance}; OffsetX <= Clearance; ++OffsetX) {
                        const size_t Neighbor{static_cast<size_t>(CellY + OffsetY) * mWidth + (CellX + OffsetX)};

                        if (mCost[Neighbor] == WallCost || mDistance[Neighbor] == Unreached) {
                            Open = false;
                            break;
                        }
                    }
                }

                if (Open) {
                    FVector Center{GetCellCenter(CellX, CellY)};
                    Center.z = mGroundZ[Index];
                    OutCells.push_back(Center);
                }
            }
        }
    }

    bool TowerDefense::FFlowField::FindSpawnSlot(const FVector& Center, Int32& Cursor, float Spacing, FVector& OutFoot) const {
        // 해바라기 씨 배열: i번째 자리는 반지름 간격×√(i+0.5), 각도 i×황금각(약 137.5°)입니다. 어느 자리도 거의 겹치지 않고 고르게 퍼집니다.
        constexpr float GoldenAngle{2.39996323f};
        constexpr Int32 MaxTries{200};

        for (Int32 Tries{}; Tries < MaxTries; ++Tries) {
            const Int32 Slot{Cursor++};
            const float Radius{Spacing * std::sqrt(static_cast<float>(Slot) + 0.5f)};
            const float Angle{static_cast<float>(Slot) * GoldenAngle};
            const FVector Candidate{Center.x + Radius * std::cos(Angle), Center.y + Radius * std::sin(Angle), Center.z};
            float GroundZ{};

            if (GetWalkableGround(Candidate, GroundZ)) {
                OutFoot = {Candidate.x, Candidate.y, GroundZ};
                return true;
            }
        }

        return false;
    }

    std::string TowerDefense::FFlowField::ToAscii() const {
        return FormatGrid("격자", ". 걸을 수 있음   # 벽", [this](size_t Index) -> std::string {
            return mCost[Index] == WallCost ? "# " : ". ";
        });
    }

}
