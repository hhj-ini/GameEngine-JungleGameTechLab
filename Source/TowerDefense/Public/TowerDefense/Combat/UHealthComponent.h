/**
 * @file UHealthComponent.h
 * @brief 아군·적·타워·본진이 공통으로 쓰는 HP와 진영입니다. 이 컴포넌트가 붙은 액터가 "전투 대상"입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "CoreUObject/TDelegate.h"
#include "Engine/Component/UActorComponent.h"
#include "TowerDefense/Core/TowerDefenseTypes.h"
#include "UHealthComponent.generated.h"

namespace TowerDefense {

    /**
     * @brief HP·진영·피격/사망 이벤트를 가진 전투 대상 컴포넌트입니다. (소유: C)
     * @details BeginPlay에서 GameMode의 전투 대상 목록에 등록하고 EndPlay에서 해제합니다.
     */
    UCLASS()
    class UHealthComponent : public Engine::UActorComponent {
        GENERATED_BODY()

    public:
        /**
         * @brief 피해를 받을 때마다 호출됩니다. B: Hit 애니, D: 피격 이펙트가 구독합니다.
         */
        using FDamagedDelegate = CoreUObject::TDelegate<const TowerDefense::FDamageInfo&>;

        /**
         * @brief HP가 0이 되는 순간 한 번 호출됩니다. 인자는 마지막 공격자입니다. C: 보상, B: 죽음/래그돌, D: 이펙트가 구독합니다.
         */
        using FDeathDelegate = CoreUObject::TDelegate<Engine::AActor*>;

        UHealthComponent();
        ~UHealthComponent() override;

        void BeginPlay() override;
        void EndPlay() override;

        /**
         * @brief 피해를 적용합니다. 직접 부르지 말고 TowerDefense::Combat::ApplyDamage를 쓰세요.
         * @param[in] Info 피해 정보입니다.
         */
        void ReceiveDamage(const TowerDefense::FDamageInfo& Info);

        TowerDefense::ETeam GetTeam() const;
        void SetTeam(TowerDefense::ETeam Team);
        float GetHP() const;
        float GetMaxHP() const;
        void SetMaxHP(float MaxHP);
        /** @brief 최대 HP를 넘지 않게 회복합니다. 이미 죽었으면 무시합니다. */
        void Heal(float Amount);
        /**
         * @brief 피해·사망 알림 없이 현재 HP를 정합니다. 건설을 막 시작한 건물처럼 처음부터 덜 찬 체력에 씁니다.
         * @details 살아 있는 대상만 바꾸며, 이 함수로는 죽지 않도록 최소 1(최대 HP가 더 작으면 최대 HP)을 남깁니다.
         */
        void SetHP(float HP);

        Int32 GetBounty() const;
        bool IsDead() const;
        bool IsLivingEnemy() const;

        // 타격 판정
        float GetHitRadius() const;
        void SetHitRadius(float HitRadius);

        FDamagedDelegate& GetOnDamaged();
        FDeathDelegate& GetOnDeath();

    private:
        /**
         * @brief 이 대상이 속한 진영입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Health")
        TowerDefense::ETeam mTeam{TowerDefense::ETeam::Enemy};

        /**
         * @brief 최대 HP입니다. BeginPlay에서 현재 HP를 이 값으로 채웁니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Health", Meta = (LuaReadable = "true"))
        float mMaxHP{100.0f};

        /**
         * @brief 이 대상을 처치했을 때 플레이어가 받는 골드입니다. 적에만 의미가 있습니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Health")
        Int32 mBounty{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        float mHP{};

        /** @brief 명령 발행과 표식이 공유하는 생존·진영 판정입니다. */
        UPROPERTY(Transient, ReadOnly, Getter = IsLivingEnemy, Meta = (LuaReadable = "true"))
        bool mLivingEnemy{};

        FDamagedDelegate mOnDamaged{};
        FDeathDelegate mOnDeath{};

        // 타격 판정 범위. 단순 액터간의 거리 판정 안하게 함
        UPROPERTY(Edit, Serialize, Category = "Health")
        float mHitRadius{};
    };

}
