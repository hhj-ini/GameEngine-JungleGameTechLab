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
#include <initializer_list>
#include <utility>

namespace {
    constexpr const char* BeamComponentName{ "LaserBeam" };
    constexpr const char* BeamParticlePath{ "Particles/PS_LaserBeam.masset" };
    constexpr const char* MuzzleComponentName{ "LaserMuzzle" };
    constexpr const char* MuzzleParticlePath{ "Particles/PS_LaserMuzzle.masset" };
    constexpr const char* ImpactComponentName{ "LaserImpact" };
    constexpr const char* ImpactParticlePath{ "Particles/PS_LaserImpact.masset" };

    // 발사구 섬광은 빔이 굵어져도 덜 커지게 하고, 피격 불꽃은 빔 굵기만큼 커지게 합니다.
    constexpr float MuzzleBaseScale{ 0.6f };
    constexpr float MuzzleWidthScale{ 0.4f };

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

        // 빔 파티클이 루트이고, 발사구 섬광과 피격 불꽃이 양 끝에 붙습니다. 셋 다 쏠 때만 켭니다.
        // 빔은 길이에 맞춰 Y로 늘이므로, 사각형 파티클을 쓰는 두 끝 효과는 늘어나지 않게 따로 둡니다.
        for (const auto& [Name, Path] : { std::pair{ BeamComponentName, BeamParticlePath }, std::pair{ MuzzleComponentName, MuzzleParticlePath }, std::pair{ ImpactComponentName, ImpactParticlePath } }) {
            auto Effect{ CoreUObject::NewObject<Engine::UParticleSystemComponent>() };
            Effect->SetName(Name);
            Effect->SetAutoActivate(false);
            Effect->SetTemplatePath(Path);
            Effect->SetCollisionPreset(PhysicsRuntime::ECollisionPreset::NoCollision);
            Effect->SetRaycastEnabled(false);
            Effect->SetHiddenInGame(true);

            if (!AddComponent(std::move(Effect))) {
                return false;
            }
        }

        return true;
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

        // 루트가 아닌 컴포넌트는 월드 변환을 직접 줍니다. 빔 방향을 그대로 따르되 크기는 고르게 키웁니다.
        const float MuzzleScale{ MuzzleBaseScale + MuzzleWidthScale * WidthScale };
        if (Engine::UParticleSystemComponent * Muzzle{ FindEffect(MuzzleComponentName) }) {
            Muzzle->SetTransform(FTransform{ From, Transform.mRotation, FVector{ MuzzleScale, MuzzleScale, MuzzleScale } });
        }
        if (Engine::UParticleSystemComponent * Impact{ FindEffect(ImpactComponentName) }) {
            Impact->SetTransform(FTransform{ To, FQuat{}, FVector{ WidthScale, WidthScale, WidthScale } });
        }

        if (mVisible) {
            return;
        }

        // 꺼 둘 때 남은 파티클을 버리고 처음부터 다시 띄웁니다.
        for (const char* Name : { BeamComponentName, MuzzleComponentName, ImpactComponentName }) {
            if (Engine::UParticleSystemComponent * Effect{ FindEffect(Name) }) {
                Effect->ActivateSystem(true);
                Effect->SetHiddenInGame(false);
            }
        }
        mVisible = true;
    }

    void ATDLaserBeam::HideBeam() {
        if (!mVisible) {
            return;
        }

        // 심 빔은 수명이 없어 생성만 멈추면 남으므로 컴포넌트째 숨깁니다.
        // ResetParticles로 비우면 안 됩니다. 파티클 데이터가 없으면 렌더러가 컴포넌트를 기본 Plane 메시로 그립니다.
        // 양 끝 효과도 파티클이 다 사라진 컴포넌트가 Plane으로 그려지지 않게 함께 숨깁니다.
        for (const char* Name : { BeamComponentName, MuzzleComponentName, ImpactComponentName }) {
            if (Engine::UParticleSystemComponent * Effect{ FindEffect(Name) }) {
                Effect->DeactivateSystem();
                Effect->SetHiddenInGame(true);
            }
        }
        mVisible = false;
    }

    Engine::UParticleSystemComponent* ATDLaserBeam::FindEffect(const char* Name) {
        return CoreUObject::Cast<Engine::UParticleSystemComponent>(FindDefaultComponent(Engine::UParticleSystemComponent::StaticClass(), Core::FName{ Name }));
    }

}
