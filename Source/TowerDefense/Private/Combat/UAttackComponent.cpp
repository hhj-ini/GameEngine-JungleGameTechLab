/**
 * @file UAttackComponent.cpp
 * @brief 공격 컴포넌트 구현입니다. 쿨다운·사거리·발사(즉시 판정 또는 발사체)·예측 조준을 담습니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/UAttackComponent.h"
#include "Engine/AActor.h"
#include "TowerDefense/Combat/CombatLibrary.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/UClass.h"
#include "Engine/UWorld.h"
#include "TowerDefense/Combat/ATDBuffField.h"
#include "TowerDefense/Combat/ATDProjectile.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Economy/TowerDefenseBalance.h"
#include "TowerDefense/Units/ATDUnit.h"

#include <algorithm>

namespace TowerDefense {

    TowerDefense::UAttackComponent::UAttackComponent() = default;

    TowerDefense::UAttackComponent::~UAttackComponent() = default;

    void UAttackComponent::BeginPlay() {
        Engine::UActorComponent::BeginPlay();
        if (!mAreaFireNotify.empty() && GetOwner() != nullptr) {
            GetOwner()->GetOnAnimNotify().AddDynamic(this, &UAttackComponent::HandleAreaFireNotify);
        }
    }

    void UAttackComponent::EndPlay() {
        if (GetOwner() != nullptr) {
            GetOwner()->GetOnAnimNotify().RemoveAll(this);
        }

        // 오라 장판은 주인과 함께 지웁니다.
        if (Engine::AActor* Field{mAuraField.Get()}) {
            Field->Destroy();
        }
        mAuraField = {};

        Engine::UActorComponent::EndPlay();
    }

    FVector UAttackComponent::GetBlastCenter() const {
        return GetOwner()->GetActorTransform().TransformPositionNoScale(mBlastOffset);
    }

    void UAttackComponent::HandleAreaFireNotify(const Core::FString& Name) {
        if (Name != mAreaFireNotify || mSplashRadius <= 0.0f || !CanAttack()) {
            return;
        }
        const auto* Health = Combat::FindHealth(GetOwner());
        if (Health == nullptr || Health->IsDead() || Health->GetTeam() == ETeam::Neutral) {
            return;
        }
        mCooldownRemaining = mCooldown;
        FDamageInfo Info{};
        Info.Amount = mDamage;
        Info.Instigator = GetOwner();
        Info.HitLocation = GetBlastCenter();
        const ETeam HitTeam = Health->GetTeam() == ETeam::Enemy ? ETeam::Ally : ETeam::Enemy;
        Combat::ApplyRadialDamage(GetOwner(), Info.HitLocation, mSplashRadius, HitTeam, Info);
    }

    void TowerDefense::UAttackComponent::Tick(float DeltaTime) 
    {
        Engine::UActorComponent::Tick(DeltaTime);
        if (mCooldownRemaining > 0) {
            const auto* Unit{CoreUObject::Cast<ATDUnit>(GetOwner())};
            const float Rate{Unit ? Unit->GetBasicAttackRate() : 1.0f};
            mCooldownRemaining = std::max(mCooldownRemaining - DeltaTime * Rate, 0.0f);
        }

        // 공격력 증가 버프는 범위를 벗어나 다시 걸리지 않으면 끝납니다.
        if (mDamageBuffRemaining > 0.0f) {
            mDamageBuffRemaining = std::max(mDamageBuffRemaining - DeltaTime, 0.0f);
            if (mDamageBuffRemaining <= 0.0f) {
                mDamageBuff = 1.0f;
            }
        }

        UpdateAura(DeltaTime);

        // 대상 속도 추정: 같은 대상을 연속으로 보고 있으면 (위치 변화 / 시간)입니다.
        Engine::AActor* Target{ mTarget.Get() };

        if (Target == nullptr) 
        {
            mTrackedTarget = nullptr;
            return;
        }

        const FVector Location{ Target->GetActorLocation() };

        if (mTrackedTarget.Get() == Target && DeltaTime > 0.0f) 
        {
            mTrackedVelocity = (Location - mTrackedLocation) * (1.0f / DeltaTime);
        }
        else 
        {
            mTrackedTarget = Target;
            mTrackedVelocity = FVector{};
        }

        mTrackedLocation = Location;
    }

    void UAttackComponent::UpdateAura(float DeltaTime) {
        if (mAuraRadius <= 0.0f) {
            return;
        }

        Engine::AActor* Owner{GetOwner()};
        const TowerDefense::UHealthComponent* Self{TowerDefense::Combat::FindHealth(Owner)};
        const TowerDefense::ATDGameMode* GameMode{TowerDefense::ATDGameMode::Get(Owner)};
        auto* Field{CoreUObject::Cast<TowerDefense::ATDBuffField>(mAuraField.Get())};

        // 주인이 죽었거나 게임이 끝나면 장판을 걷고 버프도 더 걸지 않습니다.
        if (Owner == nullptr || Self == nullptr || GameMode == nullptr || Self->IsDead() || GameMode->IsGameOver()) {
            if (Field != nullptr) {
                Field->HideField();
            }
            return;
        }

        // 장판은 주인이 걸어도 따라오게 매 프레임 맞춥니다(같은 값이면 ShowField가 알아서 건너뜁니다).
        if (Field == nullptr) {
            Engine::UWorld* World{Owner->GetWorld()};
            Field = World != nullptr ? CoreUObject::Cast<TowerDefense::ATDBuffField>(World->SpawnActor(TowerDefense::ATDBuffField::StaticClass())) : nullptr;
            mAuraField = Field;
        }

        if (Field != nullptr) {
            Field->ShowField(Owner->GetActorLocation(), mAuraRadius);
        }

        constexpr float Interval{0.5f};
        mAuraTimer -= DeltaTime;

        if (mAuraTimer > 0.0f) {
            return;
        }

        mAuraTimer = Interval;

        const FVector Center{Owner->GetActorLocation()};
        // 다시 거는 간격보다 넉넉히 길게 걸어, 범위 안에 있는 동안 끊기지 않게 합니다.
        const float Duration{Interval + TowerDefense::Balance::BuffLingerSeconds};

        for (const TowerDefense::UHealthComponent* Other : GameMode->GetCombatants()) {
            if (Other == nullptr || Other == Self || Other->GetTeam() != Self->GetTeam() || Other->IsDead()) {
                continue;
            }

            const Engine::AActor* OtherOwner{Other->GetOwner()};

            // 유닛만 올려 줍니다. 본진과 타워는 건너뜁니다.
            if (OtherOwner == nullptr || CoreUObject::Cast<TowerDefense::ATDUnit>(OtherOwner) == nullptr) {
                continue;
            }

            const float Reach{mAuraRadius + Other->GetHitRadius()};

            if (OtherOwner->GetActorLocation().DistanceSquared(Center) > Reach * Reach) {
                continue;
            }

            if (TowerDefense::UAttackComponent* Attack{TowerDefense::Combat::FindAttack(OtherOwner)}) {
                Attack->ApplyDamageBuff(mAuraDamageMultiplier, Duration);
            }
        }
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
        if (const Engine::AActor* Owner = GetOwner()) {
            FireFrom(Owner->GetActorLocation() + FVector{0, 0, mMuzzleHeight});
        }
    }

    void TowerDefense::UAttackComponent::FireFrom(const FVector& Muzzle) {
        Engine::AActor* Target{ mTarget.Get() };
        const auto* TargetHealth{Target != nullptr && !Target->IsPendingDestroy() ? TowerDefense::Combat::FindHealth(Target) : nullptr};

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

        // 발사체가 있으면 피해는 착탄 때 들어갑니다.
        if (mProjectileClass != nullptr && LaunchProjectile(Target, TargetTeam, Info, Muzzle)) {
            return;
        }

        // 빔이면 앞쪽 일직선 띠 안의 적 모두에게 줍니다. 방향은 대상 쪽(수평)이고, 시작점은 BlastOffset(없으면 소유자 위치)입니다.
        if (mBeamWidth > 0.0f) {
            const Engine::AActor* Owner{GetOwner()};
            const FVector Origin{mBlastOffset.Dot(mBlastOffset) > 0.0f ? GetBlastCenter() : Owner->GetActorLocation()};
            FVector Direction{Target->GetActorLocation() - Owner->GetActorLocation()};
            Direction.z = 0.0f;
            TowerDefense::Combat::ApplyLineDamage(Owner, Origin, Direction, mRange, mBeamWidth, TargetTeam, Info);
            return;
        }

        // 발사체가 없거나 스폰에 실패하면 즉시 판정합니다.
        if (mSplashRadius > 0.0f) {
            if (mBlastOffset.Dot(mBlastOffset) > 0.0f) {
                Info.HitLocation = GetBlastCenter();
            }
            TowerDefense::Combat::ApplyRadialDamage(GetOwner(), Info.HitLocation, mSplashRadius, TargetTeam, Info);
        }
        else {
            TowerDefense::Combat::ApplyDamage(Target, Info);
        }
    }

    bool TowerDefense::UAttackComponent::LaunchProjectile(Engine::AActor* Target, TowerDefense::ETeam HitTeam, const TowerDefense::FDamageInfo& Info, const FVector& Muzzle) {
        Engine::AActor* Owner{ GetOwner() };
        Engine::UWorld* World{ Owner != nullptr ? Owner->GetWorld() : nullptr };

        // 발사체가 아닌 클래스를 스폰하면 회수할 방법이 없으니 먼저 거릅니다.
        if (World == nullptr || !mProjectileClass->IsChildOf(TowerDefense::ATDProjectile::StaticClass())) {
            return false;
        }

        auto* Projectile{ CoreUObject::Cast<TowerDefense::ATDProjectile>(World->SpawnActor(mProjectileClass)) };

        if (Projectile == nullptr) {
            return false;
        }

        Projectile->SetActorLocation(Muzzle);
        Projectile->Launch(Target, ComputeAimPoint(Target, Muzzle, Projectile->GetSpeed()), Info, mSplashRadius, HitTeam);

        return true;
    }

    FVector TowerDefense::UAttackComponent::ComputeAimPoint(const Engine::AActor* Target, const FVector& Muzzle, float ProjectileSpeed) const 
    {
        FVector AimPoint{ Target->GetActorLocation() };

        // 처음 보는 대상이면 속도를 아직 모르므로 현재 위치를 쏩니다.
        if (mPredictiveAim && mTrackedTarget.Get() == Target) 
        {
            TowerDefense::Combat::PredictInterceptPoint(Muzzle, AimPoint, mTrackedVelocity, ProjectileSpeed, AimPoint);
        }

        return AimPoint;
    }
    

    float TowerDefense::UAttackComponent::GetRange() const {
        return mRange;
    }

    float TowerDefense::UAttackComponent::GetDamage() const {
        return mDamage;
    }

    void TowerDefense::UAttackComponent::ApplyDamageBuff(float Multiplier, float Duration) {
        if (Multiplier <= 0.0f || Duration <= 0.0f) {
            return;
        }

        mDamageBuff = mDamageBuffRemaining > 0.0f ? std::max(mDamageBuff, Multiplier) : Multiplier;
        mDamageBuffRemaining = std::max(mDamageBuffRemaining, Duration);
    }

    float TowerDefense::UAttackComponent::GetDamageMultiplier() const {
        return mDamageBuffRemaining > 0.0f ? mDamageBuff : 1.0f;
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
