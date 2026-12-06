/**
 * @file ATDUnit.h
 * @brief 아군·적이 같이 쓰는 유닛 베이스입니다. 진영은 UHealthComponent의 Team으로 갈립니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "CoreUObject/Reflection/TNativeEnum.h"
#include "CoreUObject/TObjectRef.h"
#include "Engine/ACharacter.h"
#include "Engine/Component/UActorComponent.h"
#include "Engine/Audio/FSoundPlayer.h"
#include "Engine/Component/UPathFollowingComponent.h"
#include "TowerDefense/Core/TowerDefenseTypes.h"
#include "ATDUnit.generated.h"

namespace Asset {
    class UAnimSequence;
}

namespace Engine {
    class UBillboardTextComponent;
}

namespace TowerDefense {

    class IMovementProvider;
    class UAttackComponent;
    class UAvoidanceDebugComponent;
    class UHealthComponent;

    enum class ECoachMark : Uint8 { Question, Exclamation };

    /**
     * @brief 유닛 상태입니다. 아군·적 모두 같은 이름과 전이를 씁니다.
     */
    UENUM()
    enum class EUnitState : Uint8 {
        /**
         * @brief 대기. 사거리 안의 적을 자동으로 찾습니다.
         */
        Idle,
        /**
         * @brief 명령 지점으로 이동 중. 이동 중에는 반격하지 않습니다.
         */
        Move,
        /**
         * @brief 목표가 사거리 밖이라 쫓아가는 중입니다.
         */
        Chase,
        /**
         * @brief 사거리 안에서 공격 중입니다. 목표가 죽으면 Idle로 돌아가 재탐색합니다.
         */
        Attack,
        /**
         * @brief 사망. 더 이상 명령을 받지 않습니다.
         */
        Dead
    };

    /**
     * @brief 이동·추적·교전·재탐색을 하는 유닛입니다. (소유: B)
     * @details 붙는 컴포넌트: UHealthComponent(C) + UAttackComponent(C) + UPathFollowingComponent(엔진)
     *          + UCommandableComponent(A, 아군만). 경로 이동이 ACharacter만 받으므로 ACharacter를 상속합니다.
     *          적은 같은 클래스에 Team = Enemy로 두고, 기본 행동만 "본진으로 이동 + 도중 교전"입니다.
     */
    UCLASS()
    class ATDUnit : public Engine::ACharacter {
        GENERATED_BODY()

    public:
        ATDUnit();
        ~ATDUnit() override;

        /**
         * @brief 캐릭터 컴포넌트를 만든 뒤, 광선은 캡슐이 받도록 메시를 레이캐스트 대상에서 뺍니다.
         */
        bool InitializeDefaultComponents() override;

        void BeginPlay() override;
        void Tick(float DeltaTime) override;

        /**
         * @brief 애니가 이번 프레임 뼈 포즈를 다 정한 뒤(PostUpdateWork) 한 번: 혀·삼지창·말처럼 뼈를 따라가는 것을 옮깁니다.
         * @details 유닛 Tick은 메시 애니보다 먼저 돌아서, 거기서 뼈 위치를 읽으면 지난 프레임 포즈라 한 박자 늦게 따라옵니다.
         */
        void LateTick(float DeltaTime);

        /** @brief 공격 시작: 목표(없으면 앞) 쪽으로 돌진을 켭니다. */
        void BeginCharge();

        /** @brief 방금 튼 공격 애니를 mAttackStartTime부터 재생하도록 건너뜁니다. */
        void SkipAttackStart();
        void EndPlay() override;

        /**
         * @brief UCommandableComponent::OnCommand에서 불립니다. 명령에 맞게 상태를 바꿉니다.
         */
        virtual void HandleCommand(const TowerDefense::FUnitCommand& Command);

        TowerDefense::EUnitState GetState() const;
        void ApplyQuestionStun(ECoachMark mark = ECoachMark::Question);
        ECoachMark GetStunMark() const { return mStunMark; }
        float GetBasicAttackRate() const;
        float GetCoachEntryTimeRemaining() const { return mCoachEntryTime; }
        bool IsQuestionStunned() const { return mQuestionStunRemaining > 0.0f; }

        /**
         * @brief 내 공격에 맞은 상대가 날아갈 수평 방향입니다. 보통은 나 → 상대, 휘두르는 무기는 휘두르는 쪽으로 꺾습니다.
         */
        FVector GetKnockbackDirection(const Engine::AActor& Target) const;

        /**
         * @brief 넉백에 쓰는 질량(kg)입니다. mMass가 0이면 캡슐 반높이로 정합니다. 예: 피카츄 반높이 0.68 → 70 × 0.68⁶ ≈ 7kg.
         */
        float GetMass() const;

        /** 맞아서 공중에 떠 있는 중인지입니다. */
        bool IsKnockedAirborne() const { return mKnockAirborne; }

        /**
         * @brief 이동 방식을 정합니다. 기본은 NavMesh, 적 웨이브는 플로우 필드로 바꿀 수 있습니다.
         */
        void SetMovementProvider(TowerDefense::IMovementProvider* Provider);

        /**
         * @brief 공중 유닛인지 반환합니다. 공중 유닛은 지형과 NavMesh를 무시하고 목표로 곧장 날며, 지형 위 일정 높이를 유지합니다.
         */
        bool IsAirUnit() const { return mIsAirUnit; }

        /**
         * @brief NavMesh 경로를 들고 있는 엔진 컴포넌트입니다. BeginPlay에서 없으면 붙입니다.
         */
        Engine::UPathFollowingComponent* GetPathFollowing() const;

        /**
         * @brief 붙어 있는 컴포넌트(경로·공격·체력)를 다시 찾고, 체력 알림을 다시 구독하고, 상태 애니를 다시 틉니다.
         * @details BeginPlay가 부릅니다. 이미 시작한 유닛에 컴포넌트를 나중에 붙였을 때도 다시 부릅니다.
         */
        void RefreshComponents();

        /**
         * @brief 템플릿 유닛의 설정(메시, 애니, 체력·공격 수치)을 본떠 이 유닛에 적용합니다. 위치는 바꾸지 않습니다.
         * @details SpawnActorDeferred 뒤, FinishSpawning 전에 부르면 BeginPlay가 처음부터 올바른 값으로 한 번만 돕니다.
         */
        virtual void CopySpawnSettingsFrom(const TowerDefense::ATDUnit& Template);

        /**
         * @brief 웨이브가 본뜰 원본(템플릿)인지 반환합니다. 템플릿은 숨겨진 채 아무것도 하지 않습니다.
         */
        bool IsSpawnTemplate() const;
        void SetFighterName(const Core::FString& Name) { mFighterName = Name; }

    protected:
        /**
         * @brief 상태를 바꿉니다. 상태별 애니(Idle/Move/Attack/Hit/Death) 전환도 여기서 합니다.
         */
        void SetState(TowerDefense::EUnitState State);
        /**
         * @brief 공격·피격 같은 한 번 재생 애니를 틉니다. 끝나면 Tick이 상태 애니로 되돌립니다.
         */
        void PlayOneShot(const Core::FString& Path);
        /**
         * @brief 목표 쪽으로 몸을 돌립니다. 멈춰 서서 공격할 때는 이동 방향 회전이 없어서 직접 돌립니다.
         */
        void FaceTarget(const Engine::AActor& Target);
        virtual void PlayAttackMotion(TowerDefense::UAttackComponent& Attack);
        void FitAttackAnimationToCooldown();

    public:
        /** @brief 던지는 공격의 겉모습입니다. ATDLobProjectile이 날아갈 때 읽습니다. */
        struct FProjectileLook {
            Core::FString Mesh{};
            Core::FString Material{};
            float Scale{};
            float Arc{};
            Core::FString ImpactEffect{};
        };

        FProjectileLook GetProjectileLook() const { return {mProjectileMesh, mProjectileMaterial, mProjectileScale, mProjectileArc, mAttackEffect}; }

    protected:

        /** @brief 공격 동작을 시작할 때 한 번: 내 몸 이펙트(mAttackSelfEffect)를 띄우고 떨기(mAttackShake)를 켭니다. */
        void BeginAttackFlourish();

        /** @brief 공격이 맞는 순간: 입에서 Target까지 혀 막대를 띄웁니다(mLashMaterial이 있을 때만). */
        void BeginLash(const FVector& Target);

        /** @brief 매 프레임: 혀 길이를 뻗기→멈춤→돌아오기 순서로 바꾸고, 끝나면 지웁니다. */
        void UpdateLash(float DeltaTime);

        /** @brief 공격 동작 시작: 손뼈(mLashHandBones)가 있으면 손이 가장 멀리 뻗는 순간 혀를 쏘도록 대기합니다. 없으면 false. */
        bool ArmLash(const FVector& Target);

        /** @brief 매 프레임: 대기 중이면 손이 앞으로 나간 거리를 재다가, 줄어들기 시작하면(= 최대로 뻗은 순간) 혀를 쏩니다. */
        void UpdateLashArm(float DeltaTime);

        /** @brief 공격 애니를 1/60초씩 미리 훑어 손이 가장 멀리 앞으로 나가는 시각(초)을 구합니다. 못 구하면 −1. */
        float FindHandPeakTime() const;

        /** @brief 입 위치: 머리뼈(mLashMouthBone)가 있으면 그 앞, 없으면 발에서 mLashHeight 위. */
        FVector GetLashMouth() const;

        /** @brief 매 프레임: 손에 든 삼지창(정육면체 조각들)을 처음 한 번 만들고, 팔뼈 위치를 따라 옮깁니다. */
        void UpdateTrident(float DeltaTime);

        /** @brief 매 프레임: 탈것(말)을 처음 한 번 만들고, 내 발밑을 따라가며 달리기/서기 애니를 바꿉니다. 나는 말 등 높이로 올라갑니다. */
        void UpdateMount();

        /** @brief 공격 시작: 삼지창 찌르기를 켭니다. AttackHit 시각에 가장 깊이 찌르고 애니 끝에 돌아옵니다. */
        void BeginTridentStab();

        /** @brief 미리보기 공격이 맞는 순간(AttackHit): 소리, 앞 이펙트, 혀, 던지는 유닛은 발사체를 띄웁니다. 피해는 없습니다. */
        void PlayPreviewAttackHit();

        /** @brief 매 프레임: 떨기 시간이 남았으면 메시를 조금씩 흔들고, 끝나면 원래 자리로 돌려놓습니다. */
        void UpdateAttackShake(float DeltaTime);
        /** 체력이 0이 되면 이동을 멈추고 Dead로 바꿉니다. */
        virtual void HandleDeath(Engine::AActor* Killer);
        virtual bool EnableRagdoll();
        void SetCorpseLifeSpan(float Seconds) { mCorpseLifeSpan = Seconds; }
        TowerDefense::UAttackComponent* GetAttackComponent() const;
        Engine::AActor* GetValidTarget() const;
        virtual void OnQuestionStun() {}
        virtual bool CanAcquireTarget() const { return true; }
        virtual void HandleAnimNotify(const Core::FString& Name);

    private:
        /**
         * @brief Chase: 목표에게 걸어가다가 사거리 안에 들어오면 멈추고 Attack으로 바꿉니다.
         */
        void UpdateChase(float DeltaTime);

        /**
         * @brief AttackMove 중 시야 반경 안의 가장 가까운 적을 찾아 Chase로 바꿉니다. 찾았으면 true입니다.
         * @details 탐색은 C의 Combat::FindClosestTarget에 맡깁니다. 그 함수가 아직 nullptr만 돌려주면 AttackMove는 Move와 똑같이 움직입니다.
         */
        bool TryAcquireTarget();

        /**
         * @brief 서 있거나 AttackMove로 걷는 중에 쓰는 적 탐색입니다. AcquireInterval(0.25초)마다 한 번만 TryAcquireTarget을 부릅니다.
         * @details 유닛마다 첫 탐색 시각이 달라 한 프레임에 탐색이 몰리지 않습니다. 매 프레임 찾던 것과 달리 적을 최대 0.25초 늦게 발견합니다.
         * @param[in] DeltaTime 이번 프레임 시간(초)입니다.
         * @return 이번 호출에서 목표를 잡아 Chase로 바꿨으면 true입니다. 아직 탐색할 때가 아니면 false입니다.
         */
        bool TryAcquireTargetThrottled(float DeltaTime);

        /**
         * @brief 목표를 잃었을 때 부릅니다. AttackMove 중이었으면 원래 목적지로 다시 걷고, 아니면 Idle로 섭니다.
         */
        void ResumeAttackMoveOrIdle();
        void StartDebugMove();

        /**
         * @brief M6 3단계 밀어내기: 너무 가까운 유닛에게서 멀어지는 방향을 이번 프레임 이동 입력에 더합니다.
         * @return Spacing 안에 다른 유닛이 하나라도 있었으면 true입니다. false면 호출하는 쪽이 한동안 다시 부르지 않습니다.
         * @details 이동 방식(흐름장·NavMesh)이 넣은 방향과 합쳐지고, 합의 길이가 1을 넘으면 엔진이 1로 줄입니다.
         *          예: 간격 1m, 옆 유닛과 0.6m → 겹침 0.4 → 세기 0.4 × 1.5 = 0.6만큼 옆 유닛 반대쪽으로.
         *          Move·Chase·Idle에서만 씁니다. 공격 중에는 자리를 지키고, 대신 다른 유닛이 비켜 갑니다.
         *          단순화: 언리얼 RVO처럼 상대 속도를 보지 않고 지금 위치만 봅니다. 주변 유닛 찾기도 격자 없이 전체를 훑습니다(수십 명 기준).
         */
        bool ApplySeparation();

        /**
         * @brief 비켜 주기: 서 있는(Idle) 유닛이, 0.5초 안에 자기와 부딪힐 길로 걸어오는 같은 편 유닛의 진행선 옆으로 물러납니다.
         * @details RVO는 움직이는 쪽만 피하므로, 서 있는 유닛이 길 한가운데 있으면 걸어오는 쪽이 좌우로 흔들리며 돌아가야 합니다.
         *          여기서는 서 있는 쪽이 진행선에서 먼 쪽(내가 이미 있는 쪽)으로 한 걸음씩 비켜 길을 엽니다.
         *          언리얼 RVO에는 없는 기능입니다. 비킨 뒤 원래 자리로 돌아가지는 않습니다(단순화).
         * @param[in] Weight 비키는 입력의 세기입니다. 2프레임에 1번만 부르므로 2배로 줍니다.
         */
        void ApplyYield(float Weight);

        /**
         * @brief RVO 6단계: 같은 이동 명령을 받은 동료인지입니다. 이동 그룹 번호가 같으면 true입니다(먼저 도착해 서 있어도).
         *        같은 그룹끼리는 RVO로 피하지도, 비켜 주지도 않고 밀어내기로만 간격을 맞춥니다.
         * @details 언리얼은 AvoidanceGroup·GroupsToIgnore 비트로 "이 그룹끼리는 피하지 않음"을 정합니다.
         *          단순화: 그룹을 따로 정하지 않고, 같은 프레임에 받은 이동 명령을 한 그룹으로 봅니다(HandleCommand).
         */
        bool IsSameMoveGroup(const TowerDefense::ATDUnit& Other) const;

        /**
         * @brief Direction 쪽으로 0.4m 앞이 NavMesh 위인지입니다. 밀어내기·비켜 주기가 박스나 벽 쪽으로 밀지 않게 할 때 씁니다.
         * @details NavMesh 길은 장애물에서 에이전트 반지름(0.35m) 떨어져 있고 몸 반지름은 0.3m라 여유가 5cm뿐입니다.
         *          동료가 옆으로 밀면 박스에 몸을 붙이고 비비며 갑니다. 언리얼 RVO도 벽을 보지 않고(캐릭터 이동이 벽을 따라 미끄러짐),
         *          벽까지 피하는 것은 Detour Crowd의 일입니다. 여기서는 단순화해서 박스 쪽 밀기만 버립니다.
         */
        bool IsNavigableToward(const FVector& Direction) const;

        /**
         * @brief 막힘 판정 보조: 0.5초마다 위치를 찍어 최근 3개를 둡니다. Tick 맨 앞에서 부릅니다.
         * @details 이동 방식(NavMesh·흐름장)은 "1초 동안 목표에 가까워지지 않으면 막힘"으로 끝냅니다. RVO로 85° 꺾어 돌거나
         *          비켜 주는 동료에게 밀리면 걷고 있어도 그렇게 됩니다. 언리얼 UPathFollowingComponent::IsBlocked는
         *          "0.5초마다 찍은 위치 10개가 모두 10cm 안"일 때만 막힘으로 봅니다. 즉 목표 쪽이 아니라 아예 제자리인지를 봅니다.
         *          단순화: 엔진 코드(UPathFollowingComponent)는 고치지 않고, 막힘을 받은 뒤 최근 1초 이동 거리로 다시 판단합니다.
         */
        void UpdateTravelSamples(float DeltaTime);

        /**
         * @brief 가장 오래된 위치 샘플(1~1.5초 전)부터 지금까지 수평으로 움직인 거리(m)입니다. 샘플이 모자라면 0입니다.
         */
        float GetRecentTravel() const;

        /**
         * @brief 막힘을 받아도 이만큼(m) 이상 움직였으면 돌아가는 중으로 봅니다.
         */
        static constexpr float MinDetourTravel{0.3f};

        /**
         * @brief 이동 명령 하나에서 다시 출발할 수 있는 최대 횟수입니다. 목적지에 다른 유닛이 계속 서 있는 경우처럼 끝없이 맴도는 것을 막습니다.
         */
        static constexpr Int32 MaxMoveRetries{5};

        /** @brief 적 탐색 간격(초)입니다. 예: 0.25초면 매 프레임(60fps) 탐색하던 것의 1/15입니다. */
        static constexpr float AcquireInterval{0.25f};

        /** @brief 이웃이 없다고 확인한 유닛이 밀어내기를 다시 검사하기까지 쉬는 시간(초)입니다. 0.1초 동안 6m/s로 와도 0.6m라 간격(1m) 안에 못 들어옵니다. */
        static constexpr float SeparationRestTime{0.1f};

        /**
         * @brief 충돌 예측에 쓸 이웃 한 명의 상태입니다. 한 번 모아 방향 후보를 검사하는 동안 다시 씁니다.
         */
        struct FCollisionNeighbor {
            const TowerDefense::ATDUnit* mUnit{};
            FVector mOffset{};   ///< 나에게서 이웃까지의 거리입니다.
            FVector mVelocity{}; ///< 이웃의 속도입니다.
            float mRadius{};     ///< 나와 이웃의 캡슐 반지름 합입니다.
        };

        /**
         * @brief 속력 Speed로 어느 쪽으로 걸어도 0.5초 안에 부딪힐 수 있는 이웃을 모읍니다.
         * @return 다음 호출 전까지만 유효한 목록입니다.
         */
        const Core::TArray<FCollisionNeighbor>& CollectCollisionNeighbors(float Speed) const;

        /**
         * @brief 속도 Velocity로 걸으면 0.5초 안에 Neighbors 중 가장 먼저 부딪힐 유닛과 그 시각(초)을 찾습니다. 없으면 −1입니다. (RVO 1단계)
         * @details 언리얼 UAvoidanceManager처럼 0.5초 앞을 봅니다. 언리얼은 충돌 원뿔(평면 두 장)로 검사하지만,
         *          여기서는 "상대 기준으로 내가 움직이는 선이 반지름 합 원에 닿는 시각"을 직접 구합니다. 뜻은 같습니다.
         */
        static float FindSoonestCollision(const Core::TArray<FCollisionNeighbor>& Neighbors, const FVector& Velocity, const TowerDefense::ATDUnit*& OutOther);

        /**
         * @brief RVO 2단계: 걸으려는 방향으로 0.5초 안에 부딪히면, 옆으로 꺾은 후보 8개 중 안 부딪히고 가장 앞으로 가는 방향으로 바꿉니다.
         * @details 언리얼과 같은 후보 각도(±23°, ±40°, ±55°, ±85°)와 점수(후보 · 원래 속도)를 씁니다.
         *          다른 점: 언리얼은 막히지 않은 후보가 없으면 멈추지만, 여기서는 가장 늦게 부딪히는 후보를 고릅니다.
         *          멈추면 흐름장 이동이 1초 뒤 "막힘"으로 끝나 버리기 때문입니다.
         *          3단계: 꺾은 방향은 0.2초 동안 고정하고 그동안 후보 검사를 건너뜁니다(언리얼 AvoidanceLockTimer).
         *          고정이 없으면 매 프레임 +85°와 −85°를 번갈아 골라 제자리에서 떨립니다.
         * @param[in] Evaluate false면 새로 부딪힘을 검사하지 않고 고정 중인 방향만 이어 갑니다. 유닛마다 2프레임에 1번만 true로 줍니다.
         */
        void ApplyAvoidance(float DeltaTime, bool Evaluate);

        /**
         * @brief Attack: 목표가 사라지면 Idle, 사거리 밖으로 벗어나면 다시 Chase로 바꿉니다.
         */
        void UpdateAttack(float DeltaTime);


        /**
         * @brief 목표 가장자리까지 수평 거리(m)입니다. 중심 거리에서 목표 반지름(캡슐 또는 상자 반폭)을 뺍니다. 높이 차이는 무시합니다.
         */
        float GetDistanceTo(const Engine::AActor& Target) const;

        /**
         * @brief 공격 사거리(m)입니다. UAttackComponent가 없으면 0입니다.
         */
        float GetAttackRange() const;

        /**
         * @brief 현재 상태에 맞는 반복 애니(대기·달리기·전투 대기·사망)를 재생합니다. 한 번 재생 애니(공격·피격)가 도는 중이면 끝날 때까지 기다립니다.
         */
        void PlayStateAnimation();

        /**
         * @brief 에셋 경로의 애니를 메시에 재생합니다.
         * @param[in] Looping false면 한 번 재생하고 마지막 자세에서 멈춥니다.
         * @return 애니를 찾아 재생했으면 true입니다.
         */
        bool PlayAnimationAsset(const Core::FString& Path, bool Looping);


        /**
         * @brief 테스트 맵(CharacterTest)에서 Lua가 애니·소리를 하나씩 틀어 보는 입구입니다. 게임 규칙(피해·상태)은 건드리지 않습니다.
         * @details Attack/Hit/Death = 그 애니 한 번(+소리), Walk = 걷기 애니 반복(+이동 소리), Spawn = 등장 소리, Idle = 서기로 돌아감,
         *          Kill = 진짜로 죽임(래그돌 확인용). 모르는 이름이면 false입니다.
         */
        bool PlayPreviewAction(const Core::FString& Action);

        /**
         * @brief 경로의 애니 시퀀스를 에셋 관리자에서 불러옵니다. 실패하면 nullptr입니다.
         */
        Asset::UAnimSequence* LoadAnimation(const Core::FString& Path) const;

        /**
         * @brief 공격 애니에 "AttackHit" 노티파이가 없으면 mAttackHitRatio 지점에 하나 넣어 둡니다.
         * @details 에디터 애니 타임라인에서 직접 넣은 노티파이가 있으면 그대로 씁니다.
         */
        void EnsureAttackHitNotify();

        /** @brief 스킬을 쓸 수 있는지(스킬 애니가 있고 쿨다운이 끝남)입니다. */
        bool IsSkillReady() const;

        /** @brief 스킬 애니의 "SkillHit" 순간에 목표 주변에 범위 피해를 넣습니다. */
        void ApplySkill();

        /** @brief 유닛 효과음을 냅니다. Kind는 우선순위·동시 재생 수 규칙을 고릅니다(FSoundPlayer::GetKindRule). 경로가 비었으면 아무것도 하지 않습니다. */
        void PlayUnitSound(const Core::FString& Path, Engine::ESoundKind Kind) const;

        /** @brief 목표 머리 위 mSkillEffectHeight(m)에 스킬 파티클을 띄웁니다. 경로가 비었으면 아무것도 하지 않습니다. */
        void SpawnSkillEffect(const FVector& TargetLocation);

        /** @brief Location에 파티클(Content 기준 경로)을 띄우고 Duration초 뒤 지웁니다. 경로가 비었으면 아무것도 하지 않습니다. */
        void SpawnEffectAt(const Core::FString& Path, const FVector& Location, float Duration);

        /** @brief 캡슐 바닥(발밑) 위치입니다. 예: 캡슐 중심 z 1.0, 반높이 0.9면 z 0.1. */
        FVector GetFootLocation() const;

        /** @brief 띄운 스킬 파티클의 남은 시간을 줄이고, 다 된 것은 지웁니다. Clear면 남은 시간과 상관없이 모두 지웁니다. */
        void UpdateSkillEffects(float DeltaTime, bool Clear = false);

        /**
         * @brief 피해를 받으면 피격 애니를 한 번 재생합니다.
         */
        void HandleDamaged(const TowerDefense::FDamageInfo& Info);

        /**
         * @brief 래그돌을 공격자 반대쪽으로 한 번 밉니다.
         * @details 언리얼은 광선이 맞은 뼈(HitInfo.BoneName)를 밉니다. 우리 공격은 광선이 없어 "공격자 쪽 가슴께"를 맞은 점으로 정하고,
         *          그 점에서 가장 가까운 물리 바디의 뼈를 맞은 뼈로 씁니다.
         */
        void PushRagdoll(const Engine::AActor& Killer);

        /**
         * @brief 맞은 충격으로 띄울지 정하고 띄웁니다. 속도 = 피해 × 공격자의 넉백 배율 ÷ 내 질량.
         */
        void ApplyKnockback(const TowerDefense::FDamageInfo& Info);

        /**
         * @brief 떠 있는 동안 포물선으로 옮깁니다. 떠 있으면 true를 돌려주어 그 프레임 AI(이동·공격)를 건너뜁니다.
         */
        bool UpdateKnockback(float DeltaTime);


        /**
         * @brief 메시를 캡슐 기준으로 mMeshYawOffset만큼 돌려 붙입니다. 모델의 앞이 엔진의 앞(+X)과 다를 때 맞춥니다.
         * @details 언리얼은 캐릭터 블루프린트에서 메시의 상대 회전으로 같은 일을 합니다. 우리 맵 파일은 자식의 월드 변환을 저장하므로
         *          캡슐 Yaw + 보정값을 매번 새로 계산해 넣습니다. 여러 번 불러도 결과가 같습니다.
         */
        void ApplyMeshYawOffset();

        /**
         * @brief 머리 위 상태 글자를 붙입니다. mDebugShowState가 꺼져 있으면 붙이지 않습니다.
         */
        void CreateStateText();

        /**
         * @brief 유닛 메시의 실제 그림자를 끄고 발밑에 원형 그림자 데칼(블롭 섀도)을 붙입니다.
         * @details 유닛 메시는 삼각형이 많아 그림자 캐스케이드마다 다시 그리는 비용이 큽니다. 데칼은 유닛 수와 관계없이 몇 번의 드로로 끝납니다.
         *          여러 번 불러도 데칼은 하나만 붙습니다.
         */
        void CreateBlobShadow();

        /**
         * @brief 머리 위 글자를 현재 상태 이름과 색으로 바꿉니다.
         */
        void UpdateStateText();

        TowerDefense::EUnitState mState{TowerDefense::EUnitState::Idle};

        /**
         * @brief RVO 1단계 로그용: 지난 프레임에 가장 빨리 부딪힐 것으로 예측한 유닛입니다. 바뀔 때만 로그를 남기려고 비교에만 씁니다.
         */
        const TowerDefense::ATDUnit* mPredictedHit{};

        /**
         * @brief RVO 로그용: 지난 프레임에 고른 회피 각도(도)입니다. 0이면 피하지 않음. 바뀔 때만 로그를 남깁니다.
         */
        float mAvoidTurn{};

        /**
         * @brief RVO 3단계: 마지막으로 꺾은 방향(길이 1, 월드 기준)과 남은 고정 시간(초)입니다. 타이머가 0보다 크면 이 방향을 그대로 씁니다.
         */
        FVector mAvoidLockDirection{};
        float mAvoidLockTimer{};
        FVector mAvoidLockHitLocation{}; ///< 꺾을 때 부딪힐 뻔한 상대 위치입니다. 디버그 노란 선에만 씁니다.
        CoreUObject::TObjectRef<TowerDefense::UAvoidanceDebugComponent> mAvoidanceDebug{};

        /**
         * @brief RVO 5단계 도는 쪽 기억: 마지막으로 피한 상대, 그때 고른 쪽(+1 왼쪽, −1 오른쪽), 남은 기억 시간(초)입니다.
         * @details 같은 상대를 기억 시간 안에 또 피하면 같은 쪽 후보만 봅니다. 상대 포인터는 비교에만 씁니다(가리키는 유닛을 읽지 않음).
         *          언리얼 RVO에는 없는 보완입니다. 언리얼은 0.2초 고정만 하고, 고정이 풀리면 좌우를 새로 고릅니다.
         */
        const TowerDefense::ATDUnit* mAvoidSideOpponent{};
        float mAvoidSide{};
        float mAvoidSideTimer{};

        /**
         * @brief 비켜 주기 로그용: 지난 프레임에 비켜 준 상대입니다. 바뀔 때만 로그를 남기려고 비교에만 씁니다.
         */
        const TowerDefense::ATDUnit* mYieldTo{};

        FVector mTravelSamples[3]{};  ///< 최근 위치 샘플입니다. [0]이 가장 오래된 것입니다.
        Int32 mTravelSampleCount{};
        float mTravelSampleTimer{};
        Int32 mMoveRetries{};         ///< 이번 이동 명령에서 다시 출발한 횟수입니다.
        Int32 mMoveGroup{};           ///< 이동 명령 그룹 번호입니다. 0이면 그룹 없음.
        TowerDefense::IMovementProvider* mMovementProvider{};
        CoreUObject::TObjectRef<Engine::UPathFollowingComponent> mPathFollowing{};
        CoreUObject::TObjectRef<TowerDefense::UAttackComponent> mAttack{};
        CoreUObject::TObjectRef<TowerDefense::UHealthComponent> mHealth{};

        /**
         * @brief 공격·피격처럼 한 번만 도는 애니가 재생 중이면 true입니다. 끝나면 상태 애니로 돌아갑니다.
         */
        bool mOneShotPlaying{};

        float mShakeRemaining{};   ///< 남은 떨기 시간(초). 공격 동작을 시작할 때 채웁니다.
        FVector mShakeOffset{};    ///< 지금 메시를 원래 자리에서 옮겨 둔 만큼. 다음 프레임에 이만큼 되돌리고 새로 흔듭니다.
        float mQuestionStunRemaining{};
        ECoachMark mStunMark{ECoachMark::Question};
        bool mInCoachAura{};
        float mMinimumAttackClipRate{};
        float mCoachEntryTime{};
        void UpdateCoachAura(float DeltaTime);
        void UpdateAttackClipRate();

        /** @brief 스킬 쿨다운 남은 시간(초)과, 지금 재생 중인 한 번짜리 애니가 스킬인지입니다. */
        float mSkillCooldownRemaining{};
        bool mCastingSkill{};

        /** @brief 템플릿에서 생산된 유닛인지입니다. 생산 소리는 이 유닛만 냅니다. */
        bool mSpawnedFromTemplate{};

        /** @brief 지금 떠 있는 스킬 파티클과 지울 때까지 남은 시간(초)입니다. */
        struct FSkillEffect {
            CoreUObject::TObjectRef<Engine::AActor> Actor{};
            float Remaining{};
        };
        Core::TArray<FSkillEffect> mSkillEffects{};

        /**
         * @brief 지금 메시에 걸어 둔 애니 경로입니다. 같은 반복 애니를 매번 처음부터 다시 틀지 않으려고 기억합니다.
         */
        Core::FString mCurrentAnimation{};

        /**
         * @brief Idle 상태에서 반복할 애니입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Animation", Meta = (AssetType = "AnimSequence"))
        Core::FString mIdleAnimation{"Characters/UAL1_Standard/Animations/UAL1_Standard_Anim_Armature_Idle_Loop.masset"};

        /**
         * @brief Move·Chase 상태에서 반복할 애니입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Animation", Meta = (AssetType = "AnimSequence"))
        Core::FString mMoveAnimation{"Characters/UAL1_Standard/Animations/UAL1_Standard_Anim_Armature_Jog_Fwd_Loop.masset"};

        /**
         * @brief Attack 상태에서 쿨다운을 기다리는 동안 반복할 전투 대기 애니입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Animation", Meta = (AssetType = "AnimSequence"))
        Core::FString mCombatIdleAnimation{"Characters/UAL1_Standard/Animations/UAL1_Standard_Anim_Armature_Sword_Idle.masset"};

        /**
         * @brief 공격 한 번에 한 번 재생할 애니입니다. "AttackHit" 노티파이 순간에 피해가 들어갑니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Animation", Meta = (AssetType = "AnimSequence"))
        Core::FString mAttackAnimation{"Characters/UAL1_Standard/Animations/UAL1_Standard_Anim_Armature_Sword_Attack.masset"};

        /**
         * @brief 피해를 받을 때 한 번 재생할 애니입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Animation", Meta = (AssetType = "AnimSequence"))
        Core::FString mHitAnimation{"Characters/UAL1_Standard/Animations/UAL1_Standard_Anim_Armature_Hit_Chest.masset"};

        /**
         * @brief 죽을 때 재생하고 마지막 자세로 멈출 애니입니다. M8에서 래그돌로 바꿉니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Animation", Meta = (AssetType = "AnimSequence"))
        Core::FString mDeathAnimation{"Characters/UAL1_Standard/Animations/UAL1_Standard_Anim_Armature_Death01.masset"};

        /**
         * @brief 공격 애니에 "AttackHit" 노티파이가 없을 때 넣을 위치입니다. 애니 길이의 비율(0~1)입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Animation")
        float mAttackHitRatio{0.4f};

        /** 공격 애니를 이 시각(초)부터 틉니다. 앞쪽 준비 동작이 길 때 잘라 공격 주기를 줄입니다. 예: 페페 3.37초 중 1.5초부터 → 1.87초. */
        UPROPERTY(Edit, Serialize, Category = "Animation")
        float mAttackStartTime{0.0f};

        /**
         * @brief 0보다 크면 공격할 때 목표 쪽으로 이 거리(m)까지 돌진합니다(목표 뒤 1.5m에서 멈춤). 예: 히토리 말 돌격 5m.
         * @details 피해는 공격 컴포넌트의 빔 폭(BeamWidth)으로 앞쪽 띠 안의 적 모두에게 들어갑니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Charge")
        float mChargeDistance{0.0f};

        /**
         * @brief 래그돌 뼈 바디의 회전 감쇠(1/s)입니다. 0이면 물리 에셋 값 그대로. 예: 피카츄 꼬리처럼 가벼운 바디가 펄럭이면 6.
         * @details 언리얼 물리 에셋의 바디별 Angular Damping과 같습니다. 이 이름이 들어간 뼈에만 줄 수도 있습니다(mRagdollDampBones, 쉼표 구분, 비우면 전체).
         */
        UPROPERTY(Edit, Serialize, Category = "Ragdoll")
        float mRagdollAngularDamping{0.0f};

        UPROPERTY(Edit, Serialize, Category = "Ragdoll")
        Core::FString mRagdollDampBones{};

        /** 돌진에 걸리는 시간(초)입니다. */
        UPROPERTY(Edit, Serialize, Category = "Charge")
        float mChargeTime{0.4f};

        FVector mChargeVelocity{};
        float mChargeRemaining{};

        /**
         * @brief 스킬 애니입니다. 비어 있으면 스킬이 없는 유닛입니다. 예: 피카츄 백만볼트 = Spell_Simple_Shoot.
         * @details 언리얼 GAS의 어빌리티처럼 기본 공격과 따로 쿨다운을 가지며, 준비되면 기본 공격보다 먼저 자동으로 씁니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Skill", Meta = (AssetType = "AnimSequence"))
        Core::FString mSkillAnimation{};

        /**
         * @brief 스킬을 다시 쓰기까지 걸리는 시간(초)입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Skill")
        float mSkillCooldown{8.0f};

        /**
         * @brief 스킬 사거리(m)입니다. 기본 공격(근접)보다 멀리서 쏠 수 있습니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Skill")
        float mSkillRange{6.0f};

        /**
         * @brief 스킬 피해량입니다. 맞은 점에서 mSkillRadius 안의 적 모두에게 들어갑니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Skill")
        float mSkillDamage{25.0f};

        /**
         * @brief 스킬 범위 반지름(m)입니다. 0이면 목표 하나만 맞습니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Skill")
        float mSkillRadius{2.5f};

        /**
         * @brief 스킬 애니에서 피해가 들어가는 순간(애니 길이의 비율 0~1)입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Skill")
        float mSkillHitRatio{0.5f};

        /**
         * @brief 스킬이 맞는 순간 띄울 파티클(Content 기준 경로)입니다. 비어 있으면 띄우지 않습니다.
         * @details 예: Particles/Thunderbolt.masset은 빔 목표점이 (0,0,-8)이라, 높이 8m에 띄우면 번개 끝이 목표에 닿습니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Skill")
        Core::FString mSkillEffect{};

        UPROPERTY(Edit, Serialize, Category = "Skill")
        float mSkillEffectHeight{8.0f};

        /** @brief 파티클을 띄워 둘 시간(초)입니다. 지나면 파티클 액터를 지웁니다. */
        UPROPERTY(Edit, Serialize, Category = "Skill")
        float mSkillEffectDuration{0.5f};

        /**
         * @brief 모든 유닛이 같이 쓰는 공통 이펙트입니다(Content 기준 경로). 비우면 그 이펙트만 끕니다.
         * @details 등장은 발밑, 피격은 몸 가운데, 죽음은 발밑에 띄웁니다. 색이 1을 넘는 부분은 블룸으로 번집니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Effect")
        Core::FString mSpawnEffect{"Particles/PS_UnitSpawn.masset"};

        UPROPERTY(Edit, Serialize, Category = "Effect")
        Core::FString mHitEffect{"Particles/PS_UnitHit.masset"};

        UPROPERTY(Edit, Serialize, Category = "Effect")
        Core::FString mDeathEffect{"Particles/PS_UnitDeath.masset"};

        /**
         * @brief 캐릭터마다 다른 공격 이펙트입니다(맵 템플릿에서 정함). 비어 있으면 없습니다.
         * @details 공격이 맞는 프레임(AttackHit)에 목표 몸 가운데에 띄웁니다. 예: 피카츄는 노란 전기, 포도는 보라 즙.
         *          CharacterTest의 Q(헛스윙)에서는 목표가 없으니 내 앞 1.2m에 띄웁니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Effect")
        Core::FString mAttackEffect{};

        /** 공격 이펙트를 목표 몸에서 몇 m 위에 띄울지입니다. 예: 피카츄 백만볼트(Thunderbolt)는 8m 위에서 내리꽂힙니다. */
        UPROPERTY(Edit, Serialize, Category = "Effect")
        float mAttackEffectHeight{};

        /** 공격 동작을 시작할 때 내 몸에 띄우는 이펙트입니다. 예: 피카츄는 노란 전기로 발광합니다. 비어 있으면 없습니다. */
        UPROPERTY(Edit, Serialize, Category = "Effect")
        Core::FString mAttackSelfEffect{};

        /**
         * @brief 공격 동작 동안 몸을 떠는 세기(m)입니다. 0이면 떨지 않습니다.
         * @details 예: 0.04면 메시가 매 프레임 앞뒤·좌우로 최대 4cm씩 흔들려 "부들부들" 힘을 모으는 것처럼 보입니다. 캡슐(충돌)은 그대로입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Effect")
        float mAttackShake{};

        /**
         * @brief 이 값이 있으면 공격이 바로 맞지 않고, 이 메시를 포물선으로 던집니다(ATDLobProjectile). 비어 있으면 근접처럼 바로 맞습니다.
         * @details 예: 포도는 포도알 하나를 던지고, 떨어진 자리에서 공격 이펙트(보라 즙)가 터지며 범위 피해가 들어갑니다.
         *          "Sphere"라고 쓰면 엔진 기본 구를 씁니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Projectile")
        Core::FString mProjectileMesh{};

        /** 던지는 메시에 입힐 재질입니다. 비어 있으면 메시 자기 재질입니다. 예: 포도 열매 재질. */
        UPROPERTY(Edit, Serialize, Category = "Projectile")
        Core::FString mProjectileMaterial{};

        UPROPERTY(Edit, Serialize, Category = "Projectile")
        float mProjectileScale{0.25f};

        /** 포물선 꼭대기 높이(m)입니다. 예: 1.5면 가운데에서 1.5m 위로 떠오릅니다. */
        UPROPERTY(Edit, Serialize, Category = "Projectile")
        float mProjectileArc{1.5f};

        /**
         * @brief 이 값이 있으면 공격이 맞는 순간 입에서 목표까지 이 재질의 막대(혀)가 뻗었다 돌아옵니다. 예: 페페 혀 채찍.
         * @details 엔진 기본 정육면체(1m)를 길이 방향으로 늘려 씁니다. 0~40% 뻗기 → 40~60% 멈춤 → 60~100% 돌아오기.
         */
        UPROPERTY(Edit, Serialize, Category = "Lash")
        Core::FString mLashMaterial{};

        /** 혀 굵기(m)입니다. */
        UPROPERTY(Edit, Serialize, Category = "Lash")
        float mLashWidth{0.08f};

        /** 입 높이(발에서 m)입니다. */
        UPROPERTY(Edit, Serialize, Category = "Lash")
        float mLashHeight{1.0f};

        /** 뻗었다 돌아오는 데 걸리는 전체 시간(초)입니다. */
        UPROPERTY(Edit, Serialize, Category = "Lash")
        float mLashTime{0.3f};

        /** 혀가 나오는 머리뼈 이름입니다. 비우면 발에서 mLashHeight 위를 입으로 씁니다. 예: 페페 "mixamorig:Head". */
        UPROPERTY(Edit, Serialize, Category = "Lash")
        Core::FString mLashMouthBone{};

        /** 머리뼈에서 입까지: 몸 앞쪽(m), 위쪽(m)입니다. 예: 앞 0.15, 위 0.0. */
        UPROPERTY(Edit, Serialize, Category = "Lash")
        float mLashMouthForward{0.15f};

        UPROPERTY(Edit, Serialize, Category = "Lash")
        float mLashMouthUp{0.0f};

        /** 손뼈 이름들(쉼표로 구분)입니다. 있으면 혀를 AttackHit이 아니라 손이 가장 멀리 뻗은 순간에 쏩니다. */
        UPROPERTY(Edit, Serialize, Category = "Lash")
        Core::FString mLashHandBones{};

        /** 삼지창을 들 뼈 이름입니다. 비우면 삼지창이 없습니다. 예: 치이카와 "arm_R". */
        UPROPERTY(Edit, Serialize, Category = "Trident")
        Core::FString mTridentBone{};

        /** 삼지창 재질입니다. 예: Materials/TridentPink.masset. */
        UPROPERTY(Edit, Serialize, Category = "Trident")
        Core::FString mTridentMaterial{};

        /** 뼈에서 손잡이까지 몸 기준 (앞, 오른쪽, 위) 거리(m)입니다. */
        UPROPERTY(Edit, Serialize, Category = "Trident")
        FVector mTridentOffset{0.1f, 0.0f, 0.0f};

        /** 삼지창 크기 배율입니다. 1이면 전체 길이 약 1.3m. */
        UPROPERTY(Edit, Serialize, Category = "Trident")
        float mTridentScale{1.0f};

        /** 찌를 때 앞으로 내미는 거리(m)와 앞으로 눕히는 각도(도)입니다. 예: 0.5m, 75도 → 창끝이 적을 향함. */
        UPROPERTY(Edit, Serialize, Category = "Trident")
        float mTridentStabReach{0.5f};

        UPROPERTY(Edit, Serialize, Category = "Trident")
        float mTridentStabTilt{0.0f};

        /** 무기 모양입니다. 비우면 두 갈래 창, "Guitar"면 일렉 기타(목을 쥐고 휘두름). */
        UPROPERTY(Edit, Serialize, Category = "Trident")
        Core::FString mWeaponShape{};

        /** 무기 금속 부품(브리지·픽업·노브) 재질입니다. 비우면 본체 재질. 예: Materials/GuitarMetal.masset. */
        UPROPERTY(Edit, Serialize, Category = "Trident")
        Core::FString mWeaponAccentMaterial{};

        /** 0보다 크면 찌르기 대신 오른쪽에서 앞을 지나 왼쪽으로 쓸어 휘두르는 각도(도)입니다. 예: 160. */
        UPROPERTY(Edit, Serialize, Category = "Trident")
        float mWeaponSwing{0.0f};

        /** 탈것 스켈레탈 메시입니다. 비우면 걸어 다닙니다. 예: 히토리 → 말(FarmHorseRig). */
        UPROPERTY(Edit, Serialize, Category = "Mount")
        Core::FString mMountMesh{};

        UPROPERTY(Edit, Serialize, Category = "Mount")
        Core::FString mMountIdleAnimation{};

        UPROPERTY(Edit, Serialize, Category = "Mount")
        Core::FString mMountRunAnimation{};

        /** 탈것 크기 배율입니다. */
        UPROPERTY(Edit, Serialize, Category = "Mount")
        float mMountScale{1.0f};

        /** 탈것 방향 보정(도)입니다. 내 메시 보정(MeshYawOffset)에 더합니다. */
        UPROPERTY(Edit, Serialize, Category = "Mount")
        float mMountYawOffset{0.0f};

        /** 탈것의 이 뼈 높이에 내 다리뼈(mMountRiderBone)를 맞춰 앉힙니다. 예: 말 "torso", 히토리 "Leg_L". */
        UPROPERTY(Edit, Serialize, Category = "Mount")
        Core::FString mMountSeatBone{};

        UPROPERTY(Edit, Serialize, Category = "Mount")
        Core::FString mMountRiderBone{};

        /** 위 높이 맞춤에 더하는 값(m)입니다. 안장 두께. */
        UPROPERTY(Edit, Serialize, Category = "Mount")
        float mMountSeatUp{0.1f};

        CoreUObject::TObjectRef<Engine::AActor> mMount{};
        bool mMountBuilt{};
        bool mMountRunning{};
        bool mMountSeated{};
        Int32 mMountSeatTries{};

        Core::TArray<CoreUObject::TObjectRef<Engine::AActor>> mTridentParts{};
        Core::TArray<FMatrix> mTridentLocal{};   ///< 조각마다 "팔뼈 기준" 변환. 월드 = 로컬 × 팔뼈 월드.
        FMatrix mTridentGripLocal{};             ///< 손잡이 위치의 팔뼈 기준 변환(찌를 때 회전 중심).
        bool mTridentBuilt{};
        float mStabElapsed{-1.0f};
        float mStabHitTime{};
        float mStabLength{};

        CoreUObject::TObjectRef<Engine::AActor> mLash{};
        FVector mLashTarget{};
        float mLashElapsed{};
        bool mLashArmed{};
        FVector mLashArmTarget{};
        float mLashArmElapsed{};
        float mLashBestReach{-1000.0f};
        float mLashStartReach{-1000.0f};
        float mLashPeakTime{-2.0f};   ///< 공격 애니에서 손이 가장 멀리 나가는 시각(초). −2 = 아직 안 구함, −1 = 못 구함.
        bool mPreviewAttackPending{};

        /**
         * @brief 효과음(Content 기준 wav 경로)입니다. 비어 있으면 소리를 내지 않습니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Sound")
        Core::FString mAttackSound{};

        UPROPERTY(Edit, Serialize, Category = "Sound")
        Core::FString mSkillCastSound{};

        UPROPERTY(Edit, Serialize, Category = "Sound")
        Core::FString mSkillImpactSound{};

        UPROPERTY(Edit, Serialize, Category = "Sound")
        Core::FString mDeathSound{};

        /**
         * @brief 본진에서 생산되어 나올 때 내는 소리입니다. 맵에 처음부터 놓인 유닛은 내지 않습니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Sound", Meta = (LuaReadable = "true"))
        Core::FString mSpawnSound{};

        /**
         * @brief 내가 이 유닛을 클릭해 골랐을 때 내는 짧은 대답 소리입니다. 비어 있으면 등장 소리(mSpawnSound)를 씁니다.
         * @details 예: 페페는 등장 소리(2.5초)가 길고 시끄러워서 개굴 소리(Pepe_Select.wav, 0.3초)를 둡니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Sound", Meta = (LuaReadable = "true"))
        Core::FString mSelectSound{};

        /**
         * @brief 걷기 동작 소리입니다. 지금은 캐릭터 시험 맵의 걷기 미리보기에서만 냅니다(우클릭 이동 명령은 소리 없음).
         */
        UPROPERTY(Edit, Serialize, Category = "Sound", Meta = (LuaReadable = "true"))
        Core::FString mMoveSound{};

        /**
         * @brief 걷는 동안(Move·Chase) 반복해서 내고, 멈추면 끊는 소리입니다. 예: 고양이가 3초 걸으면 3초만 납니다. 비어 있으면 안 냅니다.
         * @details 이 소리가 있는 유닛은 이동 명령 대답 소리(MoveSound) 대신 이 소리로 걷는 것을 알립니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Sound", Meta = (LuaReadable = "true"))
        Core::FString mMoveLoopSound{};

        /** @brief 지금 반복 중인 걷기 소리의 번호입니다(FSoundPlayer::StopSound에 넘김). 0이면 안 나는 중입니다. */
        Uint32 mMoveLoopSoundId{};

        /** @brief 걷는 상태면 걷기 소리를 켜고, 아니면 끕니다. */
        void UpdateMoveLoopSound(bool Walking);

        /** @brief Lua가 쓰면 PlayPreviewAction이 불립니다. 예: unit:SetStringProperty("PreviewAction", "Attack"). 테스트 맵 전용입니다. */
        UPROPERTY(Transient, Setter = PlayPreviewAction, Meta = (LuaWritable = "true"))
        Core::FString mPreviewAction{};

        UPROPERTY(Edit, Serialize, Category = "Sound")
        float mSoundVolume{0.8f};

        /**
         * @brief 죽을 때 몸 전체에 주는 속도(m/s)입니다. 공격자 반대쪽으로, 살짝 위로 밉니다.
         * @details 언리얼 AddImpulse(bVelChange = true)처럼 무게와 상관없이 같은 속도가 붙습니다.
         *          예전처럼 뼈 하나에 충격량 8을 주면 0.16kg 귀는 8 ÷ 0.16 = 50m/s로 날아갔습니다. 지금은 몸 전체가 2m/s로 넘어갑니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Ragdoll")
        float mDeathPushSpeed{2.0f};

        /**
         * @brief 넉백 질량(kg)입니다. 0이면 몸 크기(캡슐 반높이)로 정합니다. 작을수록 잘 날아갑니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Knockback")
        float mMass{0.0f};

        /**
         * @brief 내 공격 피해 1당 상대에게 주는 충격량(kg·m/s)입니다. 예: 피해 21, 배율 1.5 → 충격량 31.5 → 6kg 치이카와는 5.4m/s.
         */
        UPROPERTY(Edit, Serialize, Category = "Knockback")
        float mKnockbackPerDamage{1.5f};

        FVector mKnockVelocity{};
        float mKnockFloorZ{};
        /** 날아가는 동안 마지막으로 NavMesh 위였던 자리입니다. 벽·건물에 막히거나 착지할 곳을 못 찾으면 여기로 돌아옵니다. */
        FVector mKnockLastValid{};
        bool mKnockAirborne{};
        /** 떠오르기 전 회전입니다. 공중에서 데굴데굴 구르다 착지하면 이 회전으로 돌아옵니다. */
        FQuat mKnockBaseRotation{};
        FVector mKnockSpinAxis{};
        float mKnockSpinAngle{};
        /** 휘두르는 무기의 "손 → 바깥" 수평 방향(월드)입니다. 휘두르는 쪽은 그 반대입니다. */
        FVector mSwingOutward{};

        /**
         * @brief 죽을 때 래그돌을 켤지입니다. 끄면 죽음 애니메이션만 재생합니다.
         * @details 저장된 물리 에셋이 없는 메시(예: 피카츄)는 엔진이 귀·꼬리까지 바디를 자동으로 만들어, 가벼운 귀 바디가 밀리면 날아갑니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Ragdoll")
        bool mUseRagdoll{true};

        /**
         * @brief 죽은 뒤 시체가 남아 있는 시간(초)입니다. 0 이하면 지우지 않습니다.
         * @details 언리얼 AActor::SetLifeSpan처럼 시간이 다 되면 Destroy합니다. 래그돌 바디는 매 프레임 물리 계산을 쓰고 길도 막으므로 오래 두지 않습니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Ragdoll")
        float mCorpseLifeSpan{5.0f};

        /**
         * @brief 죽은 뒤 지난 시간(초)입니다.
         */
        float mTimeSinceDeath{};

        /**
         * @brief Chase 중 마지막으로 경로를 요청한 지점입니다. 목표가 여기서 멀어지면 경로를 다시 잡습니다.
         */
        FVector mChaseGoal{};

        /**
         * @brief 머리 위에 현재 상태(Idle/Move/Chase/Attack/Dead)를 띄우는 글자입니다. 디버깅용입니다.
         */
        CoreUObject::TObjectRef<Engine::UBillboardTextComponent> mStateText{};

        /** @brief 다음 탐색까지 남은 시간(초)입니다. 음수면 아직 첫 탐색 시각을 정하지 않은 것입니다. */
        float mAcquireTimer{-1.0f};

        /** @brief 회피·밀어내기를 2프레임에 1번 하게 하는 프레임 번호입니다. */
        Uint32 mThrottleFrame{};

        /** @brief 유닛마다 다른 번호입니다. 짝수는 짝수 프레임에, 홀수는 홀수 프레임에 회피를 계산하고, 탐색 시작 시각도 이 번호로 흩습니다. */
        Uint32 mThrottleSlot{};

        /** @brief 이웃이 없어 밀어내기를 쉬는 남은 시간(초)입니다. */
        float mSeparationRestTimer{};

        /**
         * @brief 켜면 웨이브 스포너가 본뜰 원본으로만 씁니다. 숨겨지고, 움직이지 않고, 전투 대상 목록에서도 빠집니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Spawn")
        bool mIsSpawnTemplate{};

        /**
         * @brief 켜면 공중 유닛입니다. 마카우, Sol이 씁니다.
         * @details NavMesh 대신 목표로 곧장 날고, 절벽·지대와 무관하며, 유닛 밀어내기·회피 대상이 아닙니다.
         *          전장의 안개에서는 높은 지대에 가려지지 않고 모든 곳을 봅니다. 적도 지상 유닛과 똑같이 공격할 수 있습니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Air")
        bool mIsAirUnit{};

        /** @brief 공중 유닛의 발이 지형 위로 떠 있는 높이(m)입니다. 예: 지대가 7.8m인 곳 위에서는 발 높이 10.8m. */
        UPROPERTY(Edit, Serialize, Category = "Air")
        float mFlightHeight{3.0f};

        /** @brief 공중 유닛이 지형 높이 변화를 따라 오르내리는 속도(m/s)입니다. 절벽 위를 지날 때 부드럽게 오르내리게 합니다. */
        UPROPERTY(Edit, Serialize, Category = "Air")
        float mFlightClimbSpeed{4.0f};

        /**
         * @brief 공중 유닛의 높이를 지형 위 mFlightHeight로 맞춥니다. 전장의 안개가 가진 지형 높이 격자를 읽으며, 격자가 없으면 높이를 그대로 둡니다.
         * @param[in] DeltaTime 지난 시간(초)입니다.
         */
        void UpdateFlightAltitude(float DeltaTime);

        /** @brief 대기 중 적에게 피해를 받으면 공격자를 추격합니다. */
        UPROPERTY(Edit, Serialize, Category = "Combat")
        bool mRetaliateWhenAttacked{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Core::FString mFighterName{};

        /**
         * @brief 머리 위 상태 글자("Move", "Attack" 등)를 처음부터 보일지 정합니다.
         * @details 글자는 항상 붙이되 기본은 숨깁니다. 게임 중에는 Lua가 H 키로 "StateText" 컴포넌트를 모두 보이거나 숨깁니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Debug")
        bool mDebugShowState{false};

        /**
         * @brief 켜면 시작할 때 mDebugMoveGoal로 Move 명령을 스스로 보냅니다. 클릭 입력(A)이 없을 때 이동 확인용입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Debug")
        bool mDebugMoveOnBeginPlay{};

        /**
         * @brief mDebugMoveOnBeginPlay와 같이 켜면 Move 대신 AttackMove로 출발합니다. 가다가 적을 만나면 싸웁니다(웨이브 적과 같은 명령).
         */
        UPROPERTY(Edit, Serialize, Category = "Debug")
        bool mDebugAttackMove{};

        /**
         * @brief 디버그 AttackMove가 막혔을 때 원래 목적지로 재시도하기까지 기다리는 초입니다. 0 이하이면 막힌 경로를 자동 재시도하지 않습니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Debug")
        float mDebugAttackMoveInterval{3.0f};

        /**
         * @brief 시작할 때 걸어갈 테스트 목표 지점(월드 좌표, m)입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Debug")
        FVector mDebugMoveGoal{};

        /**
         * @brief 비어 있지 않으면 시작할 때 이 이름의 액터에게 Attack 명령을 스스로 보냅니다. 클릭 입력(A)이 없을 때 추적 확인용입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Debug")
        Core::FString mDebugAttackTargetName{};
        CoreUObject::TObjectRef<Engine::AActor> mTarget{};
        FVector mMoveGoal{};

        /**
         * @brief AttackMove 명령으로 걷는 중이면 true입니다. 교전이 끝나면 mMoveGoal로 다시 걷습니다. 다른 명령이 오면 false가 됩니다.
         */
        bool mAttackMoving{};

        /** @brief 현재 AttackMove의 재시도 간격과 남은 대기 시간(초)입니다. */
        float mMarchRetryInterval{};
        float mMarchRetryRemaining{};

        /** @brief 배치된 테스트 유닛의 첫 출발까지 남은 시간(초)입니다. */
        float mDebugMoveDelay{};

        /**
         * @brief 메시를 캡슐 기준으로 돌려 붙일 각도(도)입니다. UAL1 모델은 얼굴이 캡슐 앞에서 왼쪽 90도를 보므로 오른쪽으로 90도 돌립니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Mesh")
        float mMeshYawOffset{90.0f};
    };


    /** @brief 유닛의 LateTick을 PostUpdateWork 단계에 불러 주는 작은 컴포넌트입니다(언리얼 AddTickPrerequisite 대신 틱 그룹만 늦춤). */
    UCLASS()
    class UTDUnitLateTickComponent : public Engine::UActorComponent {
        GENERATED_BODY()
    public:
        UTDUnitLateTickComponent();
        void Tick(float DeltaTime) override;
    };

}
