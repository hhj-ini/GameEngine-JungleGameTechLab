/**
 * @file MeshPicking.h
 * @brief 월드 공간 광선과 CPU 메시 삼각형의 교차 검사에 대한 선언입니다.
 * @ingroup Engine
 */

#pragma once

#include "Core/Types.h"

namespace Asset {
    struct FMeshData;
}

struct FMatrix;
struct FRay;
struct FVector;

namespace Engine {

    class AActor;
    struct FWorldHit;

    /** @brief 정규화한 광선으로 한 액터의 피킹 가능한 표면을 검사하고 가장 가까운 결과를 갱신합니다. */
    bool RaycastActor(AActor& Actor, const FRay& Ray, float& Closest, FWorldHit& Hit);

    /**
     * @brief 월드 변환을 적용한 메시의 모든 삼각형과 광선의 최근접 교차를 검사합니다.
     * @param[in] Mesh 검사할 CPU 메시입니다.
     * @param[in] World 메시의 월드 변환 행렬입니다.
     * @param[in] Ray 월드 공간 광선입니다.
     * @param[out] Distance 최근접 교차 거리의 출력입니다.
     * @return 최근접 교차를 찾으면 true이며 Distance에 월드 거리를 기록합니다.
     */
    bool RaycastMesh(const Asset::FMeshData* Mesh, const FMatrix& World, const FRay& Ray, float& Distance);

    /**
     * @brief 월드 공간 광선과 캡슐 표면의 가장 가까운 교차를 검사합니다. 광선이 안에서 출발하면 나가는 면을 찾습니다.
     * @param[in] Start 원기둥 축의 한쪽 끝이며 그 끝 반구의 중심입니다.
     * @param[in] End 원기둥 축의 다른 쪽 끝입니다. Start와 같으면 구입니다.
     * @param[in] Radius 캡슐 반지름입니다.
     * @param[in] Ray 월드 공간 광선입니다.
     * @param[in,out] Distance 검사할 최대 거리이며, 더 가까운 교차를 찾으면 그 거리로 바꿉니다.
     * @return 더 가까운 교차를 찾으면 true입니다.
     */
    bool RaycastCapsule(const FVector& Start, const FVector& End, float Radius, const FRay& Ray, float& Distance);

}
