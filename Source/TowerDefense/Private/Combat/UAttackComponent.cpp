/**
 * @file UAttackComponent.cpp
 * @brief 공격 컴포넌트의 스텁 구현입니다. 접근자만 채웠고 쿨다운·발사는 C가 채웁니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/UAttackComponent.h"
#include "Engine/AActor.h"
#include "TowerDefense/Combat/CombatLibrary.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include <algorithm>

namespace TowerDefense {

    TowerDefense::UAttackComponent::UAttackComponent() = default;

    TowerDefense::UAttackComponent::~UAttackComponent() = default;

    void TowerDefense::UAttackComponent::Tick(float DeltaTime) {
        Engine::UActorComponent::Tick(DeltaTime);
        mCooldownRemaining = std::max(mCooldownRemaining - DeltaTime, 0.0f);
    }

    bool TowerDefense::UAttackComponent::IsInRange(const Engine::AActor* Target) const 
    {
        const Engine::AActor* Owner{ GetOwner() };

        if (Owner == nullptr || Target == nullptr) {
            return false;
        }

        const TowerDefense::UHealthComponent* TargetHealth{ TowerDefense::Combat::FindHealth(Target) };
        const float Reach{ mRange + (TargetHealth != nullptr ? TargetHealth->GetHitRadius() : 0.0f) };

        return Owner->GetActorLocation().DistanceSquared(Target->GetActorLocation()) <= Reach * Reach;
    }

    bool TowerDefense::UAttackComponent::CanAttack() const {
        return mCooldownRemaining <= 0.0f;
    }

    void TowerDefense::UAttackComponent::BeginAttack(Engine::AActor* Target) {
        // 유닛은 이 뒤에 B가 공격 애니를 틀고, "AttackHit" 노티파이에서 Fire를 부름
        if (Target == nullptr || !CanAttack()) {
            return;
        }

        const TowerDefense::UHealthComponent* Health{ TowerDefense::Combat::FindHealth(Target) };

        if (Health == nullptr || Health->IsDead()) {
            return;
        }

        mTarget = Target;
        mCooldownRemaining = mCooldown;
    }

    void TowerDefense::UAttackComponent::Fire() {
        Engine::AActor* Target{ mTarget.Get() };
        const TowerDefense::UHealthComponent* TargetHealth{ TowerDefense::Combat::FindHealth(Target) };

        // 애니 도중 대상이 이미 죽었거나 사라졌으면 헛스윙으로 끝냅니다.
        if (TargetHealth == nullptr || TargetHealth->IsDead()) {
            mTarget = nullptr;
            return;
        }

        TowerDefense::FDamageInfo Info{};
        Info.Amount = mDamage;
        Info.Instigator = GetOwner();
        Info.HitLocation = Target->GetActorLocation();

        const TowerDefense::ETeam TargetTeam{ TargetHealth->GetTeam() };

        // 피해로 대상이 파괴될 수 있으므로 발사 이벤트(D)를 먼저 보냅니다.
        mOnAttackFired.Broadcast(Target);

        // TODO(C): mProjectileClass가 있으면 발사체 스폰 (작업 6). 지금은 항상 즉시 판정입니다.
        if (mSplashRadius > 0.0f) {
            TowerDefense::Combat::ApplyRadialDamage(GetOwner(), Info.HitLocation, mSplashRadius, TargetTeam, Info);
        }
        else {
            TowerDefense::Combat::ApplyDamage(Target, Info);
        }
    }

    float TowerDefense::UAttackComponent::GetRange() const {
        return mRange;
    }

    float TowerDefense::UAttackComponent::GetDamage() const {
        return mDamage;
    }

    float TowerDefense::UAttackComponent::GetCooldown() const {
        return mCooldown;
    }

    float TowerDefense::UAttackComponent::GetSplashRadius() const {
        return mSplashRadius;
    }

    Engine::AActor* TowerDefense::UAttackComponent::GetTarget() const {
        return mTarget.Get();
    }

    void UAttackComponent::SetRange(float Range)
    {
        mRange = Range;
    }

    void UAttackComponent::SetDamage(float Damage)
    {
        mDamage = Damage;
    }

    void UAttackComponent::SetCooldown(float Cooldown)
    {
        mCooldown = Cooldown;
    }

    void TowerDefense::UAttackComponent::SetProjectileClass(const CoreUObject::UClass* ProjectileClass) {
        mProjectileClass = ProjectileClass;
    }

    TowerDefense::UAttackComponent::FAttackFiredDelegate& TowerDefense::UAttackComponent::GetOnAttackFired() {
        return mOnAttackFired;
    }

}
