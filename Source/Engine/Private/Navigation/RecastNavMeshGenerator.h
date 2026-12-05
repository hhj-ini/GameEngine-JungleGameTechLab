#pragma once

#include "Core/Math/FBox.h"
#include "Core/Types.h"

#include <recastnavigation/DetourNavMesh.h>

#include <memory>
#include <set>
#include <span>
#include <utility>

struct FMatrix;
struct FQuat;
struct FTransform;

namespace PhysicsRuntime {
    struct FKBoxElem;
    struct FKConvexElem;
    struct FHeightFieldData;
    class FPhysicsRuntime;
}

namespace Engine {

    class ARecastNavMesh;
    class UWorld;

    using FDetourNavMeshPtr = std::unique_ptr<dtNavMesh, decltype(&dtFreeNavMesh)>;

    class FRecastNavMeshGenerator {
    private:
        struct FRecastGeometry;
        struct FRecastHeightField;
        struct FRecastBuildSettings;
        class FRecastTileGenerator;

    public:
        static bool Build(const Engine::UWorld& World, const Engine::ARecastNavMesh& NavData, const Core::TArray<FBox>& Bounds, Engine::FDetourNavMeshPtr& OutMesh, Core::FString& Error);

        /**
         * @brief 이미 구운 Mesh에서 DirtyArea(월드 좌표)와 겹치는 타일만 지우고 다시 굽습니다. 다시 구운 타일 수를 OutRebuiltTiles에 줍니다.
         */
        static bool RebuildTiles(const Engine::UWorld& World, const Engine::ARecastNavMesh& NavData, const Core::TArray<FBox>& Bounds, const FBox& DirtyArea, dtNavMesh& Mesh, Int32& OutRebuiltTiles, Core::FString& Error);

    private:
        static bool PrepareBuild(const Engine::ARecastNavMesh& NavData, const Core::TArray<FBox>& Bounds, FRecastBuildSettings& Settings, Core::TArray<FBox>& RecastBounds, std::set<std::pair<int, int>>& Tiles, Core::FString& Error);
        static bool ConfigureBuild(const Engine::ARecastNavMesh& NavData, FRecastBuildSettings& Settings, Core::FString& Error);
        static bool CollectTiles(const Core::TArray<FBox>& Bounds, float TileWorldSize, std::set<std::pair<int, int>>& Tiles);

        static bool CollectRecastGeometry(const Engine::UWorld& World, Core::TArray<FRecastGeometry>& Geometry, Core::TArray<FRecastHeightField>& HeightFields, Core::FString& Error);

        static void AppendGeometry(std::span<const FVector> Positions, std::span<const int> Indices, const FVector& Interior, Core::TArray<FRecastGeometry>& Geometry);
        static void AppendBox(const PhysicsRuntime::FKBoxElem& Element, const FTransform& Transform, Core::TArray<FRecastGeometry>& Geometry);
        static void AppendRoundShape(float Radius, float HalfLength, const FVector& Center, const FQuat& Rotation, const FTransform& Transform, Core::TArray<FRecastGeometry>& Geometry);
        static void AppendConvex(const PhysicsRuntime::FKConvexElem& Element, const FTransform& Transform, const PhysicsRuntime::FPhysicsRuntime& Runtime, Core::TArray<FRecastGeometry>& Geometry);
        static bool AppendHeightField(const PhysicsRuntime::FHeightFieldData& Data, const FMatrix& LocalToWorld, Core::TArray<FRecastHeightField>& HeightFields);
    };

}
