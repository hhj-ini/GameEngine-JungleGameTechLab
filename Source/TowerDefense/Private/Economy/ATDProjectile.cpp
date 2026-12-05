#include "TowerDefense/Combat/ATDProjectile.h"
#include "Core/Log/Log.h"
#include "Core/Math/FTransform.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/Component/UStaticMeshComponent.h"
#include "Engine/EPrimitiveType.h"
#include "TowerDefense/Combat/CombatLibrary.h"
#include "TowerDefense/Combat/UHealthComponent.h"

#include <utility>

namespace {
    constexpr const char* MeshComponentName{ "ProjectileMesh" };
    constexpr float MeshScale{ 0.25f };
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
        Mesh->SetPrimitiveType(Engine::EPrimitiveType::Sphere);
        Mesh->SetMaterialPath("Materials/AttackRed.masset");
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
