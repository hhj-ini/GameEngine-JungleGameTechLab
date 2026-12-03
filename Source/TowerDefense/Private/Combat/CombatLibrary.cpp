/**
 * @file CombatLibrary.cpp
 * @brief 전투 공용 함수의 스텁 구현입니다. FindHealth와 ApplyDamage 연결만 채웠고 범위 판정·탐색은 C가 채웁니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/CombatLibrary.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/AActor.h"
#include "Engine/Component/UActorComponent.h"
#include "TowerDefense/Combat/UHealthComponent.h"

namespace TowerDefense::Combat {

    TowerDefense::UHealthComponent* FindHealth(const Engine::AActor* Actor) {
        if (Actor == nullptr) {
            return nullptr;
        }

        for (const auto& Component : Actor->GetComponents()) {
            if (auto* Health{CoreUObject::Cast<TowerDefense::UHealthComponent>(Component.get())}) {
                return Health;
            }
        }

        return nullptr;
    }

    void ApplyDamage(Engine::AActor* Target, const TowerDefense::FDamageInfo& Info) {
        if (TowerDefense::UHealthComponent* Health{FindHealth(Target)}) {
            Health->ReceiveDamage(Info);
        }
    }

    void ApplyRadialDamage(const Engine::AActor* WorldContext, const FVector& Center, float Radius, TowerDefense::ETeam HitTeam, const TowerDefense::FDamageInfo& Info) {
        // TODO(C): FindTargets로 찾은 대상마다 ApplyDamage
        (void)WorldContext;
        (void)Center;
        (void)Radius;
        (void)HitTeam;
        (void)Info;
    }

    Core::TArray<Engine::AActor*> FindTargets(const Engine::AActor* WorldContext, const FVector& Center, float Radius, TowerDefense::ETeam HitTeam) {
        // TODO(C): ATDGameMode::Get(WorldContext)->GetCombatants()를 훑어 살아 있고 Team == HitTeam이며 거리 <= Radius인 소유자 액터 모으기
        (void)WorldContext;
        (void)Center;
        (void)Radius;
        (void)HitTeam;
        return {};
    }

    Engine::AActor* FindClosestTarget(const Engine::AActor* WorldContext, const FVector& Center, float Radius, TowerDefense::ETeam HitTeam) {
        // TODO(C): FindTargets 결과 중 Center에 가장 가까운 것
        (void)WorldContext;
        (void)Center;
        (void)Radius;
        (void)HitTeam;
        return nullptr;
    }

}
