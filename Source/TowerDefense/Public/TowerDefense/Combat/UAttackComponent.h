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
        /** @brief 지정한 월드 위치에서 발사합니다. 피해와 발사 이벤트는 Fire와 같습니다. */
        void FireFrom(const FVector& Muzzle);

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

        /**
         * @brief 공격력 증가 버프를 겁니다. Duration초 동안 이 컴포넌트 주인이 주는 피해가 Multiplier배가 됩니다.
         * @details 공격력 증가탑(ATDBuffTower)이 주기적으로 다시 걸어 범위 안에 있는 동안 유지됩니다.
         *          여러 버프가 겹치면 가장 센 배율 하나만 적용하고, 남은 시간은 더 긴 쪽을 따릅니다.
         */
        void ApplyDamageBuff(float Multiplier, float Duration);

        /** @brief 지금 적용 중인 피해 배율입니다. 버프가 없으면 1입니다. Combat::ApplyDamage가 곱합니다. */
        float GetDamageMultiplier() const;


    private:
        bool LaunchProjectile(Engine::AActor* Target, TowerDefense::ETeam HitTeam, const TowerDefense::FDamageInfo& Info, const FVector& Muzzle);
        void HandleAreaFireNotify(const Core::FString& Name);
        FVector GetBlastCenter() const;

        /**
         * @brief 주변 아군 유닛에게 공격력 증가 버프를 계속 걸고, 범위를 장판으로 보여 줍니다. AuraRadius가 0이면 아무것도 하지 않습니다.
         */
        void UpdateAura(float DeltaTime);

        /** 근거리 폭발의 중심입니다. 소유자 로컬 축 기준 미터이며, 영벡터면 조준한 대상 위치를 씁니다. */
        UPROPERTY(Edit, Serialize, Category = "Attack")
        FVector mBlastOffset{};

        /** 타깃 없이 범위 공격을 발동할 노티파이입니다. AttackHit에서 Fire를 부르는 유닛은 비워 둡니다. */
        UPROPERTY(Edit, Serialize, Category = "Attack")
        Core::FString mAreaFireNotify{};

        /**
         * @brief 0보다 크면 이 공격은 빔입니다. 이 폭(m)의 띠로 앞쪽 사거리(Range)만큼 꿰뚫어, 띠 안의 적 모두에게 피해를 줍니다.
         * @details 띠는 BlastOffset 위치(영벡터면 소유자 위치)에서 대상 쪽 수평 방향으로 뻗습니다. SplashRadius보다 먼저 봅니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Attack")
        float mBeamWidth{};

        /**
         * @brief 0보다 크면 이 반경(m) 안의 아군 유닛에게 공격력 증가 버프를 계속 겁니다. 자기 자신은 제외입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Aura")
        float mAuraRadius{};

        /**
         * @brief 오라 버프의 피해 배율입니다. 예: 1.5면 오라 안 아군이 주는 피해가 1.5배입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Aura")
        float mAuraDamageMultiplier{1.5f};

        // 오라를 다시 거는 남은 시간과, 범위를 보여 주는 장판 액터입니다.
        float mAuraTimer{};
        CoreUObject::TObjectRef<Engine::AActor> mAuraField{};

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

        // 공격력 증가 버프 배율과 남은 시간입니다. HUD가 버프 표시에 읽습니다.
        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        float mDamageBuff{ 1.0f };
        float mDamageBuffRemaining{};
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
