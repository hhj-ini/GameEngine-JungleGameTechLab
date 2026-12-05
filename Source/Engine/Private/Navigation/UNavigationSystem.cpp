#include "Engine/Navigation/UNavigationSystem.h"

#include "CoreUObject/Reflection/Cast.h"
#include "Engine/Component/UPathFollowingComponent.h"
#include "Engine/Navigation/ANavMeshBoundsVolume.h"
#include "Engine/Navigation/ARecastNavMesh.h"
#include "Engine/ULevel.h"
#include "Engine/UWorld.h"

#include <algorithm>

namespace Engine {

    Engine::ANavigationData* UNavigationSystem::GetDefaultNavData() const {
        for (const auto& Reference : mNavData) {
            if (auto* NavData{Reference.Get()}; NavData != nullptr && !NavData->IsPendingDestroy()) {
                return NavData;
            }
        }

        return nullptr;
    }

    Engine::ANavigationData* UNavigationSystem::EnsureDefaultNavData() {
        if (auto* NavData{GetDefaultNavData()}; NavData != nullptr) { 
            return NavData; 
        }

        auto* World{GetWorld()};

        if (World == nullptr || GetNavigationBounds().empty()) {
            return nullptr;
        }

        auto* NavData{CoreUObject::Cast<Engine::ARecastNavMesh>(World->SpawnActor(Engine::ARecastNavMesh::StaticClass()))};

        if (NavData != nullptr) {
            NavData->SetName("RecastNavMesh-Default");
        }

        return NavData;
    }

    Core::TArray<FBox> UNavigationSystem::GetNavigationBounds() const {
        Core::TArray<FBox> Bounds{};
        Bounds.reserve(mBoundsVolumes.size());

        // NavMesh Bound Volume 을 찾음. 
        for (const auto& Reference : mBoundsVolumes) {
            const auto* Volume{Reference.Get()};

            if (Volume == nullptr || Volume->IsPendingDestroy()) {
                continue;
            }

            const FBox Box{Volume->GetNavigationBounds()};

            if (Box.mMinimum.IsFinite() && Box.mMaximum.IsFinite() && Box.mMinimum.x < Box.mMaximum.x && Box.mMinimum.y < Box.mMaximum.y && Box.mMinimum.z < Box.mMaximum.z) {
                Bounds.push_back(Box);
            }
        }

        return Bounds;
    }

    bool UNavigationSystem::BuildNavigation(Core::FString& Error) {
        // Build -> World -> Build Navigation 으로 연결. 여기서 시작. 
        auto* NavData{EnsureDefaultNavData()}; // < 유효한 Nav Data 가 있는지 확인. 
        // Navdata 는 NavigationMesh 를 의미함. 
        // 없으면 만들어서 리턴함.

        if (NavData == nullptr) {
            // Navmesh 는 있어야 빌드 가능함.  
            Error = "Place a valid NavMesh Bounds Volume to build navigation.";

            return false;
        }

        // 빌드 호출
        return NavData->BuildNavigation(GetNavigationBounds(), Error); // < 월드 내에 있는 NavMesh Volume 을 모두 찾아서 전달. 
    }

    bool UNavigationSystem::RebuildNavigationInArea(const FBox& Area, Core::FString& Error) {
        auto* NavData{GetDefaultNavData()};

        if (NavData == nullptr) {
            return BuildNavigation(Error);
        }

        return NavData->RebuildNavigationInArea(GetNavigationBounds(), Area, Error);
    }

    bool UNavigationSystem::IsNavigationBuilt() const {
        // NavMesh가 없거나 아직 안 구웠으면 경로 탐색이 NotBuilt를 돌려줍니다. 그 외(성공·실패 무엇이든)는 구운 상태입니다.
        return FindPath(FVector{}, FVector{}).mStatus != Engine::ENavigationPathStatus::NotBuilt;
    }

    Engine::FNavigationPath UNavigationSystem::FindPath(const FVector& Start, const FVector& Goal) const {
        const auto* NavData{GetDefaultNavData()};

        return NavData != nullptr ? NavData->FindPath(Start, Goal) : Engine::FNavigationPath{};
    }

    bool UNavigationSystem::ProjectPointToNavigation(const FVector& Point, float HorizontalExtent, float VerticalExtent, FVector& OutLocation) const {
        const auto* NavData{GetDefaultNavData()};

        return NavData != nullptr && NavData->ProjectPoint(Point, HorizontalExtent, VerticalExtent, OutLocation);
    }

    void UNavigationSystem::DrawNavigation(Engine::FPrimitiveDrawInterface& DrawInterface) const {
        if (const auto* NavData{GetDefaultNavData()}; NavData != nullptr) {
            NavData->DrawNavigation(DrawInterface);
        }
    }

    void UNavigationSystem::DrawMovementPaths(Engine::FPrimitiveDrawInterface& DrawInterface, float Thickness) const {
        const auto* World{GetWorld()};
        if (World == nullptr) {
            return;
        }

        for (const auto* Level : World->GetActiveLevels()) {
            for (const auto& Actor : Level->GetActors()) {
                if (Actor == nullptr || Actor->IsPendingDestroy()) {
                    continue;
                }

                for (const auto& Component : Actor->GetComponents()) {
                    const auto* PathFollowing{CoreUObject::Cast<Engine::UPathFollowingComponent>(Component.get())};
                    if (PathFollowing != nullptr && PathFollowing->IsRegistered()) {
                        PathFollowing->DrawMovementPath(DrawInterface, Thickness);
                    }
                }
            }
        }
    }

    void UNavigationSystem::RegisterNavData(Engine::ANavigationData& NavData) {
        const auto Reference{CoreUObject::MakeObjectRef(&NavData)};

        if (std::ranges::find(mNavData, Reference) == mNavData.end()) {
            mNavData.push_back(Reference);
        }
    }

    void UNavigationSystem::UnregisterNavData(Engine::ANavigationData& NavData) {
        std::erase(mNavData, CoreUObject::MakeObjectRef(&NavData));
    }

    void UNavigationSystem::RegisterBoundsVolume(Engine::ANavMeshBoundsVolume& Volume) {
        const auto Reference{CoreUObject::MakeObjectRef(&Volume)};

        if (std::ranges::find(mBoundsVolumes, Reference) == mBoundsVolumes.end()) {
            mBoundsVolumes.push_back(Reference);
        }
    }

    void UNavigationSystem::UnregisterBoundsVolume(Engine::ANavMeshBoundsVolume& Volume) {
        std::erase(mBoundsVolumes, CoreUObject::MakeObjectRef(&Volume));
    }

}
