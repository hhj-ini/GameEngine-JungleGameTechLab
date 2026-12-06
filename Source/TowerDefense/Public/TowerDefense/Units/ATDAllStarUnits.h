#pragma once

#include "TowerDefense/Units/ATDUnit.h"
#include "TowerDefense/Combat/ATDProjectile.h"
#include "ATDAllStarUnits.generated.h"

namespace Engine {
    class UBillboardComponent;
    class UParticleSystemComponent;
}
namespace Asset {
    class UAnimSequence;
}

namespace TowerDefense {
    UCLASS()
    class ATDChromeDino : public TowerDefense::ATDUnit {
        GENERATED_BODY()
    public:
        void Tick(float DeltaTime) override;
        void EndPlay() override;
        bool IsWindingUp() const { return mWindup > 0.f && GetState() != EUnitState::Dead && !IsQuestionStunned(); }
        const Core::TArray<FVector>& GetChargePath() const { return mChargePath; }
        static constexpr float ChargeRadius{.48f};
    protected:
        void PlayAttackMotion(TowerDefense::UAttackComponent& Attack) override;
        void OnQuestionStun() override;
        bool EnableRagdoll() override;
    private:
        void HandleDeath(Engine::AActor* Killer) override;
        void EndCharge();
        void ShowChargeMarkers();
        void ClearChargeMarkers();
        void HitAlongStep(const FVector& From, const FVector& To);
        void PlayImpactDust(const FVector& GroundPoint);
        Core::TArray<FVector> mChargePath{};
        Core::TArray<CoreUObject::TObjectRef<Engine::UParticleSystemComponent>> mImpactDust{};
        Core::TArray<CoreUObject::TObjectRef<Engine::AActor>> mChargeMarkers{};
        Core::TArray<CoreUObject::TObjectRef<Engine::AActor>> mChargeHits{};
        FVector mDirection{};
        float mWindup{};
        float mTravel{};
        float mCrouch{};
    };

    UCLASS()
    class ATDCoach : public TowerDefense::ATDUnit {
        GENERATED_BODY()
    public:
        void BeginPlay() override;
        void Tick(float DeltaTime) override;
        void HandleCommand(const TowerDefense::FUnitCommand& Command) override;
        float GetQuestionCooldown() const { return mQuestionCooldown; }
        static constexpr float QuestionRange{14.f};
        bool CanAsk(const TowerDefense::ATDUnit* Target) const;
        bool TryAsk(TowerDefense::ATDUnit* Target);
    protected:
        // 질문이 손을 떠나기 전에 자동 추적이 시전 동작을 끊지 않도록 한다.
        bool CanAcquireTarget() const override { return !mQuestionTarget.Get(); }
    private:
        void HandleDeath(Engine::AActor* Killer) override;
        void HandleAnimNotify(const Core::FString& Name) override;
        CoreUObject::TObjectRef<TowerDefense::ATDUnit> mQuestionTarget{};
        float mQuestionCooldown{};
        ECoachMark mNextMark{ECoachMark::Question};
        void ShowAuraRange(bool Selected);
        CoreUObject::TObjectRef<Engine::UStaticMeshComponent> mAuraRange{};
        CoreUObject::TObjectRef<Engine::UParticleSystemComponent> mAuraEffect{};
    };

    UCLASS()
    class ATDCoachQuestion : public Engine::AActor {
        GENERATED_BODY()
    public:
        bool InitializeDefaultComponents() override;
        void Launch(const FVector& Origin, TowerDefense::ATDUnit& Target, ECoachMark mark);
        void Tick(float DeltaTime) override;
    private:
        CoreUObject::TObjectRef<TowerDefense::ATDUnit> mTarget{};
        CoreUObject::TObjectRef<Engine::UParticleSystemComponent> mGlyph{};
        ECoachMark mMark{ECoachMark::Question};
        CoreUObject::TObjectRef<Engine::UParticleSystemComponent> mWake{};
        FVector mOrigin{};
        float mDuration{};
        float mElapsed{};
        float mImpactRemaining{};
    };

    UCLASS()
    class ATDTrainee : public TowerDefense::ATDUnit {
        GENERATED_BODY()
    public:
        void CopySpawnSettingsFrom(const TowerDefense::ATDUnit& Template) override;
        void BeginPlay() override;

    private:
        void HandleDeath(Engine::AActor* Killer) override;
        const wchar_t* mDeathVoice{};
        void OnKeyboardHit(Engine::AActor* Target);
        CoreUObject::TObjectRef<Engine::UParticleSystemComponent> mKeycaps{};
    };

