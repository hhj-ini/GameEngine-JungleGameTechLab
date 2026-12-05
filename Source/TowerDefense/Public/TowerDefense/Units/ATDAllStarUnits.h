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
    class ATDTrainee : public TowerDefense::ATDUnit {
        GENERATED_BODY()
    public:
        void CopySpawnSettingsFrom(const TowerDefense::ATDUnit& Template) override;
        void BeginPlay() override;

    private:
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
