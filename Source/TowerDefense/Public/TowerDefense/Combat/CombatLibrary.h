/**
 * @file CombatLibrary.h
 * @brief 피해 적용과 타겟 탐색 공용 함수입니다. 아군·적·타워·발사체가 모두 이 함수만 씁니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "Core/Types.h"
#include "TowerDefense/Core/TowerDefenseTypes.h"

#include <cmath>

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
     * @brief 한 점이 빔(길쭉한 띠) 안에 있는지 검사합니다. 높이(z)는 보지 않고 바닥 위에서만 잽니다.
     * @param[in] Origin 빔이 시작하는 점입니다.
     * @param[in] Direction 빔 방향입니다. 수평 성분만 쓰고 길이는 몰라도 됩니다. 수평 성분이 없으면 false입니다.
     * @param[in] Length 시작점에서 끝까지의 길이(m)입니다.
     * @param[in] Width 빔의 전체 폭(m)입니다.
     * @param[in] Point 검사할 점입니다.
     * @param[in] PointRadius 점의 몸집 반지름(m)입니다. 몸집 가장자리가 띠에 닿으면 안에 있는 것으로 봅니다.
     * @details 예: Origin (0,0), Direction +X, Length 10, Width 1.4 일 때 (5, 0.6)은 true(옆으로 0.7 이내), (5, 1.2)는 false이고,
     *          몸집 0.85인 점은 (5, 1.2)도 true입니다(0.7 + 0.85 이내).
     */
    inline bool IsInBeam(const FVector& Origin, const FVector& Direction, float Length, float Width, const FVector& Point, float PointRadius) {
        const float DirectionLength{std::sqrt(Direction.x * Direction.x + Direction.y * Direction.y)};

        if (DirectionLength < 1.0e-4f) {
            return false;
        }

        const float Dx{Direction.x / DirectionLength};
        const float Dy{Direction.y / DirectionLength};
        const float Ox{Point.x - Origin.x};
        const float Oy{Point.y - Origin.y};
        const float Along{Ox * Dx + Oy * Dy};
        const float Side{std::fabs(-Ox * Dy + Oy * Dx)};

        return Along >= -PointRadius && Along <= Length + PointRadius && Side <= Width * 0.5f + PointRadius;
    }

    /**
     * @brief Origin에서 Direction 쪽으로 Length만큼, Width 폭의 띠 안에 있는 HitTeam 대상 모두에게 피해를 줍니다.
     * @details 빔처럼 일직선으로 꿰뚫는 공격에 씁니다. 띠 안의 대상은 앞뒤 순서와 상관없이 모두 같은 피해를 받습니다.
     */
    void ApplyLineDamage(const Engine::AActor* WorldContext, const FVector& Origin, const FVector& Direction, float Length, float Width, TowerDefense::ETeam HitTeam, const TowerDefense::FDamageInfo& Info);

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
