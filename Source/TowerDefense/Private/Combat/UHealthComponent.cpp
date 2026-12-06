/**
 * @file UHealthComponent.cpp
 * @brief 전투 대상 컴포넌트 구현입니다. 체력·팀·몸집과 피해 처리, 사망 시 보상 알림을 담습니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "Core/Math.h"

#include <algorithm>
#include <cmath>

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
        if (mTeam == TowerDefense::ETeam::Neutral || IsDead() || Info.Amount <= 0.0f)
        {
            return;
        }


        const float before = mHP;
        mHP = std::max(mHP - Info.Amount, 0.0f);
        // 실제로 잃은 체력만 집계하고, 본진 파괴로 결과 화면이 열리기 전에 기록한다.
        if (mTeam == ETeam::Enemy) {
            if (auto* mode = ATDGameMode::Get(GetOwner())) mode->RecordDamage(*this, Info.Instigator.Get(), before - mHP);
        }
        mOnDamaged.Broadcast(Info);
    
        if (IsDead())
        {
            // 보상 먼저
            if (TowerDefense::ATDGameMode * GameMode{ TowerDefense::ATDGameMode::Get(GetOwner()) }) {
                GameMode->NotifyCombatantDied(this);
            }

            mOnDeath.Broadcast(Info.Instigator.Get());
        }
    }

    TowerDefense::ETeam TowerDefense::UHealthComponent::GetTeam() const {
        return mTeam;
    }

    void UHealthComponent::SetTeam(TowerDefense::ETeam Team)
    {
        mTeam = Team;
    }

    float TowerDefense::UHealthComponent::GetHP() const {
        return mHP;
    }

    float TowerDefense::UHealthComponent::GetMaxHP() const {
        return mMaxHP;
    }

    void UHealthComponent::SetMaxHP(float MaxHP)
    {
        mMaxHP = MaxHP;
    }

    void UHealthComponent::Heal(float Amount)
    {
        if (IsDead() || Amount <= 0.0f) {
            return;
        }

        mHP = std::min(mHP + Amount, mMaxHP);
    }

    void UHealthComponent::SetHP(float HP)
    {
        if (IsDead() || !std::isfinite(HP)) {
            return;
        }

        mHP = std::clamp(HP, std::min(1.0f, mMaxHP), mMaxHP);
    }

    Int32 TowerDefense::UHealthComponent::GetBounty() const {
        return mBounty;
    }

    bool TowerDefense::UHealthComponent::IsDead() const {
        return mHP <= 0.0f;
    }


    float UHealthComponent::GetHitRadius() const
    {
        return mHitRadius;
    }

    void UHealthComponent::SetHitRadius(float InHitRadius)
    {
        mHitRadius = InHitRadius;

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
