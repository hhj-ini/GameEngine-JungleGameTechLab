/**
 * @file ATDPoolField.cpp
 * @brief 장판 겉모습 액터 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/ATDPoolField.h"
#include "Core/Math/FTransform.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/Component/UParticleSystemComponent.h"
#include "Engine/Component/USceneComponent.h"
#include "Engine/Component/UStaticMeshComponent.h"
#include "Engine/EPrimitiveType.h"

#include <cmath>
#include <utility>

namespace {
    constexpr const char* DiscComponentName{ "PoolDisc" };
    constexpr const char* MistComponentName{ "PoolMist" };
    constexpr const char* DiscMaterialPath{ "Materials/PoolPurple.masset" };
    constexpr const char* MistParticlePath{ "Particles/PS_PoolField.masset" };

    // 원판은 납작한 구라 가장자리로 갈수록 얇아집니다. 너무 얇으면 울퉁불퉁한 땅에 가장자리가 묻혀
    // 장판이 피해 반경보다 작아 보이므로, 두께를 주고 중심을 바닥 가까이 두어 바닥 높이에서 단면이 피해 반경과 같게 합니다.
    constexpr float DiscThickness{ 0.24f };
    constexpr float DiscLift{ 0.02f };

    // PS_PoolField는 반경 3.5m 장판에 맞춰 만들었습니다. 반경이 다르면 연기 컴포넌트를 가로로만 그 비율만큼 늘입니다.
    // (연기 알갱이도 같은 비율로 조금 커집니다. 4.5m에서 약 1.3배입니다.)
    constexpr float MistAuthoredRadius{ 3.5f };
}

namespace TowerDefense {

    ATDPoolField::ATDPoolField() = default;

    ATDPoolField::~ATDPoolField() = default;

    bool ATDPoolField::InitializeDefaultComponents() {
        if (!GetComponents().empty()) {
            return false;
        }

        auto Root{ CoreUObject::NewObject<Engine::USceneComponent>() };
        Root->SetName("PoolRoot");
        if (!AddComponent(std::move(Root))) {
            return false;
        }

        // 납작하게 누른 구가 원판입니다. 크기와 위치는 ShowField에서 맞춥니다.
        auto Disc{ CoreUObject::NewObject<Engine::UStaticMeshComponent>() };
        Disc->SetName(DiscComponentName);
        Disc->SetPrimitiveType(Engine::EPrimitiveType::Sphere);
        Disc->SetMaterialPath(GetDiscMaterialPath());
        Disc->SetCollisionPreset(PhysicsRuntime::ECollisionPreset::NoCollision);
        Disc->SetRaycastEnabled(false);
        Disc->SetHiddenInGame(true);
        if (!AddComponent(std::move(Disc))) {
            return false;
        }

        auto Mist{ CoreUObject::NewObject<Engine::UParticleSystemComponent>() };
        Mist->SetName(MistComponentName);
        Mist->SetAutoActivate(false);
        Mist->SetTemplatePath(GetMistParticlePath());
        Mist->SetCollisionPreset(PhysicsRuntime::ECollisionPreset::NoCollision);
        Mist->SetRaycastEnabled(false);
        Mist->SetHiddenInGame(true);

        return AddComponent(std::move(Mist));
    }

    void ATDPoolField::ShowField(const FVector& Center, float Radius) {
        auto* Disc{ CoreUObject::Cast<Engine::UStaticMeshComponent>(FindDefaultComponent(Engine::UStaticMeshComponent::StaticClass(), Core::FName{ DiscComponentName })) };
        auto* Mist{ CoreUObject::Cast<Engine::UParticleSystemComponent>(FindDefaultComponent(Engine::UParticleSystemComponent::StaticClass(), Core::FName{ MistComponentName })) };

        if (Disc == nullptr || Mist == nullptr) {
            return;
        }

        const bool Moved{ (Center - mCenter).LengthSquared() > 0.0001f || std::abs(Radius - mRadius) > 0.001f };

        if (Moved || !mVisible) {
            mCenter = Center;
            mRadius = Radius;

            // 컴포넌트 Transform은 월드 기준입니다. 루트를 먼저 옮긴 뒤 원판·연기를 월드 좌표로 다시 맞춥니다.
            SetActorLocation(Center);

            const float Diameter{ Radius * 2.0f };
            Disc->SetTransform(FTransform{ Center + FVector{ 0.0f, 0.0f, DiscLift }, FQuat{}, FVector{ Diameter, Diameter, DiscThickness } });

            const float MistScale{ Radius / GetMistAuthoredRadius() };
            const float MistHeight{ ScaleMistUniformly() ? MistScale : 1.0f };
            Mist->SetTransform(FTransform{ Center, FQuat{}, FVector{ MistScale, MistScale, MistHeight } });
        }

        if (!mVisible) {
            Disc->SetHiddenInGame(false);
            Mist->ActivateSystem(true);
            Mist->SetHiddenInGame(false);
            mVisible = true;
        }
    }

    const char* ATDPoolField::GetDiscMaterialPath() const {
        return DiscMaterialPath;
    }

    const char* ATDPoolField::GetMistParticlePath() const {
        return MistParticlePath;
    }

    float ATDPoolField::GetMistAuthoredRadius() const {
        return MistAuthoredRadius;
    }

    bool ATDPoolField::ScaleMistUniformly() const {
        return false;
    }

    void ATDPoolField::HideField() {
        if (!mVisible) {
            return;
        }

        if (auto* Disc{ CoreUObject::Cast<Engine::UStaticMeshComponent>(FindDefaultComponent(Engine::UStaticMeshComponent::StaticClass(), Core::FName{ DiscComponentName })) }) {
            Disc->SetHiddenInGame(true);
        }

        // 파티클을 비우면 렌더러가 기본 Plane 메시를 그리므로 생성만 멈추고 숨깁니다.
        if (auto* Mist{ CoreUObject::Cast<Engine::UParticleSystemComponent>(FindDefaultComponent(Engine::UParticleSystemComponent::StaticClass(), Core::FName{ MistComponentName })) }) {
            Mist->DeactivateSystem();
            Mist->SetHiddenInGame(true);
        }

        mVisible = false;
    }

}
