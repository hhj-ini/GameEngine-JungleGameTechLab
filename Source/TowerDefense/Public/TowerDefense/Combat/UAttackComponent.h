/**
 * @file UAttackComponent.h
 * @brief 유닛과 타워가 같이 쓰는 공격 능력치와 발사 처리입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "CoreUObject/TDelegate.h"
#include "Engine/Component/UActorComponent.h"
#include "TowerDefense/Core/TowerDefenseTypes.h"
#include "UAttackComponent.generated.h"

namespace CoreUObject {
    class UClass;
}

namespace TowerDefense {

    /**
     * @brief 사거리·피해·쿨다운·범위 피해·발사체를 가진 공격 컴포넌트입니다. (소유: C)
     * @details 유닛: BeginAttack으로 공격 애니를 시작하고, "AttackHit" 애님 노티파이에서 Fire합니다.
     *          타워: 쿨다운이 끝날 때마다 바로 Fire합니다.
     */
    UCLASS()
    class UAttackComponent : public Engine::UActorComponent {
        GENERATED_BODY()

    public:
        /**
         * @brief 실제로 공격이 나가는 순간 호출됩니다. 인자는 대상입니다. D: 발사 이펙트·효과음이 구독합니다.
         */
        using FAttackFiredDelegate = CoreUObject::TDelegate<Engine::AActor*>;

        UAttackComponent();
        ~UAttackComponent() override;

        void BeginPlay() override;
        void EndPlay() override;
        void Tick(float DeltaTime) override;

        /**
         * @brief 대상이 사거리 안에 있는지 검사합니다.
         */
        bool IsInRange(const Engine::AActor* Target) const;

        /**
         * @brief 쿨다운이 끝나 지금 공격할 수 있는지 검사합니다.
         */
        bool CanAttack() const;

        /**
         * @brief 대상을 정하고 공격 동작을 시작합니다. 피해는 Fire에서 들어갑니다.
         * @param[in] Target 공격할 대상입니다. UHealthComponent가 있어야 합니다.
         */
        void BeginAttack(Engine::AActor* Target);

        /**
         * @brief 현재 대상에게 공격을 내보냅니다. 발사체가 없으면 즉시 피해, 있으면 발사체를 스폰합니다.
         */
        void Fire();

        float GetRange() const;
        float GetDamage() const;
        float GetCooldown() const;
        float GetSplashRadius() const;
        Engine::AActor* GetTarget() const;

        void SetRange(float Range);
        void SetDamage(float Damage);
        void SetCooldown(float Cooldown);

        /**
         * @brief 발사체 클래스를 정합니다. nullptr이면 즉시 판정입니다.
         * @note 리플렉션이 클래스 참조 UPROPERTY를 지원하는지 확인 전이라 코드로만 설정합니다.
         */
        void SetProjectileClass(const CoreUObject::UClass* ProjectileClass);

        FAttackFiredDelegate& GetOnAttackFired();


    private:
        bool LaunchProjectile(Engine::AActor* Target, TowerDefense::ETeam HitTeam, const TowerDefense::FDamageInfo& Info);
        void HandleAreaFireNotify(const Core::FString& Name);
        FVector GetBlastCenter() const;

        /** Offset in meters along the owner's local axes for a fixed, close-range blast. */
        UPROPERTY(Edit, Serialize, Category = "Attack")
        FVector mBlastOffset{};

        /** Optional notify for an untargeted area attack. Targeted units already call Fire at AttackHit. */
        UPROPERTY(Edit, Serialize, Category = "Attack")
        Core::FString mAreaFireNotify{};

        UPROPERTY(Edit, Serialize, Category = "Attack")
        float mMuzzleHeight{ 1.5f };

        /**
         * @brief 공격이 닿는 거리(m)입니다. 사거리 데칼(D)도 이 값을 씁니다. 유닛 캡슐 반지름이 0.3m입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Attack", Meta = (LuaReadable = "true"))
        float mRange{1.5f};

        /**
         * @brief 한 번 공격의 피해량입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Attack", Meta = (LuaReadable = "true"))
        float mDamage{10.0f};

        /**
         * @brief 공격 사이 최소 간격(초)입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Attack")
        float mCooldown{1.0f};

        /**
         * @brief 0이면 단일 대상, 0보다 크면 이 반경(m) 안의 적 모두에게 피해를 줍니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Attack")
        float mSplashRadius{};

        const CoreUObject::UClass* mProjectileClass{};
        CoreUObject::TObjectRef<Engine::AActor> mTarget{};
        float mCooldownRemaining{};
        FAttackFiredDelegate mOnAttackFired{};

        FVector ComputeAimPoint(const Engine::AActor* Target, const FVector& Muzzle, float ProjectileSpeed) const;

        UPROPERTY(Edit, Serialize, Category = "Attack", Meta = (LuaReadable = "true"))
        bool mPredictiveAim{ true };

        CoreUObject::TObjectRef<Engine::AActor> mTrackedTarget{};
        FVector mTrackedLocation{};
        FVector mTrackedVelocity{};
    };

}
