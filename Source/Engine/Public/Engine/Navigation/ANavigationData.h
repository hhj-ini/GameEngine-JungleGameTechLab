#pragma once

#include "Engine/AActor.h"
#include "Core/Math/FBox.h"
#include "Engine/Navigation/NavigationPath.h"
#include "ANavigationData.generated.h"

namespace Engine {

    class FPrimitiveDrawInterface;

    UCLASS(Abstract)
    class ANavigationData : public Engine::AActor {
        GENERATED_BODY()

    public:
        virtual bool BuildNavigation(const Core::TArray<FBox>& Bounds, Core::FString& Error) = 0;
        /**
         * @brief Area(월드 좌표) 근처만 다시 굽습니다. 언리얼 UNavigationSystemV1::AddDirtyArea가 하는 일입니다. 기본은 전체를 다시 굽습니다.
         */
        virtual bool RebuildNavigationInArea(const Core::TArray<FBox>& Bounds, const FBox& /*Area*/, Core::FString& Error) { return BuildNavigation(Bounds, Error); }
        virtual Engine::FNavigationPath FindPath(const FVector& Start, const FVector& Goal) const = 0;
        virtual void DrawNavigation(Engine::FPrimitiveDrawInterface& DrawInterface) const = 0;

    private:
        void OnWorldChanged(Engine::UWorld* PreviousWorld) override;
    };

}
