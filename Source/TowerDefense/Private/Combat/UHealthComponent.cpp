/**
 * @file UHealthComponent.cpp
 * @brief 전투 대상 컴포넌트의 스텁 구현입니다. 등록·접근자만 채웠고 피해 계산은 C가 채웁니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Economy/ATDGameMode.h"

namespace TowerDefense {

    TowerDefense::UHealthComponent::UHealthComponent() = default;

    TowerDefense::UHealthComponent::~UHealthComponent() = default;

    void TowerDefense::UHealthComponent::BeginPlay() {
        Engine::UActorComponent::BeginPlay();
        mHP = mMaxHP;

        if (TowerDefense::ATDGameMode* GameMode{TowerDefense::ATDGameMode::Get(GetOwner())}) {
            GameMode->RegisterCombatant(this);
        }
    }

    void TowerDefense::UHealthComponent::EndPlay() {
        if (TowerDefense::ATDGameMode* GameMode{TowerDefense::ATDGameMode::Get(GetOwner())}) {
            GameMode->UnregisterCombatant(this);
        }

        Engine::UActorComponent::EndPlay();
    }

    void TowerDefense::UHealthComponent::ReceiveDamage(const TowerDefense::FDamageInfo& Info) {
        // TODO(C): HP 차감 → mOnDamaged.Broadcast(Info) → 0 이하가 되는 순간 한 번만 mOnDeath.Broadcast(Instigator)
        (void)Info;
    }

    TowerDefense::ETeam TowerDefense::UHealthComponent::GetTeam() const {
        return mTeam;
    }

    float TowerDefense::UHealthComponent::GetHP() const {
        return mHP;
    }

    float TowerDefense::UHealthComponent::GetMaxHP() const {
        return mMaxHP;
    }

    Int32 TowerDefense::UHealthComponent::GetBounty() const {
        return mBounty;
    }

    bool TowerDefense::UHealthComponent::IsDead() const {
        return mHP <= 0.0f;
    }

    bool UHealthComponent::IsLivingEnemy() const {
        return GetTeam() == ETeam::Enemy && !IsDead();
    }

    TowerDefense::UHealthComponent::FDamagedDelegate& TowerDefense::UHealthComponent::GetOnDamaged() {
        return mOnDamaged;
    }

    TowerDefense::UHealthComponent::FDeathDelegate& TowerDefense::UHealthComponent::GetOnDeath() {
        return mOnDeath;
    }

}
