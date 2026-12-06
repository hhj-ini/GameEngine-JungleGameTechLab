/**
 * @file CombatLibrary.cpp
 * @brief 전투 공용 함수 구현입니다. 피해·범위 피해·타겟 탐색·예측 조준·탐색 비용 측정을 담습니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/CombatLibrary.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/AActor.h"
#include "Engine/Component/UActorComponent.h"
#include "TowerDefense/Combat/UAttackComponent.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Economy/ATDGameMode.h"

#include <chrono>

namespace {
    TowerDefense::Combat::FTargetQueryStats GTargetQueryStats{};
}

namespace TowerDefense::Combat {
    const FTargetQueryStats& GetTargetQueryStats() 
    {
        return GTargetQueryStats;
    }

    void ResetTargetQueryStats() 
    {
        GTargetQueryStats = FTargetQueryStats{};
    }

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

    TowerDefense::UAttackComponent* FindAttack(const Engine::AActor* Actor) {
        if (Actor == nullptr) {
            return nullptr;
        }

        for (const auto& Component : Actor->GetComponents()) {
            if (auto* Attack{CoreUObject::Cast<TowerDefense::UAttackComponent>(Component.get())}) {
                return Attack;
            }
        }

        return nullptr;
    }

    void ApplyDamage(Engine::AActor* Target, const TowerDefense::FDamageInfo& Info) {
        TowerDefense::UHealthComponent* Health{FindHealth(Target)};

        if (Health == nullptr) {
            return;
        }

        // 공격한 쪽에 공격력 증가 버프가 있으면 여기서 한 번에 곱합니다. 발사체·레이저·장판·벌레·유닛 모두 이 길을 지납니다.
        const TowerDefense::UAttackComponent* Attack{FindAttack(Info.Instigator.Get())};
        const float Multiplier{Attack != nullptr ? Attack->GetDamageMultiplier() : 1.0f};

        if (Multiplier == 1.0f) {
            Health->ReceiveDamage(Info);
            return;
        }

        TowerDefense::FDamageInfo Boosted{Info};
        Boosted.Amount *= Multiplier;
        Health->ReceiveDamage(Boosted);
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

    void ApplyLineDamage(const Engine::AActor* WorldContext, const FVector& Origin, const FVector& Direction, float Length, float Width, TowerDefense::ETeam HitTeam, const TowerDefense::FDamageInfo& Info) {
        const TowerDefense::ATDGameMode* GameMode{TowerDefense::ATDGameMode::Get(WorldContext)};

        if (GameMode == nullptr || Length <= 0.0f || Width <= 0.0f) {
            return;
        }

        // 피해로 대상이 죽으면 목록이 바뀌므로 먼저 대상을 모두 모은 뒤 줍니다(ApplyRadialDamage와 같은 순서).
        Core::TArray<CoreUObject::TObjectRef<Engine::AActor>> Targets{};

        for (const TowerDefense::UHealthComponent* Health : GameMode->GetCombatants()) {
            if (Health == nullptr || Health->IsDead() || Health->GetTeam() != HitTeam) {
                continue;
            }

            Engine::AActor* Owner{Health->GetOwner()};

            if (Owner != nullptr && IsInBeam(Origin, Direction, Length, Width, Owner->GetActorLocation(), Health->GetHitRadius())) {
                Targets.push_back(Owner);
            }
        }

        for (const CoreUObject::TObjectRef<Engine::AActor>& Target : Targets) {
            if (Engine::AActor* Alive{Target.Get()}) {
                ApplyDamage(Alive, Info);
            }
        }
    }

    Core::TArray<Engine::AActor*> FindTargets(const Engine::AActor* WorldContext, const FVector& Center, float Radius, TowerDefense::ETeam HitTeam) 
    {
        const auto Start{ std::chrono::steady_clock::now() };

        Core::TArray<Engine::AActor*> Targets{};
        const TowerDefense::ATDGameMode* GameMode{ TowerDefense::ATDGameMode::Get(WorldContext) };

        if (GameMode == nullptr || Radius < 0.0f) {
            return Targets;
        }


        for (const TowerDefense::UHealthComponent* Health : GameMode->GetCombatants()) 
        {
            if (Health == nullptr || Health->IsDead() || Health->GetTeam() != HitTeam) 
            {
                continue;
            }

            Engine::AActor* Owner{ Health->GetOwner() };
            
            const float Reach{ Radius + Health->GetHitRadius() };

            if (Owner != nullptr && Owner->GetActorLocation().DistanceSquared(Center) <= Reach * Reach) 
            {
                Targets.push_back(Owner);
            }
        }

        // 격자 분할 전후 비교용 비용 누계입니다. GameMode가 1초마다 로그로 남기고 비웁니다.
        ++GTargetQueryStats.Calls;
        GTargetQueryStats.Candidates += GameMode->GetCombatants().size();
        GTargetQueryStats.Seconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - Start).count();

        return Targets;
    }

    Engine::AActor* FindClosestTarget(const Engine::AActor* WorldContext, const FVector& Center, float Radius, TowerDefense::ETeam HitTeam) {
        Engine::AActor* Closest{};
        float ClosestDistanceSquared{};

        for (Engine::AActor* Target : FindTargets(WorldContext, Center, Radius, HitTeam)) {
            // 전장의 안개가 숨긴 적은 시야 밖이므로 자동 조준 대상이 아닙니다.
            if (!Target->IsVisible()) {
                continue;
            }

            const float DistanceSquared{ Target->GetActorLocation().DistanceSquared(Center) };

            if (Closest == nullptr || DistanceSquared < ClosestDistanceSquared) {
                Closest = Target;
                ClosestDistanceSquared = DistanceSquared;
            }
        }

        return Closest;
    }

    bool PredictInterceptPoint(const FVector& Origin, const FVector& TargetLocation, const FVector& TargetVelocity, float Speed, FVector& OutPoint)
    {
        constexpr float Epsilon{ 1.0e-4f };

        if (Speed <= 0.0f) 
        {
            return false;
        }

        const FVector ToTarget{ TargetLocation - Origin };
        const float A{ TargetVelocity.Dot(TargetVelocity) - Speed * Speed };
        const float B{ 2.0f * ToTarget.Dot(TargetVelocity) };
        const float C{ ToTarget.Dot(ToTarget) };

        float Time{ -1.0f };

        if (std::abs(A) < Epsilon) 
        {
            // 대상 속력 = 발사체 속력이면 1차식 B·t + C = 0 입니다.
            if (std::abs(B) > Epsilon) 
            {
                Time = -C / B;
            }
        }
        else 
        {
            const float Discriminant{ B * B - 4.0f * A * C };

            if (Discriminant < 0.0f) 
            {
                return false;
            }

            const float Root{ std::sqrt(Discriminant) };
            const float T1{ (-B - Root) / (2.0f * A) };
            const float T2{ (-B + Root) / (2.0f * A) };

            // 두 해 중 가장 작은 양수 해를 씁니다.
            if (T1 > 0.0f && (T2 <= 0.0f || T1 < T2)) 
            {
                Time = T1;
            }
            else if (T2 > 0.0f) 
            {
                Time = T2;
            }
        }

        if (Time <= 0.0f) 
        {
            return false;
        }

        OutPoint = TargetLocation + TargetVelocity * Time;
        return true;

    }

}
