#include "EnginePCH.h"
#include "RecastHelpers.h"
#include <algorithm>

namespace
{
    FBox MakeNormalizedBox(const FVector& A, const FVector& B)
    {
        return FBox{
            FVector(std::min(A.X, B.X), std::min(A.Y, B.Y), std::min(A.Z, B.Z)),
            FVector(std::max(A.X, B.X), std::max(A.Y, B.Y), std::max(A.Z, B.Z))
        };
    }
}

FVector Kurisu2RecastPoint(const FVector& KurisuPoint)
{
    return FVector(-KurisuPoint[0], KurisuPoint[2], -KurisuPoint[1]);
}

FVector Kurisu2RecastPoint(const float* KurisuPoint)
{
    return FVector(-KurisuPoint[0], KurisuPoint[2], -KurisuPoint[1]);
}

FBox Kurisu2RecastBox(const FBox& KurisuBox)
{
    return MakeNormalizedBox(Kurisu2RecastPoint(KurisuBox.Min), Kurisu2RecastPoint(KurisuBox.Max));
}

FMatrix Kurisu2RecastMatrix()
{
    static const FMatrix TM(
        FVector4(-1.0f, 0.0f, 0.0f, 0.0f),
        FVector4(0.0f, 0.0f, -1.0f, 0.0f),
        FVector4(0.0f, 1.0f, 0.0f, 0.0f),
        FVector4(0.0f, 0.0f, 0.0f, 1.0f)
    );
    return TM;
}

FVector Recast2KurisuPoint(const FVector& RecastPoint)
{
    return FVector(-RecastPoint[0], -RecastPoint[2], RecastPoint[1]);
}

FVector Recast2KurisuPoint(const float* RecastPoint)
{
    return FVector(-RecastPoint[0], -RecastPoint[2], RecastPoint[1]);
}

FBox Recast2KurisuBox(const FBox& RecastBox)
{
    return MakeNormalizedBox(Recast2KurisuPoint(RecastBox.Min), Recast2KurisuPoint(RecastBox.Max));
}

FBox Recast2KurisuBox(const FVector& RecastMin, const FVector& RecastMax)
{
    return MakeNormalizedBox(Recast2KurisuPoint(RecastMin), Recast2KurisuPoint(RecastMax));
}

FBox Recast2KurisuBox(const float* RecastMin, const float* RecastMax)
{
    return MakeNormalizedBox(Recast2KurisuPoint(RecastMin), Recast2KurisuPoint(RecastMax));
}

FMatrix Recast2KurisuMatrix()
{
    static const FMatrix TM(
        FVector4(-1.0f, 0.0f, 0.0f, 0.0f),
        FVector4(0.0f, 0.0f, 1.0f, 0.0f),
        FVector4(0.0f, -1.0f, 0.0f, 0.0f),
        FVector4(0.0f, 0.0f, 0.0f, 1.0f)
    );
    return TM;
}

FColor Recast2KurisuColor(const unsigned int RecastColor)
{
    const uint8 R = (RecastColor & 0xFF);
    const uint8 G = (RecastColor & 0xFF00) >> 8;
    const uint8 B = static_cast<uint8>((RecastColor & 0xFF0000) >> 16);
    const uint8 A = static_cast<uint8>((RecastColor & 0xFF000000) >> 24);
    return FColor(R, G, B, A);	// can't be direct assignation since internally FColor is not RGBA
}
