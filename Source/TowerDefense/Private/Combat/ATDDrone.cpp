/**
 * @file ATDDrone.cpp
 * @brief 자폭 벌레 구현입니다. 바닥을 지그재그로 기어가 표적에 닿으면 터집니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/ATDDrone.h"
#include "Core/Math/FTransform.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/Component/UStaticMeshComponent.h"
#include "Engine/Component/USceneComponent.h"
#include "Engine/EPrimitiveType.h"
#include "TowerDefense/Combat/CombatLibrary.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Economy/TowerDefenseBalance.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <utility>

namespace {
    // 몸집 가장자리에서 이만큼(수평 거리) 안에 들어오면 터집니다.
    constexpr float FuseDistance{ 0.4f };
    // 표적을 잃었을 때 다시 찾는 간격(초)입니다. 매 프레임 전투 목록을 훑지 않게 합니다.
    constexpr float SeekInterval{ 0.25f };

    // 벌레 걸음: 짧게 내달렸다(Dash) 잠깐 멈칫(Pause)하기를 반복합니다.
    constexpr float DashSeconds{ 0.33f };
    constexpr float PauseSeconds{ 0.12f };
    constexpr float DashSpeedScale{ 1.4f };
    // 진행 방향을 좌우로 흔드는 폭(라디안)과 빠르기(라디안/초)입니다. 지그재그로 기어갑니다.
    constexpr float WiggleAngle{ 0.6f };
    constexpr float WiggleRate{ 11.0f };
    // 바닥 높이를 표적 높이 쪽으로 맞추는 최대 속도(m/s)입니다. 언덕에서 순간이동하지 않게 합니다.
    constexpr float ClimbSpeed{ 2.5f };
    // 걷는 동안 몸이 통통 튀는 높이(m)입니다.
    constexpr float BobHeight{ 0.04f };

    Engine::UStaticMeshComponent* AddPrimitive(Engine::AActor& Actor, const char* Name, Engine::EPrimitiveType Type, const char* Material, const FVector& Location, const FVector& Scale) {
        auto Mesh{ CoreUObject::NewObject<Engine::UStaticMeshComponent>() };
        Mesh->SetName(Name);
        Mesh->SetPrimitiveType(Type);
        Mesh->SetMaterialPath(Material);
        Mesh->SetTransform(FTransform{ Location, FQuat{}, Scale });
        Mesh->SetCollisionPreset(PhysicsRuntime::ECollisionPreset::NoCollision);
        Mesh->SetRaycastEnabled(false);
        auto* Raw{ Mesh.get() };
        return Actor.AddComponent(std::move(Mesh)) ? Raw : nullptr;
    }
}

namespace TowerDefense {

    ATDDrone::ATDDrone() = default;

    ATDDrone::~ATDDrone() = default;

    bool ATDDrone::InitializeDefaultComponents() {
        if (!GetComponents().empty()) {
            return false;
        }

        // 크기가 1인 빈 루트를 두어 몸통 크기가 탄두에 번지지 않게 합니다(타워 Feet와 같은 방식).
        auto Root{ CoreUObject::NewObject<Engine::USceneComponent>() };
        Root->SetName("DroneRoot");
        if (!AddComponent(std::move(Root))) {
            return false;
        }

        // +X가 앞입니다. 빨간 배(폭약), 노란 머리, 회색 다리 세 쌍인 벌레 모양입니다. 발밑(Z=0)이 액터 위치입니다.
        using Engine::EPrimitiveType;
        if (AddPrimitive(*this, "BugAbdomen", EPrimitiveType::Sphere, "Materials/AttackRed.masset", FVector{ -0.12f, 0.0f, 0.16f }, FVector{ 0.5f, 0.34f, 0.24f }) == nullptr
            || AddPrimitive(*this, "BugHead", EPrimitiveType::Sphere, "Materials/SafetyYellow.masset", FVector{ 0.2f, 0.0f, 0.14f }, FVector{ 0.2f, 0.2f, 0.17f }) == nullptr) {
            return false;
        }

        constexpr std::array<float, 3> LegX{ -0.16f, 0.0f, 0.14f };
        for (std::size_t Index{}; Index < LegX.size(); ++Index) {
            const Core::FString Name{ "BugLegs" + std::to_string(Index) };
            if (AddPrimitive(*this, Name.c_str(), EPrimitiveType::Cube, "Materials/Wall.masset", FVector{ LegX[Index], 0.0f, 0.06f }, FVector{ 0.04f, 0.62f, 0.03f }) == nullptr) {
                return false;
            }
        }
        return true;
    }

    void ATDDrone::Launch(Engine::AActor* Target, const TowerDefense::FDamageInfo& Info, float SplashRadius, float SeekRadius, TowerDefense::ETeam HitTeam) {
        mTarget = Target;
        mInfo = Info;
        mSplashRadius = SplashRadius;
        mSeekRadius = SeekRadius;
        mHitTeam = HitTeam;
        mLifetime = 0.0f;
        mSeekCooldown = 0.0f;
        mGaitTime = 0.0f;
        mGroundZ = GetActorLocation().z;
        // 여러 마리가 같은 박자로 움직이지 않게 걸음 위상을 흩습니다.
        static Uint32 Seed{ 0x9E3779B9u };
        Seed = Seed * 1664525u + 1013904223u;
        mGaitOffset = static_cast<float>(Seed >> 8) / static_cast<float>(1u << 24) * (DashSeconds + PauseSeconds) * 4.0f;
        mLaunched = true;
    }

    bool ATDDrone::IsLaunched() const {
        return mLaunched;
    }

    void ATDDrone::Tick(float DeltaTime) {
        Engine::AActor::Tick(DeltaTime);

        if (!mLaunched) {
            return;
        }

        const TowerDefense::ATDGameMode* GameMode{ TowerDefense::ATDGameMode::Get(this) };
        mLifetime += DeltaTime;

        if (mLifetime >= TowerDefense::Balance::DroneLifetime || (GameMode != nullptr && GameMode->IsGameOver())) {
            mLaunched = false;
            Destroy();
            return;
        }

        const FVector Location{ GetActorLocation() };
        Engine::AActor* Target{ mTarget.Get() };
        const TowerDefense::UHealthComponent* Health{ TowerDefense::Combat::FindHealth(Target) };

        // 표적이 죽었으면 주변에서 가장 가까운 적으로 바꿉니다. 없으면 제자리에서 기다립니다.
        if (Health == nullptr || Health->IsDead()) {
            mSeekCooldown -= DeltaTime;
            if (mSeekCooldown > 0.0f) {
                return;
            }
            mSeekCooldown = SeekInterval;
            Target = TowerDefense::Combat::FindClosestTarget(this, Location, mSeekRadius, mHitTeam);
            mTarget = Target;
            Health = TowerDefense::Combat::FindHealth(Target);
            if (Health == nullptr || Health->IsDead()) {
                return;
            }
        }

        const FVector TargetLocation{ Target->GetActorLocation() };
        const FVector Flat{ TargetLocation.x - Location.x, TargetLocation.y - Location.y, 0.0f };
        const float Distance{ Flat.Length() };
        const float Fuse{ Health->GetHitRadius() + FuseDistance };

        if (Distance <= Fuse) {
            Explode(Location);
            return;
        }

        // 걸음 주기: 내달리는 동안만 움직이고 멈칫하는 동안은 제자리에서 고개만 돌립니다.
        mGaitTime += DeltaTime;
        const float Cycle{ std::fmod(mGaitTime + mGaitOffset, DashSeconds + PauseSeconds) };
        const bool Dashing{ Cycle < DashSeconds };

        // 표적 방향에서 좌우로 흔든 방향으로 갑니다. 표적에 가까울수록 덜 흔들어 헛돌지 않게 합니다.
        const float Wiggle{ WiggleAngle * std::min(Distance / 3.0f, 1.0f) * std::sin((mGaitTime + mGaitOffset) * WiggleRate) };
        const float Heading{ std::atan2(Flat.y, Flat.x) + Wiggle };
        const FVector Forward{ std::cos(Heading), std::sin(Heading), 0.0f };

        FVector Next{ Location };
        if (Dashing) {
            const float Step{ TowerDefense::Balance::DroneSpeed * DashSpeedScale * DeltaTime };

            // 이번 걸음에 닿으면 표적 자리에서 터집니다.
            if (Distance <= Step + Fuse) {
                Explode(FVector{ TargetLocation.x, TargetLocation.y, Location.z });
                return;
            }

            Next = Next + Forward * Step;
        }

        // 길찾기 없이 기어가므로 바닥 높이는 표적 발밑 높이 쪽으로 천천히 맞춥니다. 걷는 동안 살짝 통통 튑니다.
        mGroundZ += std::clamp(TargetLocation.z - mGroundZ, -ClimbSpeed * DeltaTime, ClimbSpeed * DeltaTime);
        const float Bob{ Dashing ? BobHeight * std::fabs(std::sin(Cycle / DashSeconds * 3.14159265f * 2.0f)) : 0.0f };
        Next.z = mGroundZ + Bob;

        FTransform Transform{ GetActorTransform() };
        Transform.mLocation = Next;
        Transform.mRotation = FQuat{ FVector{ 0.0f, 0.0f, 1.0f }, Heading };
        SetActorTransform(Transform);
    }

    void ATDDrone::Explode(const FVector& Center) {
        mLaunched = false;
        mInfo.HitLocation = Center;
        TowerDefense::Combat::ApplyRadialDamage(this, Center, mSplashRadius, mHitTeam, mInfo);
        Destroy();
    }

}
