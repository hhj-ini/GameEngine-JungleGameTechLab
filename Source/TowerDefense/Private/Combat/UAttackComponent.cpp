/**
 * @file UAttackComponent.cpp
 * @brief 공격 컴포넌트의 스텁 구현입니다. 접근자만 채웠고 쿨다운·발사는 C가 채웁니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/UAttackComponent.h"
#include "Engine/AActor.h"

namespace TowerDefense {

    TowerDefense::UAttackComponent::UAttackComponent() = default;

    TowerDefense::UAttackComponent::~UAttackComponent() = default;

    void TowerDefense::UAttackComponent::Tick(float DeltaTime) {
        Engine::UActorComponent::Tick(DeltaTime);
        // TODO(C): mCooldownRemaining 감소. 타워(애님 노티파이 없음)는 여기서 대상 탐색 후 바로 Fire
    }

    bool TowerDefense::UAttackComponent::IsInRange(const Engine::AActor* Target) const {
        // TODO(C): 소유자와 Target 사이 거리 <= mRange
        (void)Target;
        return false;
    }

    bool TowerDefense::UAttackComponent::CanAttack() const {
        return mCooldownRemaining <= 0.0f;
    }

    void TowerDefense::UAttackComponent::BeginAttack(Engine::AActor* Target) {
        // TODO(C): mTarget 저장, 쿨다운 시작. 유닛은 B가 공격 애니를 틀고 "AttackHit" 노티파이에서 Fire를 부름
        (void)Target;
    }

    void TowerDefense::UAttackComponent::Fire() {
        // TODO(C): 발사체 없음 → Combat::ApplyDamage / ApplyRadialDamage, 있음 → 발사체 스폰. 그다음 mOnAttackFired.Broadcast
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

    void TowerDefense::UAttackComponent::SetProjectileClass(const CoreUObject::UClass* ProjectileClass) {
        mProjectileClass = ProjectileClass;
    }

    TowerDefense::UAttackComponent::FAttackFiredDelegate& TowerDefense::UAttackComponent::GetOnAttackFired() {
        return mOnAttackFired;
    }

}
