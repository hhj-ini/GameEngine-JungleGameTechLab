#include "TowerDefense/Combat/ATDProjectile.h"
#include "Core/Log/Log.h"
#include "Core/Math/FTransform.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/Component/UStaticMeshComponent.h"
#include "Engine/EPrimitiveType.h"
#include "TowerDefense/Combat/CombatLibrary.h"
#include "TowerDefense/Combat/UHealthComponent.h"

#include <cmath>
#include <numbers>
#include <utility>

namespace {
    constexpr const char* MeshComponentName{ "ProjectileMesh" };
    constexpr const char* MeshPath{ "Meshes/Gizmo/SM_GizmoRotate.masset" };
    // 회전 기즈모(고리 셋)는 바깥 반지름 1m라 0.3배면 지름 0.6m입니다.
    constexpr float MeshScale{ 0.3f };

    // 초당 2.5바퀴, 비스듬한 축으로 돌아 세 고리가 번갈아 앞으로 나오며 굴러가듯 보입니다.
    constexpr float SpinSpeed{ 2.5f * 2.0f * std::numbers::pi_v<float> };
    const FVector SpinAxis{ FVector{ 0.3f, 0.5f, 1.0f }.Normalized() };
}

namespace TowerDefense {

    TowerDefense::ATDProjectile::ATDProjectile() = default;

    TowerDefense::ATDProjectile::~ATDProjectile() = default;

    bool TowerDefense::ATDProjectile::InitializeDefaultComponents() {
        if (!GetComponents().empty()) {
            return false;
        }

        auto Mesh{ CoreUObject::NewObject<Engine::UStaticMeshComponent>() };
        Mesh->SetName(MeshComponentName);
        // 에디터 이동 기즈모(X 빨강, Y 초록, Z 파랑 화살표) 모양 메시입니다. 색은 메시 정점 색이라 머티리얼을 덮어쓰지 않습니다.
        Mesh->SetMeshPath(MeshPath);
        Mesh->SetTransform(FTransform{ FVector{}, FQuat{}, FVector{ MeshScale, MeshScale, MeshScale } });
        Mesh->SetCollisionPreset(PhysicsRuntime::ECollisionPreset::NoCollision);
        Mesh->SetRaycastEnabled(false);

        return AddComponent(std::move(Mesh));
    }

    void TowerDefense::ATDProjectile::Launch(Engine::AActor* Target, const FVector& AimPoint, const TowerDefense::FDamageInfo& Info, float SplashRadius, TowerDefense::ETeam HitTeam) {
        mTarget = Target;
        mAimPoint = AimPoint;
        mInfo = Info;
        mSplashRadius = SplashRadius;
        mHitTeam = HitTeam;
        mLifetime = 0.0f;
        mLaunched = true;
    }

    void TowerDefense::ATDProjectile::Tick(float DeltaTime) {
        Engine::AActor::Tick(DeltaTime);

        if (!mLaunched) {
            return;
        }

        mLifetime += DeltaTime;

        if (mLifetime >= mMaxLifetime) {
            mLaunched = false;
            Destroy();
            return;
        }

        const FVector Location{ GetActorLocation() };
        const FVector ToAim{ mAimPoint - Location };
        const float Step{ mSpeed * DeltaTime };

        if (ToAim.LengthSquared() <= Step * Step) {
            SetActorLocation(mAimPoint);
            Impact();
            return;
        }

        SetActorLocation(Location + ToAim.Normalized() * Step);
        ApplySpin(DeltaTime);
    }

    void TowerDefense::ATDProjectile::ApplySpin(float DeltaTime) {
        Engine::UStaticMeshComponent* Mesh{ GetMeshComponent() };

        if (Mesh == nullptr) {
            return;
        }

        mSpinAngle = std::fmod(mSpinAngle + SpinSpeed * DeltaTime, 2.0f * std::numbers::pi_v<float>);

        // 메시가 루트라 Transform이 곧 액터 위치입니다. 위치·크기는 그대로 두고 회전만 바꿉니다.
        Mesh->SetTransform(FTransform{ GetActorLocation(), FQuat{ SpinAxis, mSpinAngle }, FVector{ MeshScale, MeshScale, MeshScale } });
    }

    void TowerDefense::ATDProjectile::Impact() {
        mLaunched = false;
        mInfo.HitLocation = mAimPoint;

        bool Hit{true};
        if (mSplashRadius > 0.0f) {
            TowerDefense::Combat::ApplyRadialDamage(this, mAimPoint, mSplashRadius, mHitTeam, mInfo);
        }
        else {
            Hit = false;
            Engine::AActor* Target{ mTarget.Get() };
            const TowerDefense::UHealthComponent* Health{ TowerDefense::Combat::FindHealth(Target) };

            if (Health != nullptr && !Health->IsDead()) {
                const float Reach{ Health->GetHitRadius() + mHitTolerance };
                Hit = Target->GetActorLocation().DistanceSquared(mAimPoint) <= Reach * Reach;
            }

            if (Hit) {
                TowerDefense::Combat::ApplyDamage(Target, mInfo);
            }

            // 쏜 타워 이름을 함께 남겨 예측 조준을 켠 타워와 끈 타워의 명중률을 나눠 봅니다.
            const Engine::AActor* Instigator{ mInfo.Instigator.Get() };
            UE_LOG(LogTemp, Log, "[Projectile] {} {}", Instigator != nullptr ? Instigator->GetName() : Core::FString{ "?" }, Hit ? "hit" : "miss");
        }

        FinishImpact(Hit);
    }

    void ATDProjectile::FinishImpact(bool) {
        Destroy();
    }

    float TowerDefense::ATDProjectile::GetSpeed() const {
        return mSpeed;
    }

    Engine::UStaticMeshComponent* TowerDefense::ATDProjectile::GetMeshComponent() const {
        return static_cast<Engine::UStaticMeshComponent*>(FindDefaultComponent(Engine::UStaticMeshComponent::StaticClass(), Core::FName{ MeshComponentName }));
    }

}
