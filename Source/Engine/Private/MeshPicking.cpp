/**
 * @file MeshPicking.cpp
 * @brief 월드 공간 광선과 CPU 메시 삼각형의 교차 검사에 대한 구현입니다.
 * @ingroup Engine
 */

#include "Core/Types.h"
#include "Engine/MeshPicking.h"
#include "Engine/AActor.h"
#include "Engine/FWorldHit.h"
#include "Engine/Component/UBoxComponent.h"
#include "Engine/Landscape/ULandscapeComponent.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Asset/FMeshData.h"
#include "Core/Math.h"
#include "Core/Math/FRay.h"
#include "Core/Math/FMatrix.h"

namespace Engine {

    namespace {

        bool RaycastPrimitive(UPrimitiveComponent& Primitive, const FRay& Ray, float& Closest) {
            if (auto* Landscape{CoreUObject::Cast<ULandscapeComponent>(&Primitive)}) {
                return Landscape->Raycast(Ray, Closest);
            }

            FMatrix World{Primitive.GetWorldMatrix()};
            if (auto* Box{CoreUObject::Cast<UBoxComponent>(&Primitive)}) {
                // 기본 정육면체의 한 변은 1m입니다. 에디터에서 지정한 상자의 반길이를 적용합니다.
                World = FMatrix::Scale(Box->GetBoxExtent() * 2.0f) * World;
            }
            return RaycastMesh(&Primitive.GetMeshData(), World, Ray, Closest);
        }
    }

    bool RaycastActor(AActor& Actor, const FRay& Ray, float& Closest, FWorldHit& Hit) {
        bool Found{};
        for (const auto& Component : Actor.GetComponents()) {
            auto* Primitive{CoreUObject::Cast<UPrimitiveComponent>(Component.get())};
            if (Primitive == nullptr || !Primitive->IsRaycastEnabled()) {
                continue;
            }

            if (RaycastPrimitive(*Primitive, Ray, Closest)) {
                Hit = {CoreUObject::MakeObjectRef(&Actor), CoreUObject::MakeObjectRef(Primitive),
                    Ray.mOrigin + Ray.mDirection * Closest, Core::FLength::FromBase(Closest)};
                Found = true;
            }
        }
        return Found;
    }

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

}
