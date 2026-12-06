/**
 * @file CombatLibrary.h
 * @brief 피해 적용과 타겟 탐색 공용 함수입니다. 아군·적·타워·발사체가 모두 이 함수만 씁니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "Core/Types.h"
#include "TowerDefense/Core/TowerDefenseTypes.h"

namespace TowerDefense {
    class UHealthComponent;
    class UAttackComponent;
}

/**
 * @brief 전투 공용 함수입니다. (소유: C)
 * @details 엔진에 범위 Overlap 조회가 없으므로 FindTargets는 GameMode의 전투 대상 목록을 거리로 훑습니다.
 *          처음엔 단순 반복이고, 느려지면 내부만 격자 분할로 바꿉니다(시그니처는 유지).
 *          WorldContext는 "어느 월드의 GameMode 목록을 볼지" 정하는 용도로, 보통 호출하는 액터 자신을 넘깁니다.
 */
namespace TowerDefense::Combat {
    struct FTargetQueryStats {
        Uint64 Calls{};
        Uint64 Candidates{};
        double Seconds{};
    };

    const FTargetQueryStats& GetTargetQueryStats();
    void ResetTargetQueryStats();

    /**
     * @brief 액터에 붙은 UHealthComponent를 찾습니다. 없으면 전투 대상이 아닙니다.
     */
    TowerDefense::UHealthComponent* FindHealth(const Engine::AActor* Actor);

    /**
     * @brief 액터에 붙은 UAttackComponent를 찾습니다. 없으면 nullptr입니다.
     */
    TowerDefense::UAttackComponent* FindAttack(const Engine::AActor* Actor);

    /**
     * @brief 대상 하나에 피해를 줍니다. Info.Instigator에 공격력 증가 버프가 있으면 그 배율을 곱합니다.
     */
    void ApplyDamage(Engine::AActor* Target, const TowerDefense::FDamageInfo& Info);

    /**
     * @brief Center에서 Radius 안에 있는 HitTeam 대상 모두에게 피해를 줍니다.
     */
    void ApplyRadialDamage(const Engine::AActor* WorldContext, const FVector& Center, float Radius, TowerDefense::ETeam HitTeam, const TowerDefense::FDamageInfo& Info);

    /**
     * @brief Center에서 Radius 안에 있는, 살아 있는 HitTeam 대상을 모두 찾습니다.
     */
    Core::TArray<Engine::AActor*> FindTargets(const Engine::AActor* WorldContext, const FVector& Center, float Radius, TowerDefense::ETeam HitTeam);

    /**
     * @brief Center에서 Radius 안에 있는, 가장 가까운 HitTeam 대상을 찾습니다. 없으면 nullptr입니다.
     */
    Engine::AActor* FindClosestTarget(const Engine::AActor* WorldContext, const FVector& Center, float Radius, TowerDefense::ETeam HitTeam);

    bool PredictInterceptPoint(const FVector& Origin, const FVector& TargetLocation, const FVector& TargetVelocity, float Speed, FVector& OutPoint);

}
