#include "EnginePCH.h"
#include "LandscapePicking.h"
#include "LandscapeActor.h"
#include "Terrain/TerrainPicking.h"
#include "Collision/Ray.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Render/LineBatcher.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

namespace
{
    constexpr float MaxPickDistance = 1000000.0f;
    constexpr float RadToDeg = 57.2957795f;

    void FillSurfaceInfo(const FTerrainData& Data, FTerrainHit& Hit)
    {
        Hit.Normal = Data.GetNormal(Hit.Location.X, Hit.Location.Y);

        const float NZ = (std::clamp)(Hit.Normal.Z, -1.0f, 1.0f);
        Hit.SlopeDegrees = std::acos(NZ) * RadToDeg;
        Hit.bWalkable = NZ >= TerrainWalkableNormalZ;            
    }
}

bool PickTerrain(UWorld* World, const FRay& Ray, FTerrainHit& OutHit)
{
    if (!World) return false;

    bool bHit = false;
    float BestDistSq = FLT_MAX;

    for (ULevel* Level : World->GetLevels())
    {
        if (!Level) continue;

        for (AActor* Actor : Level->GetActors())
        {
            ALandscapeActor* Landscape = Cast<ALandscapeActor>(Actor);
            if (!Landscape) 
            { 
                continue; 
            }

            const FTerrainData& Data = Landscape->GetTerrainData();
            FVector Location;
            if (!RayIntersectsTerrain(Data, Ray, MaxPickDistance, Location))
            {
                continue;
            }

            const FVector Diff = Location - Ray.Origin;
            const float DistSq = Diff.X * Diff.X + Diff.Y * Diff.Y + Diff.Z * Diff.Z;
            if (DistSq >= BestDistSq)
            {
                continue;
            }

            BestDistSq = DistSq;
            OutHit.Location = Location;
            OutHit.Landscape = Landscape;
            FillSurfaceInfo(Data, OutHit);
            bHit = true;
        }
    }

    return bHit;
}

bool PickTerrainUnderCursor(UWorld* World, FTerrainHit& OutHit)
{
    if (!GEngine || !World)
    {
        return false;
    }

    FWorldContext* Context = GEngine->GetWorldContextFromWorld(World);
    if (!Context || !Context->GameViewport)
    {
        return false;
    }

    FGameViewportClient* Viewport = Context->GameViewport.get();

    POINT Mouse{};
    if (!::GetCursorPos(&Mouse))
    {
        return false;
    }

    const FRect& Rect = Viewport->GetRect();
    const float LocalX = static_cast<float>(Mouse.x) - Rect.X;
    const float LocalY = static_cast<float>(Mouse.y) - Rect.Y;

    FRay Ray;
    if (!Viewport->ScreenToWorldRay(LocalX, LocalY, &Ray))
    {
        return false;
    }

    return PickTerrain(World, Ray, OutHit);
}

void DrawTerrainHitDebug(FLineBatcher* LineBatcher, const FTerrainHit& Hit, float MarkerSize)
{
    if (!LineBatcher || MarkerSize <= 0.0f) return;

    const float LineLength = MarkerSize * 6.0f;

    const FVector4 MarkerColor = Hit.bWalkable
        ? FVector4(0.2f, 1.0f, 0.2, 1.0f)
        : FVector4(1.0f, 0.2f, 0.2f, 1.0f);

    LineBatcher->AddSphere(Hit.Location, MarkerSize, MarkerColor);
    LineBatcher->AddLine(Hit.Location, Hit.Location + Hit.Normal * LineLength,
        FVector4(1.0f, 0.8f, 0.0f, 1.0f));
    LineBatcher->AddLine(Hit.Location, Hit.Location + FVector(0.0f, 0.0f, LineLength),
        FVector4(0.6f, 0.6f, 0.6f, 1.0f));
}
