/**
 * @file AFogOfWar.cpp
 * @brief 전장의 안개(시야) 시스템의 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Fog/AFogOfWar.h"
#include "TowerDefense/Combat/ATDTower.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Economy/ATDBase.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Units/ATDUnit.h"
#include "Asset/FMeshData.h"
#include "Asset/UTexture2D.h"
#include "Core/Log/Log.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/Component/UPrimitiveComponent.h"
#include "Engine/FFogOfWarSceneProxy.h"
#include "Engine/FSceneInterface.h"
#include "Engine/Landscape/FLandscapeHeightmapRegion.h"
#include "Engine/Landscape/ULandscapeComponent.h"
#include "Engine/ULevel.h"
#include "Engine/UWorld.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace TowerDefense {

    namespace {
        constexpr float NoHeight{-1.0e9f};
    }

    TowerDefense::AFogOfWar::AFogOfWar() = default;

    TowerDefense::AFogOfWar::~AFogOfWar() = default;

    void TowerDefense::AFogOfWar::BeginPlay() {
        Engine::AActor::BeginPlay();

        if (!mEnabled || !BuildHeightGrid()) {
            return;
        }

        mReady = true;

        if (TowerDefense::ATDGameMode* GameMode{TowerDefense::ATDGameMode::Get(this)}) {
            GameMode->SetFogOfWar(this);
        }

        // 개발자 단축키로 이미 꺼 둔 채 시작했다면 안개를 올리지 않습니다.
        if (mSuspended) {
            return;
        }

        UpdateVision();

        // 첫 화면부터 목표 밝기로 시작해 어둡게 번지는 장면이 보이지 않게 합니다.
        for (Index_t Index{}; Index < mLevels.size(); ++Index) {
            mLevels[Index] = GetTargetLevel(Index);
        }

        BlendMask(0.0f);
        PushToScene();
        UpdateEnemyVisibility();
    }

    void TowerDefense::AFogOfWar::EndPlay() {
        RestoreHiddenActors();

        if (TowerDefense::ATDGameMode* GameMode{TowerDefense::ATDGameMode::Get(this)}; GameMode != nullptr && GameMode->GetFogOfWar() == this) {
            GameMode->SetFogOfWar(nullptr);
        }

        if (mReady && GetWorld() != nullptr && GetWorld()->GetScene() != nullptr) {
            GetWorld()->GetScene()->ClearFogOfWar();
        }

        mReady = false;
        Engine::AActor::EndPlay();
    }

    bool TowerDefense::AFogOfWar::BuildHeightGrid() {
        const Engine::UWorld* World{GetWorld()};

        if (World == nullptr || mCellSize < 0.25f) {
            return false;
        }

        Core::TArray<Engine::ULandscapeComponent*> Tiles{};
        FVector Minimum{std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), 0.0f};
        FVector Maximum{std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(), 0.0f};

        for (const Engine::ULevel* Level : World->GetActiveLevels()) {
            for (const auto& Actor : Level->GetActors()) {
                if (Actor == nullptr || Actor->IsPendingDestroy()) {
                    continue;
                }

                for (const auto& Component : Actor->GetComponents()) {
                    auto* Tile{CoreUObject::Cast<Engine::ULandscapeComponent>(Component.get())};

                    if (Tile == nullptr) {
                        continue;
                    }

                    const FBox Bounds{Tile->GetWorldBounds()};
                    Minimum.x = std::min(Minimum.x, Bounds.mMinimum.x);
                    Minimum.y = std::min(Minimum.y, Bounds.mMinimum.y);
                    Maximum.x = std::max(Maximum.x, Bounds.mMaximum.x);
                    Maximum.y = std::max(Maximum.y, Bounds.mMaximum.y);
                    Tiles.push_back(Tile);
                }
            }
        }

        if (Tiles.empty() || Maximum.x <= Minimum.x || Maximum.y <= Minimum.y) {
            UE_LOG(LogTemp, Warning, "[Fog] No landscape tiles found; fog of war is disabled.");
            return false;
        }

        mOrigin = {Minimum.x, Minimum.y};
        mWidth = std::max(1, static_cast<Int32>(std::ceil((Maximum.x - Minimum.x) / mCellSize)));
        mHeight = std::max(1, static_cast<Int32>(std::ceil((Maximum.y - Minimum.y) / mCellSize)));

        const Index_t CellCount{static_cast<Index_t>(mWidth) * static_cast<Index_t>(mHeight)};
        mCellHeights.assign(CellCount, NoHeight);

        // 정점마다 월드 높이를 셀에 기록합니다. 셀 안의 가장 높은 정점이 그 셀의 지대 높이입니다.
        for (Engine::ULandscapeComponent* Tile : Tiles) {
            const auto& Region{Tile->GetHeightmapRegion()};
            const auto* Texture{Region.mTexture.Get()};

            if (Texture == nullptr || Region.mSamplesPerSide == 0u) {
                continue;
            }

            const FMatrix Matrix{Tile->GetWorldMatrix()};
            const auto& Positions{Tile->GetMeshData().GetPositions()};

            for (Index_t Index{}; Index < Positions.size(); ++Index) {
                FVector Local{Positions[Index]};
                Local.z += Region.ReadHeight(*Texture, static_cast<Uint32>(Index % Region.mSamplesPerSide), static_cast<Uint32>(Index / Region.mSamplesPerSide));
                const FVector Vertex{Matrix.TransformPosition(Local)};
                const Int32 Cell{GetCellIndex(Vertex.x, Vertex.y)};

                if (Cell >= 0) {
                    mCellHeights[Cell] = std::max(mCellHeights[Cell], Vertex.z);
                }
            }
        }

        for (float& Height : mCellHeights) {
            if (Height <= NoHeight * 0.5f) {
                Height = 0.0f;
            }
        }

        mVisibleCells.assign(CellCount, 0);
        mExploredCells.assign(CellCount, 0);
        mVisibility.assign(CellCount, 0.0f);
        mExploredAmount.assign(CellCount, mStartExplored ? 0.5f : 0.0f);
        mBlurScratch.assign(CellCount, 0.0f);
        mLevels.assign(CellCount, 0.0f);
        mPixels.assign(CellCount * 4u, 0);
        mMask = CoreUObject::NewObject<Asset::UTexture2D>();

        UE_LOG(LogTemp, Log, "[Fog] Grid {}x{} cells of {} m from {} landscape tiles.", mWidth, mHeight, mCellSize, Tiles.size());

        return mMask != nullptr;
    }

    Int32 TowerDefense::AFogOfWar::GetCellIndex(float X, float Y) const {
        const Int32 CellX{static_cast<Int32>(std::floor((X - mOrigin.x) / mCellSize))};
        const Int32 CellY{static_cast<Int32>(std::floor((Y - mOrigin.y) / mCellSize))};

        if (CellX < 0 || CellY < 0 || CellX >= mWidth || CellY >= mHeight) {
            return -1;
        }

        return CellY * mWidth + CellX;
    }

    void TowerDefense::AFogOfWar::SetSuspended(bool Suspended) {
        if (mSuspended == Suspended) {
            return;
        }

        mSuspended = Suspended;

        if (!mReady) {
            return;
        }

        if (Suspended) {
            RestoreHiddenActors();

            if (GetWorld() != nullptr && GetWorld()->GetScene() != nullptr) {
                GetWorld()->GetScene()->ClearFogOfWar();
            }

            ++mRevision;
        } else {
            // 켜는 즉시 지금 시야로 다시 계산하고, 마스크가 번지지 않게 목표 밝기로 맞춥니다.
            UpdateVision();

            for (Index_t Index{}; Index < mLevels.size(); ++Index) {
                mLevels[Index] = GetTargetLevel(Index);
            }

            BlendMask(0.0f);
            PushToScene();
            UpdateEnemyVisibility();
            mTimer = 0.0f;
        }
    }

    bool TowerDefense::AFogOfWar::GetGroundHeight(float X, float Y, float& Height) const {
        if (mCellHeights.empty()) {
            return false;
        }

        const Int32 Cell{GetCellIndex(X, Y)};

        if (Cell < 0) {
            return false;
        }

        Height = mCellHeights[Cell];

        return true;
    }

    float TowerDefense::AFogOfWar::GetLevelAt(float X, float Y) const {
        if (!mReady || mSuspended) {
            return 1.0f;
        }

        const Int32 Cell{GetCellIndex(X, Y)};

        return Cell >= 0 ? mLevels[Cell] : 0.0f;
    }

    bool TowerDefense::AFogOfWar::IsPositionVisible(const FVector& Position) const {
        if (!mReady || mSuspended) {
            return true;
        }

        const Int32 Cell{GetCellIndex(Position.x, Position.y)};

        return Cell >= 0 && mVisibleCells[Cell] != 0;
    }

    void TowerDefense::AFogOfWar::Tick(float DeltaTime) {
        Engine::AActor::Tick(DeltaTime);

        if (!mReady || mSuspended) {
            return;
        }

        mTimer += DeltaTime;
        mPushTimer += DeltaTime;

        if (mTimer >= mUpdateInterval) {
            mTimer = 0.0f;
            UpdateVision();
            UpdateEnemyVisibility();
        }

        // 마스크는 매 틱 목표를 따라가지만 GPU로 올리는 것은 초당 약 30번으로 제한합니다.
        if (mPushTimer >= 1.0f / 30.0f) {
            const float Elapsed{mPushTimer};
            mPushTimer = 0.0f;

            if (BlendMask(Elapsed)) {
                PushToScene();
            }
        }
    }

    void TowerDefense::AFogOfWar::StampVision(const FVector& Position, float Radius, bool IgnoreHeight) {
        const Int32 Center{GetCellIndex(Position.x, Position.y)};

        if (Center < 0 || Radius <= 0.0f) {
            return;
        }

        const Int32 CenterX{Center % mWidth};
        const Int32 CenterY{Center / mWidth};
        const Int32 Reach{static_cast<Int32>(std::ceil(Radius / mCellSize))};
        const float ViewerHeight{mCellHeights[Center] + mHighGroundTolerance};
        const float RadiusSquared{Radius * Radius};

        for (Int32 Y{std::max(CenterY - Reach, 0)}; Y <= std::min(CenterY + Reach, mHeight - 1); ++Y) {
            for (Int32 X{std::max(CenterX - Reach, 0)}; X <= std::min(CenterX + Reach, mWidth - 1); ++X) {
                const float DeltaX{static_cast<float>(X - CenterX) * mCellSize};
                const float DeltaY{static_cast<float>(Y - CenterY) * mCellSize};
                const Int32 Cell{Y * mWidth + X};
                const float DistanceSquared{DeltaX * DeltaX + DeltaY * DeltaY};

                if (DistanceSquared > RadiusSquared) {
                    continue;
                }

                // 반경 가장자리 Softness(m) 구간에서 1에서 0으로 부드럽게 줄어듭니다.
                const float Edge{(Radius - std::sqrt(DistanceSquared)) / std::max(mEdgeSoftness, 0.01f)};
                const float Coverage{Edge >= 1.0f ? 1.0f : Edge * Edge * (3.0f - 2.0f * Edge)};

                // 자기 발밑과 바로 옆 칸은 언덕 가장자리에서도 항상 보입니다.
                const bool Adjacent{std::abs(X - CenterX) <= 1 && std::abs(Y - CenterY) <= 1};

                if (IgnoreHeight || Adjacent || mCellHeights[Cell] <= ViewerHeight) {
                    mVisibility[Cell] = std::max(mVisibility[Cell], Adjacent ? 1.0f : Coverage);
                }
            }
        }
    }

    void TowerDefense::AFogOfWar::UpdateVision() {
        std::fill(mVisibility.begin(), mVisibility.end(), 0.0f);

        const TowerDefense::ATDGameMode* GameMode{TowerDefense::ATDGameMode::Get(this)};

        if (GameMode != nullptr) {
            for (const TowerDefense::UHealthComponent* Health : GameMode->GetCombatants()) {
                if (Health == nullptr || Health->IsDead() || Health->GetTeam() != TowerDefense::ETeam::Ally) {
                    continue;
                }

                const Engine::AActor* Owner{Health->GetOwner()};

                // 보이지 않는 액터는 생산용 원본 템플릿이므로 시야를 주지 않습니다.
                if (Owner == nullptr || !Owner->IsVisible() || Owner->IsPendingDestroy()) {
                    continue;
                }

                float Sight{mUnitSight};
                bool Air{};

                if (CoreUObject::Cast<TowerDefense::ATDBase>(Owner) != nullptr) {
                    Sight = mBaseSight;
                } else if (CoreUObject::Cast<TowerDefense::ATDTower>(Owner) != nullptr) {
                    Sight = mTowerSight;
                } else if (const auto* Unit{CoreUObject::Cast<TowerDefense::ATDUnit>(Owner)}; Unit != nullptr) {
                    if (Unit->IsSpawnTemplate()) {
                        continue;
                    }

                    // 공중 유닛은 높은 지대 너머까지 봅니다.
                    Air = Unit->IsAirUnit();
                }

                StampVision(Owner->GetActorLocation(), Sight, Air);
            }
        }

        // 게임 규칙(적 숨김, 조준)은 가림 정도가 절반을 넘는 셀만 보이는 곳으로 칩니다.
        for (Index_t Index{}; Index < mVisibility.size(); ++Index) {
            const float Seen{mVisibility[Index]};
            mVisibleCells[Index] = Seen >= 0.5f ? 1 : 0;
            mExploredAmount[Index] = std::max(mExploredAmount[Index], Seen * 0.5f);

            if (mVisibleCells[Index] != 0) {
                mExploredCells[Index] = 1;
            }
        }
    }

    void TowerDefense::AFogOfWar::UpdateEnemyVisibility() {
        const TowerDefense::ATDGameMode* GameMode{TowerDefense::ATDGameMode::Get(this)};

        if (GameMode == nullptr) {
            return;
        }

        // 숨긴 적을 먼저 점검합니다. 죽었거나 사라졌으면 기록에서 빼고, 시야에 들어왔으면 되돌립니다.
        for (Index_t Index{}; Index < mHidden.size();) {
            Engine::AActor* Actor{mHidden[Index].mActor.Get()};
            bool Remove{Actor == nullptr || Actor->IsPendingDestroy()};

            if (!Remove) {
                const Int32 Cell{GetCellIndex(Actor->GetActorLocation().x, Actor->GetActorLocation().y)};
                const bool Structure{CoreUObject::Cast<TowerDefense::ATDBase>(Actor) != nullptr || CoreUObject::Cast<TowerDefense::ATDTower>(Actor) != nullptr};
                const bool Seen{Cell >= 0 && (Structure && mRememberStructures ? mExploredCells[Cell] != 0 : mVisibleCells[Cell] != 0)};

                if (Seen) {
                    Actor->SetVisible(true);

                    for (const auto& Ref : mHidden[Index].mRaycastComponents) {
                        if (Engine::UPrimitiveComponent* Component{Ref.Get()}) {
                            Component->SetRaycastEnabled(true);
                        }
                    }

                    Remove = true;
                }
            }

            if (Remove) {
                mHidden[Index] = std::move(mHidden.back());
                mHidden.pop_back();
            } else {
                ++Index;
            }
        }

        for (const TowerDefense::UHealthComponent* Health : GameMode->GetCombatants()) {
            if (Health == nullptr || Health->IsDead() || Health->GetTeam() != TowerDefense::ETeam::Enemy) {
                continue;
            }

            Engine::AActor* Owner{Health->GetOwner()};

            // 이미 보이지 않는 액터(생산 템플릿 등)는 건드리지 않습니다.
            if (Owner == nullptr || !Owner->IsVisible() || Owner->IsPendingDestroy()) {
                continue;
            }

            const auto* Unit{CoreUObject::Cast<TowerDefense::ATDUnit>(Owner)};

            if (Unit != nullptr && Unit->IsSpawnTemplate()) {
                continue;
            }

            const Int32 Cell{GetCellIndex(Owner->GetActorLocation().x, Owner->GetActorLocation().y)};
            const bool Structure{CoreUObject::Cast<TowerDefense::ATDBase>(Owner) != nullptr || CoreUObject::Cast<TowerDefense::ATDTower>(Owner) != nullptr};
            const bool Seen{Cell >= 0 && (Structure && mRememberStructures ? mExploredCells[Cell] != 0 : mVisibleCells[Cell] != 0)};

            if (Seen) {
                continue;
            }

            FHiddenActor Hidden{};
            Hidden.mActor = CoreUObject::MakeObjectRef(Owner);

            for (const auto& Component : Owner->GetComponents()) {
                auto* Primitive{CoreUObject::Cast<Engine::UPrimitiveComponent>(Component.get())};

                if (Primitive != nullptr && Primitive->IsRaycastEnabled()) {
                    Primitive->SetRaycastEnabled(false);
                    Hidden.mRaycastComponents.push_back(CoreUObject::MakeObjectRef(Primitive));
                }
            }

            Owner->SetVisible(false);
            mHidden.push_back(std::move(Hidden));
        }
    }

    float TowerDefense::AFogOfWar::GetTargetLevel(Index_t Index) const {
        // 지나간 자리의 기억(최대 0.5)에 지금 보이는 정도의 절반을 더해, 못 본 곳 0, 기억 0.5, 시야 한가운데 1로 이어집니다.
        return std::min(mExploredAmount[Index] + 0.5f * mVisibility[Index], 1.0f);
    }

    bool TowerDefense::AFogOfWar::BlendMask(float DeltaTime) {
        const float Step{std::max(mFadeSpeed, 0.01f) * DeltaTime};
        bool Changed{DeltaTime <= 0.0f};

        for (Index_t Index{}; Index < mLevels.size(); ++Index) {
            const float Target{GetTargetLevel(Index)};
            float& Level{mLevels[Index]};

            if (Level == Target) {
                continue;
            }

            Level = Level < Target ? std::min(Level + Step, Target) : std::max(Level - Step, Target);
            Changed = true;
        }

        if (!Changed) {
            return false;
        }

        // 지형 단차나 시야 경계의 계단을 없애려고 [1 2 1] 필터를 가로·세로로 한 번씩 적용합니다.
        const Int32 LastX{mWidth - 1};
        const Int32 LastY{mHeight - 1};

        for (Int32 Y{}; Y < mHeight; ++Y) {
            const Index_t Row{static_cast<Index_t>(Y) * mWidth};

            for (Int32 X{}; X < mWidth; ++X) {
                mBlurScratch[Row + X] = (mLevels[Row + std::max(X - 1, 0)] + 2.0f * mLevels[Row + X] + mLevels[Row + std::min(X + 1, LastX)]) * 0.25f;
            }
        }

        for (Int32 Y{}; Y < mHeight; ++Y) {
            const Index_t Row{static_cast<Index_t>(Y) * mWidth};
            const Index_t Above{static_cast<Index_t>(std::max(Y - 1, 0)) * mWidth};
            const Index_t Below{static_cast<Index_t>(std::min(Y + 1, LastY)) * mWidth};

            for (Int32 X{}; X < mWidth; ++X) {
                const float Smooth{(mBlurScratch[Above + X] + 2.0f * mBlurScratch[Row + X] + mBlurScratch[Below + X]) * 0.25f};
                mPixels[(Row + X) * 4u] = static_cast<Uint8>(std::clamp(Smooth, 0.0f, 1.0f) * 255.0f + 0.5f);
                mPixels[(Row + X) * 4u + 3u] = 255;
            }
        }

        ++mRevision;

        return true;
    }

    void TowerDefense::AFogOfWar::PushToScene() {
        Engine::UWorld* World{GetWorld()};

        if (World == nullptr || World->GetScene() == nullptr || mMask == nullptr) {
            return;
        }

        if (!mMask->SetPixels(static_cast<Uint32>(mWidth), static_cast<Uint32>(mHeight), Asset::ETextureFormat::RGBA8, mPixels)) {
            return;
        }

        // 마스크는 색이 아니라 데이터이므로 sRGB 디코딩을 끕니다.
        mMask->SetSRGB(false);

        Engine::FFogOfWarSceneProxy Proxy{};
        Proxy.mMask = mMask;
        Proxy.mOrigin = mOrigin;
        Proxy.mSize = {static_cast<float>(mWidth) * mCellSize, static_cast<float>(mHeight) * mCellSize};
        Proxy.mUnexploredBrightness = mUnexploredBrightness;
        Proxy.mExploredBrightness = mExploredBrightness;
        Proxy.mExploredDesaturation = mExploredDesaturation;
        World->GetScene()->SetFogOfWar(Proxy);
    }

    void TowerDefense::AFogOfWar::RestoreHiddenActors() {
        for (const FHiddenActor& Hidden : mHidden) {
            Engine::AActor* Actor{Hidden.mActor.Get()};

            if (Actor == nullptr || Actor->IsPendingDestroy()) {
                continue;
            }

            Actor->SetVisible(true);

            for (const auto& Ref : Hidden.mRaycastComponents) {
                if (Engine::UPrimitiveComponent* Component{Ref.Get()}) {
                    Component->SetRaycastEnabled(true);
                }
            }
        }

        mHidden.clear();
    }

}
