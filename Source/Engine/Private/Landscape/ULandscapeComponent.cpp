#include "Engine/Landscape/ULandscapeComponent.h"

#include "Asset/FAssetManager.h"
#include "Asset/UMaterial.h"
#include "Asset/UStaticMesh.h"
#include "Asset/UTexture2D.h"
#include "Core/FilePath.h"
#include "Core/Math/FRay.h"
#include "Core/Math/MathUtility.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/EPrimitiveType.h"
#include "Engine/FPrimitiveSceneProxy.h"
#include "Engine/Landscape/ALandscape.h"
#include "Engine/Landscape/ALandscapeStreamingProxy.h"
#include "Engine/Landscape/FLandscapeComponentSceneProxy.h"
#include "Engine/Landscape/ULandscapeHeightfieldCollisionComponent.h"
#include "Engine/Landscape/ULandscapeSubsystem.h"
#include "Engine/UWorld.h"
#include "PhysicsRuntime/UBodySetup.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace Engine {

    ULandscapeComponent::ULandscapeComponent() {
        SetCollisionPreset(PhysicsRuntime::ECollisionPreset::NoCollision);
    }

    Engine::EPrimitiveType ULandscapeComponent::GetPrimitiveType() const {
        return Engine::EPrimitiveType::Count;
    }

    Asset::UStaticMesh* ULandscapeComponent::GetStaticMesh() const {
        return mGrid.get();
    }

    const Asset::FMeshData& ULandscapeComponent::GetMeshData() const {
        static const Asset::FMeshData Empty{};
        const auto* Mesh{GetStaticMesh()};

        return Mesh != nullptr ? Mesh->GetMeshData() : Empty;
    }

    FBox ULandscapeComponent::GetWorldBounds() const {
        return mBaseGrid != nullptr && mHeightmapRegion.mTexture.IsValid() ? mLocalBounds.Transformed(GetWorldMatrix()) : Engine::UPrimitiveComponent::GetWorldBounds();
    }

    bool ULandscapeComponent::Raycast(const FRay& Ray, float& Distance) const {
        FMatrix Inverse{};
        const auto& Region{GetHeightmapRegion()};
        const auto* Texture{Region.mTexture.Get()};

        if (mGrid == nullptr || Texture == nullptr || !GetWorldBounds().Intersects(Ray, Distance) || !GetWorldMatrix().TryInverse(Inverse)) {
            return false;
        }

        const FRay LocalRay{Inverse.TransformPosition(Ray.mOrigin), Inverse.TransformVector(Ray.mDirection)};

        if (!mLocalBounds.Intersects(LocalRay, Distance)) {
            return false;
        }

        const Asset::FMeshData& Mesh{GetMeshData()};
        const auto& Indices{Mesh.GetIndices()};
        const auto GetPosition{[&](Uint32 Index) {
            FVector Position{Mesh.GetPositions()[Index]};
            Position.z += Region.ReadHeight(*Texture, Index % Region.mSamplesPerSide, Index / Region.mSamplesPerSide);

            return Position;
        }};
        bool Found{};
        const auto TestTriangle{[&](const FVector& A, const FVector& B, const FVector& C) {
            float HitDistance{};

            if (Core::Math::IntersectTriangle(LocalRay, A, B, C, HitDistance) && HitDistance < Distance) {
                Distance = HitDistance;
                Found = true;
            }
        }};
        const auto TestTriangles{[&](Index_t First, Index_t Last) {
            for (Index_t Index{First}; Index < Last; Index += 3) {
                TestTriangle(GetPosition(Indices[Index]), GetPosition(Indices[Index + 1]), GetPosition(Indices[Index + 2]));
            }
        }};

        // 홀이 없으면 쿼드마다 삼각형 두 개가 행 순서로 놓입니다. 이때는 광선이 지나는 쿼드만 검사합니다.
        // 홀 때문에 쿼드별 삼각형 수가 다르면 모든 삼각형을 검사합니다.
        const auto& Positions{Mesh.GetPositions()};
        const Index_t Side{Region.mSamplesPerSide};
        const Index_t Quads{Side > 1u ? Side - 1u : 0u};
        const float Spacing{Positions.size() > 1u ? Positions[1].x - Positions[0].x : 0.0f};
        if (Quads == 0u || Positions.size() != Side * Side || Indices.size() != 6u * Quads * Quads || !(Spacing > 0.0f)) {
            TestTriangles(0u, Indices.size());
            return Found;
        }

        // 격자 좌표(쿼드 한 칸 = 1)로 바꾼 광선을 지형 상자 안쪽 구간으로 자릅니다.
        const float Extent{static_cast<float>(Quads)};
        const FVector GridOrigin{(LocalRay.mOrigin.x - Positions[0].x) / Spacing, (LocalRay.mOrigin.y - Positions[0].y) / Spacing, LocalRay.mOrigin.z};
        const FVector GridDirection{LocalRay.mDirection.x / Spacing, LocalRay.mDirection.y / Spacing, LocalRay.mDirection.z};
        float Enter{0.0f}, Exit{Distance};
        const auto Clip{[&](float Origin, float Direction, float Low, float High) {
            if (Direction == 0.0f) {
                return Origin >= Low && Origin <= High;
            }
            float Near{(Low - Origin) / Direction}, Far{(High - Origin) / Direction};
            if (Near > Far) {
                std::swap(Near, Far);
            }
            Enter = std::max(Enter, Near);
            Exit = std::min(Exit, Far);
            return Enter <= Exit;
        }};
        if (!Clip(GridOrigin.x, GridDirection.x, 0.0f, Extent) || !Clip(GridOrigin.y, GridDirection.y, 0.0f, Extent)
            || !Clip(GridOrigin.z, GridDirection.z, mLocalBounds.mMinimum.z - 1.0e-3f, mLocalBounds.mMaximum.z + 1.0e-3f)) {
            return false;
        }

        const auto Cell{[&](float Value) {
            return static_cast<Index_t>(std::clamp(std::floor(Value), 0.0f, Extent - 1.0f));
        }};
        const auto At{[&](float T) {
            return FVector2{GridOrigin.x + GridDirection.x * T, GridOrigin.y + GridDirection.y * T};
        }};
        const auto Boundary{[&](Index_t Index, float Origin, float Direction) {
            if (Direction > 0.0f) return (static_cast<float>(Index + 1u) - Origin) / Direction;
            if (Direction < 0.0f) return (static_cast<float>(Index) - Origin) / Direction;
            return std::numeric_limits<float>::infinity();
        }};
        const auto Step{[](float Direction) {
            return Direction != 0.0f ? 1.0f / std::abs(Direction) : std::numeric_limits<float>::infinity();
        }};

        // 경계선 위의 교점을 놓치지 않도록 각 구간을 조금 넓혀 이웃 쿼드까지 함께 검사합니다.
        constexpr float EdgeMargin{1.0e-3f};
        const auto Start{At(Enter)};
        Index_t X{Cell(Start.x)}, Y{Cell(Start.y)};
        float NextX{Boundary(X, GridOrigin.x, GridDirection.x)}, NextY{Boundary(Y, GridOrigin.y, GridDirection.y)};
        const float StepX{Step(GridDirection.x)}, StepY{Step(GridDirection.y)};
        float SegmentStart{Enter};
        while (true) {
            const float SegmentEnd{std::min({NextX, NextY, Exit})};
            const auto A{At(SegmentStart)}, B{At(SegmentEnd)};
            const Index_t X0{Cell(std::min(A.x, B.x) - EdgeMargin)}, X1{Cell(std::max(A.x, B.x) + EdgeMargin)};
            const Index_t Y0{Cell(std::min(A.y, B.y) - EdgeMargin)}, Y1{Cell(std::max(A.y, B.y) + EdgeMargin)};
            for (Index_t QuadY{Y0}; QuadY <= Y1; ++QuadY) {
                for (Index_t QuadX{X0}; QuadX <= X1; ++QuadX) {
                    const Index_t First{6u * (QuadY * Quads + QuadX)};
                    TestTriangles(First, First + 6u);
                }
            }
            // 뒤 구간의 교점은 이 구간 끝보다 멀리 있으므로 여기서 멈춥니다.
            if ((Found && Distance <= SegmentEnd) || SegmentEnd >= Exit) {
                break;
            }
            if (NextX < NextY) {
                if (GridDirection.x > 0.0f ? X + 1u >= Quads : X == 0u) break;
                X = GridDirection.x > 0.0f ? X + 1u : X - 1u;
                SegmentStart = NextX;
                NextX += StepX;
            } else {
                if (GridDirection.y > 0.0f ? Y + 1u >= Quads : Y == 0u) break;
                Y = GridDirection.y > 0.0f ? Y + 1u : Y - 1u;
                SegmentStart = NextY;
                NextY += StepY;
            }
        }

        return Found;
    }

    std::unique_ptr<Engine::FPrimitiveSceneProxy> ULandscapeComponent::CreateSceneProxy() const {
        const auto* Owner{CoreUObject::Cast<Engine::ALandscapeProxy>(GetOwner())};
        const auto& Region{GetHeightmapRegion()};
        auto Texture{Owner != nullptr ? Owner->RetainHeightmap(Region.mTexture) : nullptr};

        if (mGrid == nullptr || Texture == nullptr) {
            return {};
        }

        const FVector2 Origin{static_cast<float>(Region.mOriginX), static_cast<float>(Region.mOriginY)};

        // 루트 Landscape ID와 전역 타일 좌표로 StreamingProxy를 넘어 이웃을 찾습니다.
        const auto* StreamingProxy{CoreUObject::Cast<Engine::ALandscapeStreamingProxy>(Owner)};
        const Engine::ALandscape* Landscape{StreamingProxy != nullptr ? StreamingProxy->GetLandscapeActor().Get() : CoreUObject::Cast<Engine::ALandscape>(Owner)};

        // 1×1 섹션에서 LOD 모핑을 적용합니다. 0은 기본 높이 처리 경로를 뜻합니다.
        const Uint32 BaseQuads{mSections.size() == 1u ? mQuadsPerSide : 0u};
        const bool HasHoles{mGrid != mBaseGrid};
        const bool SetTessFlag{UsesCollisionTessFlag()};
        auto SurfaceGrid{HasHoles && !SetTessFlag ? Engine::CreateLandscapeSurfaceGrid(mQuadsPerSide, mQuadHoleMasks) : mBaseGrid};
        if (SurfaceGrid == nullptr) {
            return {};
        }

        const Engine::FLandscapeTileLocation TileLocation{Landscape != nullptr ? Landscape->GetGuid() : Core::FGuid{}, mTileX, mTileY, BaseQuads};
        auto LodGrids{BaseQuads != 0u ? Engine::AcquireLandscapeGridLods(BaseQuads) : nullptr};
        Engine::FLandscapeHoleMask HoleMask{HasHoles ? Engine::FLandscapeHoleMask{mQuadHoleMasks, mQuadsPerSide, SetTessFlag} : Engine::FLandscapeHoleMask{}};
        auto Proxy{std::make_unique<Engine::FLandscapeComponentSceneProxy>(
            SurfaceGrid, std::move(Texture), Origin, Region.mHeightEncoding, std::move(LodGrids),
            TileLocation, std::move(HoleMask), mWeightmapData)};
        InitializeSceneProxy(*Proxy);
        Proxy->mMesh = SurfaceGrid.get();
        Proxy->mMaterial = mWeightmapData.mMaterial;
        if (!mMaterialPath.empty()) {
            if (const Engine::UWorld* World{GetWorld()}; World != nullptr && World->GetAssets() != nullptr) {
                Core::FString Error{};
                const auto Path{Core::FilePath::FromUtf8(mMaterialPath)};
                if (auto* Material{World->GetAssets()->LoadMaterial(Path, Error)}; Material != nullptr) {
                    Proxy->mMaterial = Material;
                }
            }
        }

        return Proxy;
    }

    bool ULandscapeComponent::ShouldCreateRenderState() const {
        return mGrid != nullptr && mHeightmapRegion.mTexture.IsValid();
    }

    Engine::ULandscapeHeightfieldCollisionComponent* ULandscapeComponent::GetCollisionComponent() const {
        return mCollisionComponent.Get();
    }

    const Engine::FLandscapeHeightmapRegion& ULandscapeComponent::GetHeightmapRegion() const {
        return mHeightmapRegion;
    }

    const Engine::FLandscapeWeightmapData& ULandscapeComponent::GetWeightmapData() const {
        return mWeightmapData;
    }

    bool ULandscapeComponent::UsesCollisionTessFlag() const {
        const auto* Owner{CoreUObject::Cast<Engine::ALandscapeProxy>(GetOwner())};
        return Owner == nullptr || Owner->mSetCollisionTessFlag;
    }

    Uint8 ULandscapeComponent::GetQuadHoleMask(Uint32 X, Uint32 Y) const {
        const Index_t Index{static_cast<Index_t>(Y) * mQuadsPerSide + X};
        return X < mQuadsPerSide && Y < mQuadsPerSide && Index < mQuadHoleMasks.size() ? mQuadHoleMasks[Index] : Uint8{0};
    }

    bool ULandscapeComponent::SetQuadHoleMasks(Core::TArray<Uint8> QuadHoleMasks) {
        if (QuadHoleMasks == mQuadHoleMasks) {
            return true;
        }

        std::shared_ptr<Asset::UStaticMesh> Grid{};
        if (!BuildPickingGrid(QuadHoleMasks, Grid)) {
            return false;
        }

        mQuadHoleMasks = std::move(QuadHoleMasks);
        mGrid = std::move(Grid);
        MarkRenderStateDirty();

        if (auto* Collision{GetCollisionComponent()}; Collision != nullptr) {
            Collision->RefreshHeightfield();
        }

        return true;
    }

    Int32 ULandscapeComponent::GetTileX() const {
        return mTileX;
    }

    bool ULandscapeComponent::SetTileX(Int32 X) {
        return SetTileCoordinates(X, mTileY);
    }

    Int32 ULandscapeComponent::GetTileY() const {
        return mTileY;
    }

    bool ULandscapeComponent::SetTileY(Int32 Y) {
        return SetTileCoordinates(mTileX, Y);
    }

    const Core::TArray<Engine::FLandscapeSection>& ULandscapeComponent::GetSections() const {
        return mSections;
    }

    void ULandscapeComponent::SetSections(Core::TArray<Engine::FLandscapeSection> Sections) {
        mSections = std::move(Sections);
    }

    void ULandscapeComponent::SetQuadsPerSide(Uint32 Quads) {
        mQuadsPerSide = Quads;
    }

    void ULandscapeComponent::OnRegister() {
        if (auto* Proxy{CoreUObject::Cast<Engine::ALandscapeProxy>(GetOwner())}; Proxy != nullptr) {
            Proxy->RegisterLandscapeComponent(*this);
        }

        mBaseGrid = Engine::AcquireLandscapeGrid(mQuadsPerSide);
        if (!BuildPickingGrid(mQuadHoleMasks, mGrid)) {
            mQuadHoleMasks.clear();
            mGrid = mBaseGrid;
        }

        UpdateTile();

        if (auto* Subsystem{GetLandscapeSubsystem()}; Subsystem != nullptr) {
            Subsystem->RegisterLandscapeComponent(*this);
        }
    }

    void ULandscapeComponent::OnUnregister() {
        if (auto* Subsystem{GetLandscapeSubsystem()}; Subsystem != nullptr) {
            Subsystem->UnregisterLandscapeComponent(*this);
        }

        const auto PreviousTexture{mHeightmapRegion.mTexture};
        mHeightmapRegion = {};
        mWeightmapData = {};
        mGrid.reset();
        mBaseGrid.reset();

        if (auto* Proxy{CoreUObject::Cast<Engine::ALandscapeProxy>(GetOwner())}; Proxy != nullptr) {
            Proxy->UnregisterLandscapeComponent(*this);
            Proxy->ReleaseUnusedHeightmap(PreviousTexture);
        }
    }

    bool ULandscapeComponent::SetTileCoordinates(Int32 X, Int32 Y) {
        if (X < 0 || Y < 0) {
            return false;
        }

        if (X == mTileX && Y == mTileY) {
            return true;
        }

        auto* Subsystem{GetLandscapeSubsystem()};

        if (Subsystem != nullptr) {
            Subsystem->UnregisterLandscapeComponent(*this);
        }

        mTileX = X;
        mTileY = Y;
        UpdateTile();

        if (Subsystem != nullptr) {
            Subsystem->RegisterLandscapeComponent(*this);
        }

        return true;
    }

    Engine::ULandscapeSubsystem* ULandscapeComponent::GetLandscapeSubsystem() const {
        const auto* World{GetWorld()};

        return World != nullptr ? World->GetSubsystem<Engine::ULandscapeSubsystem>() : nullptr;
    }

    void ULandscapeComponent::UpdateTile() {
        auto* Owner{CoreUObject::Cast<Engine::ALandscapeProxy>(GetOwner())};

        if (mBaseGrid == nullptr || Owner == nullptr) {
            return;
        }

        const auto PreviousTexture{mHeightmapRegion.mTexture};
        const Uint32 TileX{static_cast<Uint32>(mTileX)};
        const Uint32 TileY{static_cast<Uint32>(mTileY)};
        mHeightmapRegion = Owner->AcquireHeightmapRegion(TileX, TileY, mQuadsPerSide);
        mWeightmapData = Owner->AcquireWeightmap(TileX, TileY, mQuadsPerSide);
        if (PreviousTexture != mHeightmapRegion.mTexture) {
            Owner->ReleaseUnusedHeightmap(PreviousTexture);
        }

        if (const auto* Texture{mHeightmapRegion.mTexture.Get()}; Texture != nullptr) {
            mLocalBounds = mHeightmapRegion.GetBounds(*Texture, mBaseGrid->GetMeshData().GetBounds());
        }

        UpdateTilePlacement();
        MarkRenderStateDirty();

        if (auto* Collision{GetCollisionComponent()}; Collision != nullptr) {
            Collision->RefreshHeightfield();
        }
    }

    void ULandscapeComponent::RefreshHeightmap(const Engine::FLandscapeHeightEncoding& Encoding, bool HeightsChanged) {
        mHeightmapRegion.mHeightEncoding = Encoding;

        if (HeightsChanged) {
            const auto* Texture{mHeightmapRegion.mTexture.Get()};
            if (mBaseGrid != nullptr && Texture != nullptr) {
                mLocalBounds = mHeightmapRegion.GetBounds(*Texture, mBaseGrid->GetMeshData().GetBounds());
            }

            mHeightmapCollisionDirty = true;
        }

        MarkRenderStateDirty();
    }

    void ULandscapeComponent::FinishHeightmapCollision() {
        if (!mHeightmapCollisionDirty) {
            return;
        }

        mHeightmapCollisionDirty = false;
        if (auto* Collision{GetCollisionComponent()}) {
            Collision->RefreshHeightfield();
        }
    }

    bool ULandscapeComponent::BuildPickingGrid(const Core::TArray<Uint8>& QuadHoleMasks, std::shared_ptr<Asset::UStaticMesh>& Grid) const {
        if (!QuadHoleMasks.empty() && (QuadHoleMasks.size() != static_cast<Index_t>(mQuadsPerSide) * mQuadsPerSide ||
            std::ranges::any_of(QuadHoleMasks, [](Uint8 Mask) { return Mask > PhysicsRuntime::HeightFieldQuadHole; }))) {
            return false;
        }

        Grid = mBaseGrid;
        if (mBaseGrid == nullptr || std::ranges::none_of(QuadHoleMasks, [](Uint8 Mask) { return Mask != 0; })) {
            return true;
        }
        if (std::ranges::all_of(QuadHoleMasks, [](Uint8 Mask) { return Mask == PhysicsRuntime::HeightFieldQuadHole; })) {
            Grid.reset();
            return true;
        }

        Grid = Engine::AcquireLandscapeGrid(mQuadsPerSide, UsesCollisionTessFlag(), QuadHoleMasks);
        return Grid != nullptr;
    }

    void ULandscapeComponent::UpdateTilePlacement() {
        auto* Owner{GetOwner()};

        if (Owner == nullptr || mBaseGrid == nullptr) {
            return;
        }

        auto* Root{Owner->GetRootComponent()};
        const auto* Proxy{CoreUObject::Cast<Engine::ALandscapeStreamingProxy>(Owner)};
        const Int32 RegionStartX{Proxy != nullptr ? Proxy->GetRegionStartX() : 0};
        const Int32 RegionStartY{Proxy != nullptr ? Proxy->GetRegionStartY() : 0};

        if (Proxy != nullptr && Root != nullptr && Root != this && GetAttachParent() != Root) {
            SetAttachParent(Root);
        }

        const float TileSize{Engine::LandscapeQuadSize.GetBase() * mQuadsPerSide};
        FTransform Transform{Owner->GetActorTransform()};
        Transform.mLocation = Transform.TransformPosition({TileSize * (mTileX - RegionStartX), TileSize * (mTileY - RegionStartY), 0.0f});
        SetTransform(Transform);
    }

}
