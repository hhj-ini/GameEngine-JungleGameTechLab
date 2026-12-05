#pragma once

#include "Core/Math/FBox.h"
#include "Core/Types.h"
#include "CoreUObject/TObjectRef.h"
#include "Engine/Navigation/NavigationPath.h"
#include "Engine/Subsystem/UWorldSubsystem.h"
#include "UNavigationSystem.generated.h"

namespace Engine {

    class ANavigationData;
    class ANavMeshBoundsVolume;
    class FPrimitiveDrawInterface;

    UCLASS()
    class UNavigationSystem final : public Engine::UWorldSubsystem {
        GENERATED_BODY()

    public:
        Engine::ANavigationData* GetDefaultNavData() const;
        Engine::ANavigationData* EnsureDefaultNavData();

        Core::TArray<FBox> GetNavigationBounds() const;

        bool BuildNavigation(Core::FString& Error);

        /** @brief 구운 NavMesh가 있으면 true입니다. 언리얼 UNavigationSystemV1::IsNavigationBuilt와 같은 역할입니다. */
        bool IsNavigationBuilt() const;

        /**
         * @brief Area(월드 좌표) 근처 타일만 다시 굽습니다. 예: 타워를 놓거나 부순 자리. 구운 NavMesh가 없으면 전체를 굽습니다.
         */
        bool RebuildNavigationInArea(const FBox& Area, Core::FString& Error);
        Engine::FNavigationPath FindPath(const FVector& Start, const FVector& Goal) const;
        /**
         * @brief Point 근처에서 가장 가까운 NavMesh 위 점을 찾습니다. 언리얼 UNavigationSystemV1::ProjectPointToNavigation과 같은 역할입니다.
         */
        bool ProjectPointToNavigation(const FVector& Point, float HorizontalExtent, float VerticalExtent, FVector& OutLocation) const;

        void DrawNavigation(Engine::FPrimitiveDrawInterface& DrawInterface) const;
        void DrawMovementPaths(Engine::FPrimitiveDrawInterface& DrawInterface, float Thickness) const;

    private:
        friend class ANavigationData;
        friend class ANavMeshBoundsVolume;

        void RegisterNavData(Engine::ANavigationData& NavData);
        void UnregisterNavData(Engine::ANavigationData& NavData);

        void RegisterBoundsVolume(Engine::ANavMeshBoundsVolume& Volume);
        void UnregisterBoundsVolume(Engine::ANavMeshBoundsVolume& Volume);

    private:
        Core::TArray<CoreUObject::TObjectRef<Engine::ANavigationData>> mNavData{};
        Core::TArray<CoreUObject::TObjectRef<Engine::ANavMeshBoundsVolume>> mBoundsVolumes{};
    };

}
