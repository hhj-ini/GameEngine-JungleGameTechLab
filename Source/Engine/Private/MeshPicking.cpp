/**
 * @file MeshPicking.cpp
 * @brief 월드 공간 광선과 CPU 메시 삼각형의 교차 검사에 대한 구현입니다.
 * @ingroup Engine
 */

#include "Core/Types.h"
#include "Engine/MeshPicking.h"
#include "Asset/FMeshData.h"
#include "Core/Math.h"
#include "Core/Math/FRay.h"
#include "Core/Math/FMatrix.h"
#include "Core/Math/FVector.h"

#include <cmath>

namespace Engine {

    /**
     * @brief 월드 변환을 적용한 메시의 모든 삼각형과 광선의 최근접 교차를 검사합니다.
     * @param[in] Mesh 검사할 CPU 메시입니다.
     * @param[in] World 메시의 월드 변환 행렬입니다.
     * @param[in] Ray 월드 공간 광선입니다.
     * @param[out] Distance 최근접 교차 거리의 출력입니다.
     * @return 최근접 교차를 찾으면 true이며 Distance에 월드 거리를 기록합니다.
     */
    bool RaycastMesh(const Asset::FMeshData* Mesh, const FMatrix& World, const FRay& Ray, float& Distance) {
        if (Mesh == nullptr || !Mesh->GetBounds().Transformed(World).Intersects(Ray, Distance)) {
            return false;
        }

        FMatrix Inverse{};

        if (!World.TryInverse(Inverse)) {
            return false;
        }

        const FRay Local{Inverse.TransformPosition(Ray.mOrigin), Inverse.TransformVector(Ray.mDirection)};
        bool Found{};

        for (Index_t Index{}; Index + 2 < Mesh->GetIndices().size(); Index += 3) {
            const FVector A{Mesh->GetPositions()[Mesh->GetIndices()[Index]]};
            const FVector B{Mesh->GetPositions()[Mesh->GetIndices()[Index + 1]]};
            const FVector C{Mesh->GetPositions()[Mesh->GetIndices()[Index + 2]]};
            float HitDistance{};

            if (Core::Math::IntersectTriangle(Local, A, B, C, HitDistance) && HitDistance < Distance) {
                Distance = HitDistance;
                Found = true;
            }
        }

        return Found;
    }

    bool RaycastCapsule(const FVector& Start, const FVector& End, float Radius, const FRay& Ray, float& Distance) {
        if (!(Radius > 0.0f)) {
            return false;
        }

        // 먼 거리에서 반지름의 제곱이 자릿수 오차에 묻히지 않도록 배정밀도로 계산합니다.
        const auto Dot{[](const Core::TStaticArray<double, 3>& A, const Core::TStaticArray<double, 3>& B) {
            return A[0] * B[0] + A[1] * B[1] + A[2] * B[2];
        }};
        const auto Subtract{[](const FVector& A, const FVector& B) {
            return Core::TStaticArray<double, 3>{static_cast<double>(A.x) - B.x, static_cast<double>(A.y) - B.y, static_cast<double>(A.z) - B.z};
        }};

        const Core::TStaticArray<double, 3> Axis{Subtract(End, Start)};
        const Core::TStaticArray<double, 3> Direction{Ray.mDirection.x, Ray.mDirection.y, Ray.mDirection.z};
        const Core::TStaticArray<double, 3> FromStart{Subtract(Ray.mOrigin, Start)};
        const Core::TStaticArray<double, 3> FromEnd{Subtract(Ray.mOrigin, End)};
        const double AxisLengthSquared{Dot(Axis, Axis)};
        const bool Sphere{AxisLengthSquared <= 1.0e-12};
        const double RadiusSquared{static_cast<double>(Radius) * Radius};
        bool Found{};

        // 교차 위치를 축에 투영한 값이며 0이 Start, 1이 End입니다.
        const auto Along{[&](double T) {
            return Sphere ? 0.0 : (Dot(FromStart, Axis) + T * Dot(Direction, Axis)) / AxisLengthSquared;
        }};

        // A t^2 + 2 HalfB t + C = 0의 두 근 가운데 해당 면에 속하는 앞쪽 교차를 받아들입니다.
        const auto Consider{[&](double A, double HalfB, double C, const auto& Belongs) {
            const double Discriminant{HalfB * HalfB - A * C};

            if (A <= 1.0e-12 || Discriminant < 0.0) {
                return;
            }

            const double Root{std::sqrt(Discriminant)};

            for (const double T : {(-HalfB - Root) / A, (-HalfB + Root) / A}) {
                if (T >= 0.0 && T < Distance && Belongs(Along(T))) {
                    Distance = static_cast<float>(T);
                    Found = true;
                }
            }
        }};

        const double DirectionSquared{Dot(Direction, Direction)};

        if (!Sphere) {
            const double DirectionAlong{Dot(Direction, Axis)};
            const double OriginAlong{Dot(FromStart, Axis)};

            Consider(DirectionSquared - DirectionAlong * DirectionAlong / AxisLengthSquared, Dot(FromStart, Direction) - OriginAlong * DirectionAlong / AxisLengthSquared, Dot(FromStart, FromStart) - OriginAlong * OriginAlong / AxisLengthSquared - RadiusSquared, [](double S) {
                return S >= 0.0 && S <= 1.0;
            });
        }

        Consider(DirectionSquared, Dot(FromStart, Direction), Dot(FromStart, FromStart) - RadiusSquared, [Sphere](double S) {
            return Sphere || S <= 0.0;
        });
        Consider(DirectionSquared, Dot(FromEnd, Direction), Dot(FromEnd, FromEnd) - RadiusSquared, [Sphere](double S) {
            return Sphere || S >= 1.0;
        });

        return Found;
    }

}
