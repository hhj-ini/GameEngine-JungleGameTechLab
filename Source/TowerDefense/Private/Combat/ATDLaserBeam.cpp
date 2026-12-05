/**
 * @file ATDLaserBeam.cpp
 * @brief 레이저 빔 액터 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/ATDLaserBeam.h"
#include "Core/Math/FTransform.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/Component/UStaticMeshComponent.h"
#include "Engine/EPrimitiveType.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace {
    constexpr const char* BeamComponentName{ "LaserBeam" };

    // +X축을 Direction(단위 벡터)으로 돌리는 회전입니다.
    FQuat RotateXTo(const FVector& Direction) {
        const FVector XAxis{ 1.0f, 0.0f, 0.0f };
        const float Cos{ std::clamp(XAxis.Dot(Direction), -1.0f, 1.0f) };

        if (Cos > 0.9999f) {
            return FQuat{};
        }
        if (Cos < -0.9999f) {
            return FQuat{ FVector{ 0.0f, 0.0f, 1.0f }, 3.14159265f };
        }

        const FVector Axis{ XAxis.Cross(Direction).Normalized() };
        const float Angle{ std::acos(Cos) };
        const FQuat Rotation{ Axis, Angle };

        // 축-각 회전의 방향 규약이 반대인 엔진이어도 맞도록, 실제로 X가 Direction으로 가는지 확인합니다.
        if ((Rotation * XAxis).Dot(Direction) > 0.999f) {
            return Rotation;
        }
        return FQuat{ Axis, -Angle };
    }
}

namespace TowerDefense {

    ATDLaserBeam::ATDLaserBeam() = default;

    ATDLaserBeam::~ATDLaserBeam() = default;

    bool ATDLaserBeam::InitializeDefaultComponents() {
        if (!GetComponents().empty()) {
            return false;
        }

        // 1m 정육면체 하나가 루트입니다. 액터 크기를 (길이, 굵기, 굵기)로 늘여 빔으로 씁니다.
        auto Beam{ CoreUObject::NewObject<Engine::UStaticMeshComponent>() };
        Beam->SetName(BeamComponentName);
        Beam->SetPrimitiveType(Engine::EPrimitiveType::Cube);
        Beam->SetMaterialPath("Materials/AttackRed.masset");
        Beam->SetCollisionPreset(PhysicsRuntime::ECollisionPreset::NoCollision);
        Beam->SetRaycastEnabled(false);
        Beam->SetHiddenInGame(true);

        return AddComponent(std::move(Beam));
    }

    void ATDLaserBeam::ShowBeam(const FVector& From, const FVector& To, float Width) {
        const FVector Delta{ To - From };
        const float Length{ Delta.Length() };

        if (Length < 0.01f) {
            HideBeam();
            return;
        }

        // 정육면체 중심을 두 점 가운데에 두고, X축을 빔 방향으로 돌려 길이만큼 늘입니다.
        FTransform Transform{ GetActorTransform() };
        Transform.mLocation = From + Delta * 0.5f;
        Transform.mRotation = RotateXTo(Delta * (1.0f / Length));
        Transform.mScale = FVector{ Length, Width, Width };
        SetActorTransform(Transform);

        if (auto* Beam{ CoreUObject::Cast<Engine::UStaticMeshComponent>(FindDefaultComponent(Engine::UStaticMeshComponent::StaticClass(), Core::FName{ BeamComponentName })) }) {
            Beam->SetHiddenInGame(false);
        }
    }

    void ATDLaserBeam::HideBeam() {
        if (auto* Beam{ CoreUObject::Cast<Engine::UStaticMeshComponent>(FindDefaultComponent(Engine::UStaticMeshComponent::StaticClass(), Core::FName{ BeamComponentName })) }) {
            Beam->SetHiddenInGame(true);
        }
    }

}
