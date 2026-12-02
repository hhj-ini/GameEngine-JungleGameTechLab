#include "EnginePCH.h"
#include "TerrainPicking.h"
#include "TerrainData.h"
#include "Math/EngineMath.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

namespace
{
    bool ClipRayToBox(const FRay& Ray, const FVector& Min, const FVector& Max, float& OutEnter, float& OutExit)
    {
		const float O[3] = { Ray.Origin.X, Ray.Origin.Y, Ray.Origin.Z };
		const float D[3] = { Ray.Direction.X, Ray.Direction.Y, Ray.Direction.Z };
		const float Lo[3] = { Min.X, Min.Y, Min.Z };
		const float Hi[3] = { Max.X, Max.Y, Max.Z };

		float Enter = 0.0f;
		float Exit = FLT_MAX;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			if (std::abs(D[Axis]) < 1e-8f)
			{
				// 이 축과 평행하면, 시작점이 범위 밖일 때 영영 못 들어간다
				if (O[Axis] < Lo[Axis] || O[Axis] > Hi[Axis]) return false;
				continue;
			}
			float T0 = (Lo[Axis] - O[Axis]) / D[Axis];
			float T1 = (Hi[Axis] - O[Axis]) / D[Axis];
			if (T0 > T1) std::swap(T0, T1);
			Enter = (FMath::Max(Enter, T0));
			Exit = (FMath::Min(Exit, T1));
			if (Enter > Exit) return false;
		}
		OutEnter = Enter;
		OutExit = Exit;
		return true;
    }

	// 점이 지형 표면보다 얼마나 위에 있는지 (양수 = 위). 지형 XY 범위 밖이면 false.
	bool HeightAboveTerrain(const FTerrainData& Data, const FVector& P, float& OutDelta)
	{
		float SurfaceZ;
		if (!Data.GetHeight(P.X, P.Y, SurfaceZ)) return false;
		OutDelta = P.Z - SurfaceZ;
		return true;
	}
}

bool RayIntersectsTerrain(const FTerrainData& Data, const FRay& InRay, float MaxDistance, FVector& OutLocation)
{
	if (Data.SizeX < 2 || Data.SizeY < 2 || Data.Heights.Num() == 0 || Data.CellSize <= 0.0f)
		return false;

	// 방향을 정규화해서 t가 월드 거리가 되게함
	const FVector Dir = InRay.Direction.GetSafeNormal();
	if (Dir.Length() < 0.5f) return false;
	const FRay Ray{ InRay.Origin, Dir };

	// 지형 전체 박스로 탐색구간을 줄임
	const FVector BoxMin = Data.Origin;
	const FVector BoxMax = Data.Origin + FVector(
		(Data.SizeX - 1) * Data.CellSize,
		(Data.SizeY - 1) * Data.CellSize,
		Data.HeightScale);

	float TStart, TEnd;
	if (!ClipRayToBox(Ray, BoxMin, BoxMax, TStart, TEnd)) return false;
	TEnd = (std::min)(TEnd, MaxDistance);
	if (TStart > TEnd) return false;

	// 반 칸 간격으로 전진
	// 지형 위에서 지형 아래로 바뀌는 구간을 찾는다
	const float Step = Data.CellSize * 0.5f;

	float PrevT = TStart;
	float PrevDelta = 0.0f;
	bool bPrevValid = HeightAboveTerrain(Data, Ray.PointAt(PrevT), PrevDelta);

	for (float T = TStart + Step; ; T += Step)
	{
		const bool bLast = (T >= TEnd);
		if (bLast) T = TEnd;

		float Delta = 0.0f;
		const bool bValid = HeightAboveTerrain(Data, Ray.PointAt(T), Delta);

		if (bPrevValid && bValid && PrevDelta > 0.0f && Delta <= 0.0f)
		{
			// 이진 탐색
			float Above = PrevT;   // 항상 지형 위
			float Below = T;       // 항상 지형 아래
			for (int32 Iter = 0; Iter < 16; ++Iter)
			{
				const float Mid = (Above + Below) * 0.5f;
				float MidDelta;
				if (HeightAboveTerrain(Data, Ray.PointAt(Mid), MidDelta) && MidDelta > 0.0f)
					Above = Mid;
				else
					Below = Mid;
			}

			OutLocation = Ray.PointAt(Below);
			Data.GetHeight(OutLocation.X, OutLocation.Y, OutLocation.Z);   // 표면에 붙이기
			return true;
		}

		if (bLast) break;
		PrevT = T;
		PrevDelta = Delta;
		bPrevValid = bValid;
	}
	return false;

}
