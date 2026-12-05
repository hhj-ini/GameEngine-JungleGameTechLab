/**
 * @file ATDLaserBeam.cpp
 * @brief 레이저 빔 액터 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/ATDLaserBeam.h"
#include "Core/Math/FTransform.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/Component/UParticleSystemComponent.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace {
    constexpr const char* BeamComponentName{ "LaserBeam" };
    constexpr const char* BeamParticlePath{ "Particles/PS_LaserBeam.masset" };

    // 파티클 에셋의 빔은 에미터 기준 (0, BeamAssetLength, 0)까지 갑니다.
    // 빔 굵기는 컴포넌트 X 크기를 따르므로, 길이는 Y 크기로 늘여 굵기와 따로 맞춥니다.
    constexpr float BeamAssetLength{ 6.0f };

    // Axis(단위 벡터)를 Direction(단위 벡터)으로 돌리는 회전입니다.
    FQuat RotateAxisTo(const FVector& Axis, const FVector& Direction) {
        const float Cos{ std::clamp(Axis.Dot(Direction), -1.0f, 1.0f) };

        if (Cos > 0.9999f) {
            return FQuat{};
        }
        if (Cos < -0.9999f) {
            return FQuat{ FVector{ 0.0f, 0.0f, 1.0f }, 3.14159265f };
        }

        const FVector RotationAxis{ Axis.Cross(Direction).Normalized() };
        const float Angle{ std::acos(Cos) };
        const FQuat Rotation{ RotationAxis, Angle };

        // 축-각 회전의 방향 규약이 반대인 엔진이어도 맞도록, 실제로 Axis가 Direction으로 가는지 확인합니다.
        if ((Rotation * Axis).Dot(Direction) > 0.999f) {
            return Rotation;
        }
        return FQuat{ RotationAxis, -Angle };
    }
}

namespace TowerDefense {

    ATDLaserBeam::ATDLaserBeam() = default;

    ATDLaserBeam::~ATDLaserBeam() = default;

    bool ATDLaserBeam::InitializeDefaultComponents() {
        if (!GetComponents().empty()) {
            return false;
        }

        // 빔 파티클 하나가 루트입니다. 쏠 때만 켭니다.
        auto Beam{ CoreUObject::NewObject<Engine::UParticleSystemComponent>() };
        Beam->SetName(BeamComponentName);
        Beam->SetAutoActivate(false);
        Beam->SetTemplatePath(BeamParticlePath);
        Beam->SetCollisionPreset(PhysicsRuntime::ECollisionPreset::NoCollision);
        Beam->SetRaycastEnabled(false);
        Beam->SetHiddenInGame(true);

        return AddComponent(std::move(Beam));
    }

    void ATDLaserBeam::ShowBeam(const FVector& From, const FVector& To, float WidthScale) {
        const FVector Delta{ To - From };
        const float Length{ Delta.Length() };

        if (Length < 0.01f) {
            HideBeam();
            return;
        }

        // 에미터를 시작점에 두고 Y축을 대상 쪽으로 돌린 뒤, Y 크기로 길이를, X 크기로 굵기를 맞춥니다.
        FTransform Transform{ GetActorTransform() };
        Transform.mLocation = From;
        Transform.mRotation = RotateAxisTo(FVector{ 0.0f, 1.0f, 0.0f }, Delta * (1.0f / Length));
        Transform.mScale = FVector{ WidthScale, Length / BeamAssetLength, 1.0f };
        SetActorTransform(Transform);

        if (mVisible) {
            return;
        }

        if (Engine::UParticleSystemComponent * Beam{ FindBeam() }) {
            // 꺼 둘 때 남은 파티클을 버리고 처음부터 다시 띄웁니다.
            Beam->ActivateSystem(true);
            Beam->SetHiddenInGame(false);
            mVisible = true;
        }
    }

    void ATDLaserBeam::HideBeam() {
        if (!mVisible) {
            return;
        }

        // 심 빔은 수명이 없어 생성만 멈추면 남으므로 컴포넌트째 숨깁니다.
        // ResetParticles로 비우면 안 됩니다. 파티클 데이터가 없으면 렌더러가 컴포넌트를 기본 Plane 메시로 그립니다.
        if (Engine::UParticleSystemComponent * Beam{ FindBeam() }) {
            Beam->DeactivateSystem();
            Beam->SetHiddenInGame(true);
        }
        mVisible = false;
    }

    Engine::UParticleSystemComponent* ATDLaserBeam::FindBeam() {
        return CoreUObject::Cast<Engine::UParticleSystemComponent>(FindDefaultComponent(Engine::UParticleSystemComponent::StaticClass(), Core::FName{ BeamComponentName }));
    }

}
