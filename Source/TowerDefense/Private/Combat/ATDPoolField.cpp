/**
 * @file ATDPoolField.cpp
 * @brief 장판 겉모습 액터 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/ATDPoolField.h"
#include "Core/Math/FRotator.h"
#include "Core/Math/FTransform.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/Component/UDecalComponent.h"
#include "Engine/Component/UParticleSystemComponent.h"
#include "Engine/Component/USceneComponent.h"

#include <cmath>
#include <utility>

namespace {
    constexpr const char* DecalComponentName{ "FieldDecal" };
    constexpr const char* MistComponentName{ "PoolMist" };
    constexpr const char* DecalTexturePath{ "Textures/Effects/PoolFieldDecal.png" };
    constexpr const char* MistParticlePath{ "Particles/PS_PoolField.masset" };

    // 데칼의 로컬 X축을 -Z(아래)로 돌려 지면에 투영합니다. Sol처럼 캡슐 중심이 지면보다 위에 있는 유닛과
    // 경사면·단차까지 안정적으로 덮도록 중심을 0.5m 낮추고 위아래 반깊이 3.0m(총 6m 범위)로 잡습니다.
    constexpr float DecalVerticalOffset{ 0.5f };
    constexpr float DecalHalfDepth{ 3.0f };
    constexpr float DefaultDecalOpacity{ 0.45f };
    constexpr Int32 DecalSortOrder{ 1 };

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

        auto Decal{ CoreUObject::NewObject<Engine::UDecalComponent>() };
        Decal->SetName(DecalComponentName);
        Decal->SetTexturePath(GetDecalTexturePath());
        Decal->SetOpacity(GetDecalOpacity());
        Decal->SetSortOrder(DecalSortOrder);

        SetVisible(false);

        if (!AddComponent(std::move(Decal))) {
            return false;
        }

        const char* MistPath{ GetMistParticlePath() };
        if (MistPath == nullptr || MistPath[0] == '\0') {
            return true;
        }

        auto Mist{ CoreUObject::NewObject<Engine::UParticleSystemComponent>() };
        Mist->SetName(MistComponentName);
        Mist->SetAutoActivate(false);
        Mist->SetTemplatePath(MistPath);
        Mist->SetCollisionPreset(PhysicsRuntime::ECollisionPreset::NoCollision);
        Mist->SetRaycastEnabled(false);
        Mist->SetHiddenInGame(true);

        return AddComponent(std::move(Mist));
    }

    void ATDPoolField::ShowField(const FVector& Center, float Radius) {
        auto* Decal{ CoreUObject::Cast<Engine::UDecalComponent>(FindDefaultComponent(Engine::UDecalComponent::StaticClass(), Core::FName{ DecalComponentName })) };

        if (Decal == nullptr || Radius <= 0.0f) {
            return;
        }

        auto* Mist{ CoreUObject::Cast<Engine::UParticleSystemComponent>(FindDefaultComponent(Engine::UParticleSystemComponent::StaticClass(), Core::FName{ MistComponentName })) };

        const bool RadiusChanged{ !mVisible || std::abs(Radius - mRadius) > 0.001f };
        const bool Moved{ RadiusChanged || (Center - mCenter).LengthSquared() > 0.0001f };

        if (Moved) {
            mCenter = Center;
            mRadius = Radius;

            // 컴포넌트 Transform은 월드 기준입니다. 루트를 먼저 옮긴 뒤 데칼·파티클을 월드 좌표로 다시 맞춥니다.
            SetActorLocation(Center);

            if (RadiusChanged) {
                Decal->SetExtent(FVector{ DecalHalfDepth, Radius, Radius });
            }

            const FVector DecalLocation{ Center - FVector{ 0.0f, 0.0f, DecalVerticalOffset } };
            const FQuat DownRotation{ FRotator{ -90.0f, 0.0f, 0.0f }.Quaternion() };
            Decal->SetTransform(FTransform{ DecalLocation, DownRotation, FVector{ 1.0f, 1.0f, 1.0f } });

            if (Mist != nullptr) {
                const float MistScale{ Radius / GetMistAuthoredRadius() };
                const float MistHeight{ ScaleMistUniformly() ? MistScale : 1.0f };
                Mist->SetTransform(FTransform{ Center, FQuat{}, FVector{ MistScale, MistScale, MistHeight } });
            }
        }

        if (!mVisible) {
            SetVisible(true);
            if (Mist != nullptr) {
                Mist->ActivateSystem(true);
                Mist->SetHiddenInGame(false);
            }
            mVisible = true;
        }
    }

    const char* ATDPoolField::GetDecalTexturePath() const {
        return DecalTexturePath;
    }

    float ATDPoolField::GetDecalOpacity() const {
        return DefaultDecalOpacity;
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

        SetVisible(false);

        // 파티클을 비우면 렌더러가 기본 Plane 메시를 그리므로 생성만 멈추고 숨깁니다.
        if (auto* Mist{ CoreUObject::Cast<Engine::UParticleSystemComponent>(FindDefaultComponent(Engine::UParticleSystemComponent::StaticClass(), Core::FName{ MistComponentName })) }) {
            Mist->DeactivateSystem();
            Mist->SetHiddenInGame(true);
        }

        mVisible = false;
    }

}
