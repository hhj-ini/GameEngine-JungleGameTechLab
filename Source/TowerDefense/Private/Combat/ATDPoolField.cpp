/**
 * @file ATDPoolField.cpp
 * @brief 피해 장판 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/ATDPoolField.h"
#include "Core/Math/FTransform.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "CoreUObject/TObjectRef.h"
#include "Engine/Component/UParticleSystemComponent.h"
#include "Engine/Component/USceneComponent.h"
#include "Engine/Component/UStaticMeshComponent.h"
#include "Engine/EPrimitiveType.h"
#include "TowerDefense/Combat/CombatLibrary.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Economy/TowerDefenseBalance.h"

#include <algorithm>
#include <utility>

namespace {
    constexpr const char* DiscComponentName{ "PoolDisc" };
    constexpr const char* DiscMaterialPath{ "Materials/PoolPurple.masset" };
    constexpr const char* MistParticlePath{ "Particles/PS_PoolField.masset" };

    // 원판 두께(m)와 바닥에서 띄우는 높이(m)입니다. 땅에 파묻혀 깜빡이지 않게 살짝 띄웁니다.
    constexpr float DiscThickness{ 0.05f };
    constexpr float DiscLift{ 0.03f };
    // 깔릴 때 퍼지는 시간과 사라지기 전 오그라드는 시간(초)입니다.
    constexpr float GrowSeconds{ 0.2f };
    constexpr float ShrinkSeconds{ 0.3f };
    constexpr float MinVisualScale{ 0.3f };
}

namespace TowerDefense {

    ATDPoolField::ATDPoolField() = default;

    ATDPoolField::~ATDPoolField() = default;

    bool ATDPoolField::InitializeDefaultComponents() {
        if (!GetComponents().empty()) {
            return false;
        }

        // 크기가 1인 빈 루트를 두고 원판 크기는 원판 컴포넌트에만 줍니다. 연기 파티클이 같이 늘어나지 않게 합니다.
        auto Root{ CoreUObject::NewObject<Engine::USceneComponent>() };
        Root->SetName("PoolRoot");
        if (!AddComponent(std::move(Root))) {
            return false;
        }

        // 납작하게 누른 구가 원판입니다. 크기는 Start에서 반경에 맞춥니다.
        auto Disc{ CoreUObject::NewObject<Engine::UStaticMeshComponent>() };
        Disc->SetName(DiscComponentName);
        Disc->SetPrimitiveType(Engine::EPrimitiveType::Sphere);
        Disc->SetMaterialPath(DiscMaterialPath);
        Disc->SetCollisionPreset(PhysicsRuntime::ECollisionPreset::NoCollision);
        Disc->SetRaycastEnabled(false);
        Disc->SetTransform(FTransform{ FVector{ 0.0f, 0.0f, DiscLift }, FQuat{}, FVector{ 0.0f, 0.0f, DiscThickness } });
        if (!AddComponent(std::move(Disc))) {
            return false;
        }

        auto Mist{ CoreUObject::NewObject<Engine::UParticleSystemComponent>() };
        Mist->SetName("PoolMist");
        Mist->SetTemplatePath(MistParticlePath);
        Mist->SetCollisionPreset(PhysicsRuntime::ECollisionPreset::NoCollision);
        Mist->SetRaycastEnabled(false);

        return AddComponent(std::move(Mist));
    }

    void ATDPoolField::Start(const TowerDefense::FDamageInfo& Info, float Radius, float Duration, TowerDefense::ETeam HitTeam) {
        mInfo = Info;
        mRadius = Radius;
        mDuration = Duration;
        mHitTeam = HitTeam;
        mAge = 0.0f;
        mDamageTimer = 0.0f;
        mStarted = true;
        UpdateDiscScale();
    }

    void ATDPoolField::Tick(float DeltaTime) {
        Engine::AActor::Tick(DeltaTime);

        if (!mStarted) {
            return;
        }

        const TowerDefense::ATDGameMode* GameMode{ TowerDefense::ATDGameMode::Get(this) };
        mAge += DeltaTime;

        if (mAge >= mDuration || (GameMode != nullptr && GameMode->IsGameOver())) {
            mStarted = false;
            Destroy();
            return;
        }

        UpdateDiscScale();

        // 초당 피해를 일정 간격으로 나눠 넣습니다. 장판 위에 오래 있을수록 많이 맞습니다.
        mDamageTimer += DeltaTime;

        while (mDamageTimer >= TowerDefense::Balance::PoolTickInterval) {
            mDamageTimer -= TowerDefense::Balance::PoolTickInterval;
            DealDamage(TowerDefense::Balance::PoolTickInterval);
        }
    }

    void ATDPoolField::DealDamage(float Seconds) {
        // 피해로 대상이 죽거나 사라질 수 있으므로 먼저 약한 참조로 모아 둡니다.
        Core::TArray<CoreUObject::TObjectRef<Engine::AActor>> Targets{};

        for (Engine::AActor* Target : TowerDefense::Combat::FindTargets(this, GetActorLocation(), mRadius, mHitTeam)) {
            Targets.push_back(Target);
        }

        for (const CoreUObject::TObjectRef<Engine::AActor>& Ref : Targets) {
            Engine::AActor* Target{ Ref.Get() };
            const TowerDefense::UHealthComponent* Health{ TowerDefense::Combat::FindHealth(Target) };

            if (Target == nullptr || Health == nullptr || Health->IsDead()) {
                continue;
            }

            // 잃은 체력 비율만큼 피해가 오릅니다. 다 죽어 가는 적은 최대 PoolMissingHPBonus배입니다.
            const float MaxHP{ Health->GetMaxHP() };
            const float Missing{ MaxHP > 0.0f ? std::clamp(1.0f - Health->GetHP() / MaxHP, 0.0f, 1.0f) : 0.0f };
            const float Bonus{ 1.0f + (TowerDefense::Balance::PoolMissingHPBonus - 1.0f) * Missing };

            TowerDefense::FDamageInfo Info{ mInfo };
            Info.Amount = mInfo.Amount * Seconds * Bonus;
            Info.HitLocation = Target->GetActorLocation();
            TowerDefense::Combat::ApplyDamage(Target, Info);
        }
    }

    void ATDPoolField::UpdateDiscScale() {
        auto* Disc{ CoreUObject::Cast<Engine::UStaticMeshComponent>(FindDefaultComponent(Engine::UStaticMeshComponent::StaticClass(), Core::FName{ DiscComponentName })) };

        if (Disc == nullptr) {
            return;
        }

        // 깔릴 때 빠르게 퍼지고, 끝나기 직전에 오그라듭니다. 피해 반경은 그대로입니다.
        const float Grow{ std::min(mAge / GrowSeconds, 1.0f) };
        const float Shrink{ std::clamp((mDuration - mAge) / ShrinkSeconds, 0.0f, 1.0f) };
        const float Visual{ MinVisualScale + (1.0f - MinVisualScale) * std::min(Grow, Shrink) };
        const float Diameter{ mRadius * 2.0f * Visual };

        Disc->SetTransform(FTransform{ FVector{ 0.0f, 0.0f, DiscLift }, FQuat{}, FVector{ Diameter, Diameter, DiscThickness } });
    }

}