    UCLASS()
    class ATDClaude : public TowerDefense::ATDUnit {
        GENERATED_BODY()
    public:
        ATDClaude();
        bool InitializeDefaultComponents() override;
        void BeginPlay() override;
        void Tick(float DeltaTime) override;

    protected:
        void PlayAttackMotion(TowerDefense::UAttackComponent& Attack) override;
        void OnQuestionStun() override;
        bool EnableRagdoll() override;

    private:
        void HandleDeath(Engine::AActor* Killer) override;
        Index_t mStrokeBone{InvalidIndex};
        FQuat mStrokeBindRotation{};
        bool mStrokePosed{};
        CoreUObject::TObjectRef<Engine::UParticleSystemComponent> mTrail{};
        CoreUObject::TObjectRef<Engine::UParticleSystemComponent> mFlash{};
        CoreUObject::TObjectRef<Engine::AActor> mShotTarget{};
        CoreUObject::TObjectRef<Asset::UAnimSequence> mIdleClip{};
        CoreUObject::TObjectRef<Asset::UAnimSequence> mCastClip{};
        Index_t mIdleRotor{InvalidIndex};
        Index_t mCastRotor{InvalidIndex};
        Index_t mAimBlend{InvalidIndex};
        float mIdleTime{};
        float mReleaseAt{};
        float mReturnAt{};
        float mWindup{};
        float mRayReturnDelay{};
        float mAngle{};
    };

    UCLASS()
    class ATDClaudeStroke : public TowerDefense::ATDProjectile {
        GENERATED_BODY()
    public:
        bool InitializeDefaultComponents() override;
        void Launch(Engine::AActor* Target, const FVector& AimPoint, const FDamageInfo& Info, float SplashRadius, ETeam HitTeam) override;
    protected:
        void FinishImpact(bool Hit) override;
    };

    UCLASS()
    class ATDGPT : public TowerDefense::ATDUnit {
        GENERATED_BODY()
    public:
        void BeginPlay() override;
        void Tick(float DeltaTime) override;
        size_t GetReplyIndex() const { return mReplyIndex; }
    private:
        void HandleDeath(Engine::AActor* Killer) override;
        void PlayAttackMotion(TowerDefense::UAttackComponent& Attack) override;
        void HandleAnimNotify(const Core::FString& Name) override;
        void OnQuestionStun() override;
        void ClearReply();
        CoreUObject::TObjectRef<Engine::AActor> mReplyTarget{};
        CoreUObject::TObjectRef<Engine::UBillboardComponent> mDraft{};
        size_t mReplyIndex{};
    };

    UCLASS()
    class ATDGPTReply : public TowerDefense::ATDProjectile {
        GENERATED_BODY()
    public:
        bool InitializeDefaultComponents() override;
        void Launch(Engine::AActor* Target, const FVector& AimPoint, const FDamageInfo& Info, float SplashRadius, ETeam HitTeam) override;
        void Tick(float DeltaTime) override;
    private:
        void FinishImpact(bool Hit) override;
        size_t mReplyIndex{};
        float mImpactRemaining{};
    };

    UCLASS()
    class ATDGemini : public TowerDefense::ATDUnit {
        GENERATED_BODY()
    public:
        void BeginPlay() override;
    private:
        void HandleDeath(Engine::AActor* Killer) override;
        bool EnableRagdoll() override;
        void HandleAnimNotify(const Core::FString& Name) override;
        CoreUObject::TObjectRef<Engine::UParticleSystemComponent> mReleaseFlash{};
        float mBellPitch{1.f}; // 이번 공격의 "딩" 피치. "링"은 이 5도 위.
    };

    UCLASS()
    class ATDGeminiStar : public TowerDefense::ATDProjectile {
        GENERATED_BODY()
    public:
        bool InitializeDefaultComponents() override;
        void Launch(Engine::AActor* Target, const FVector& AimPoint, const FDamageInfo& Info, float SplashRadius, ETeam HitTeam) override;
        void Tick(float DeltaTime) override;
    protected:
        void FinishImpact(bool Hit) override;
    private:
        CoreUObject::TObjectRef<Engine::UParticleSystemComponent> mWake{};
        CoreUObject::TObjectRef<Engine::UParticleSystemComponent> mImpact{};
        float mFadeRemaining{-1.0f};
    };
}
