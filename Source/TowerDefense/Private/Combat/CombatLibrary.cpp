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
#include "TowerDefense/Economy/ATDGameMode.h"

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
        Core::TArray<CoreUObject::TObjectRef<Engine::AActor>> Targets{};

        for (Engine::AActor* Target : FindTargets(WorldContext, Center, Radius, HitTeam))
        {
            Targets.push_back(Target);
        }

        for (const CoreUObject::TObjectRef<Engine::AActor>& Target : Targets)
        {
            if (Engine::AActor * Alive{ Target.Get() })
            {
                ApplyDamage(Alive, Info);
            }
        }
    }

    Core::TArray<Engine::AActor*> FindTargets(const Engine::AActor* WorldContext, const FVector& Center, float Radius, TowerDefense::ETeam HitTeam) {
        Core::TArray<Engine::AActor*> Targets{};
        const TowerDefense::ATDGameMode* GameMode{ TowerDefense::ATDGameMode::Get(WorldContext) };

        if (GameMode == nullptr || Radius < 0.0f) {
            return Targets;
        }

        // 제곱 거리로 비교해 sqrt를 피합니다. 대상이 많아지면 이 반복을 격자 분할로 바꿉니다(시그니처 유지).
        const float RadiusSquared{ Radius * Radius };

        for (const TowerDefense::UHealthComponent* Health : GameMode->GetCombatants()) {
            if (Health == nullptr || Health->IsDead() || Health->GetTeam() != HitTeam) {
                continue;
            }

            Engine::AActor* Owner{ Health->GetOwner() };

            if (Owner != nullptr && Owner->GetActorLocation().DistanceSquared(Center) <= RadiusSquared) {
                Targets.push_back(Owner);
            }
        }

        return Targets;
    }

    Engine::AActor* FindClosestTarget(const Engine::AActor* WorldContext, const FVector& Center, float Radius, TowerDefense::ETeam HitTeam) {
        Engine::AActor* Closest{};
        float ClosestDistanceSquared{};

        for (Engine::AActor* Target : FindTargets(WorldContext, Center, Radius, HitTeam)) {
            const float DistanceSquared{ Target->GetActorLocation().DistanceSquared(Center) };

            if (Closest == nullptr || DistanceSquared < ClosestDistanceSquared) {
                Closest = Target;
                ClosestDistanceSquared = DistanceSquared;
            }
        }

        return Closest;
    }

}
