#include "TowerDefense/Combat/ATDLobProjectile.h"

#include "CoreUObject/Reflection/Cast.h"
#include "Engine/AParticleSystemActor.h"
#include "Engine/Component/UParticleSystemComponent.h"
#include "Engine/Component/UStaticMeshComponent.h"
#include "Engine/UWorld.h"
#include "TowerDefense/Units/ATDUnit.h"

#include <algorithm>
#include <cmath>

namespace TowerDefense {

    namespace {
        float FlatDistance(const FVector& A, const FVector& B) {
            const float Dx{A.x - B.x};
            const float Dy{A.y - B.y};
            return std::sqrt(Dx * Dx + Dy * Dy);
        }
    }

    void ATDLobProjectile::Launch(Engine::AActor* Target, const FVector& AimPoint, const FDamageInfo& Info, float SplashRadius, ETeam HitTeam) {
        ATDProjectile::Launch(Target, AimPoint, Info, SplashRadius, HitTeam);
        mStart = GetActorLocation();
        mGround = mStart;
        mTotal = std::max(FlatDistance(mStart, AimPoint), 0.01f);

        // 던진 유닛의 모양을 입습니다. 예: 포도 → 기본 구 + 포도 열매 재질, 0.3배, 1.5m 높이.
        if (const auto* Thrower{CoreUObject::Cast<ATDUnit>(Info.Instigator.Get())}) {
            const ATDUnit::FProjectileLook& Look{Thrower->GetProjectileLook()};
            mArc = Look.Arc;
            mImpactEffect = Look.ImpactEffect;
            if (Engine::UStaticMeshComponent* Mesh{GetMeshComponent()}) {
                // "Sphere"면 엔진 기본 구를 씁니다(포도알). 그 밖에는 메시 파일 경로입니다.
                if (Look.Mesh == "Sphere") {
                    Mesh->SetMeshPath("");
                    Mesh->SetPrimitiveType(Engine::EPrimitiveType::Sphere);
                } else {
                    Mesh->SetMeshPath(Look.Mesh);
                }
                Mesh->SetMaterialPath(Look.Material);
                Mesh->SetTransform(FTransform{mStart, FQuat{}, FVector{Look.Scale, Look.Scale, Look.Scale}});
            }
        }
    }

    void ATDLobProjectile::Tick(float DeltaTime) {
        if (mFadeRemaining >= 0.0f) {
            Engine::AActor::Tick(DeltaTime);
            mFadeRemaining -= DeltaTime;
            if (mFadeRemaining < 0.0f) {
                if (auto* Splash{mSplash.Get()}) Splash->Destroy();
                Destroy();
            }
            return;
        }

        // 높이를 뺀 땅 위 위치로 돌려놓고 부모가 직선으로 한 걸음 옮기게 한 뒤, 그 위치에 포물선 높이를 다시 얹습니다.
        SetActorLocation(mGround);
        ATDProjectile::Tick(DeltaTime);
        if (mFadeRemaining >= 0.0f || IsPendingDestroy()) {
            return;   // 이번 걸음에 착탄했습니다.
        }

        mGround = GetActorLocation();
        const float T{std::clamp(FlatDistance(mStart, mGround) / mTotal, 0.0f, 1.0f)};
        SetActorLocation(mGround + FVector{0.0f, 0.0f, 4.0f * mArc * T * (1.0f - T)});
    }

    void ATDLobProjectile::FinishImpact(bool) {
        if (Engine::UStaticMeshComponent* Mesh{GetMeshComponent()}) {
            Mesh->SetHiddenInGame(true);
        }

        // 맞은 자리에 즙 이펙트. 언리얼 SpawnEmitterAtLocation처럼 템플릿을 정하고 지연 스폰을 마칩니다.
        if (Engine::UWorld* World{GetWorld()}; World && !mImpactEffect.empty()) {
            if (auto* Effect{CoreUObject::Cast<Engine::AParticleSystemActor>(World->SpawnActorDeferred(Engine::AParticleSystemActor::StaticClass()))}) {
                Effect->SetActorLocation(GetActorLocation());
                if (auto* Particles{Effect->GetParticleSystemComponent()}) Particles->SetTemplatePath(mImpactEffect);
                Effect->FinishSpawning();
                mSplash = CoreUObject::MakeObjectRef<Engine::AActor>(Effect);
            }
        }
        mFadeRemaining = 1.5f;
    }

}
