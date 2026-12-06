/**
 * @file ATDPoolTower.cpp
 * @brief 장판탑 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/ATDPoolTower.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/Component/UParticleSystemComponent.h"
#include "Engine/UWorld.h"
#include "TowerDefense/Combat/ATDPoolField.h"
#include "TowerDefense/Combat/CombatLibrary.h"
#include "TowerDefense/Combat/UAttackComponent.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Economy/TowerDefenseBalance.h"
#include "TowerDefense/Input/UTDBuildingComponent.h"

#include <algorithm>
#include <array>

namespace {
    // 장판탑은 순대볶음 냄비 하나입니다. 단계가 오를수록 크기만 커집니다.
    constexpr const char* PotMesh{ "Meshes/tower/SundaeBokkeum_Pot/SundaeBokkeum_Pot.masset" };

    constexpr std::array<TowerDefense::ATDTower::FTowerPieces, 3> PoolLevelPieces{ {
        { PotMesh, nullptr, nullptr, nullptr },
        { PotMesh, nullptr, nullptr, nullptr },
        { PotMesh, nullptr, nullptr, nullptr },
    } };

    // 냄비 원본은 폭 0.3m, 높이 0.1m입니다. 단계별 배율입니다(최대 폭 2.4m).
    constexpr std::array<float, 3> PotScales{ 12.0f, 14.0f, 16.0f };
    static_assert(PotScales.size() == PoolLevelPieces.size(), "단계 수와 크기표 수가 같아야 합니다.");

    constexpr const char* AuraComponentName{ "PoolAura" };
    constexpr const char* AuraParticlePath{ "Particles/PS_PoolTowerAura.masset" };

    static_assert(PoolLevelPieces.size() == TowerDefense::Balance::PoolTowerLevels.size(), "단계 수와 조각표 수가 같아야 합니다.");

    TowerDefense::ETeam GetOpposingTeam(TowerDefense::ETeam Team) {
        switch (Team) {
        case TowerDefense::ETeam::Ally:
            return TowerDefense::ETeam::Enemy;
        case TowerDefense::ETeam::Enemy:
            return TowerDefense::ETeam::Ally;
        default:
            return TowerDefense::ETeam::Neutral;
        }
    }
}

namespace TowerDefense {

    ATDPoolTower::ATDPoolTower() = default;

    ATDPoolTower::~ATDPoolTower() = default;

    bool ATDPoolTower::InitializeDefaultComponents() {
        if (!ATDTower::InitializeDefaultComponents()) {
            return false;
        }

        // 맵에서 이름을 바꿨다면 직렬화 값이 이 기본값을 덮습니다.
        if (TowerDefense::UTDBuildingComponent * Building{ GetBuildingComponent() }) {
            Building->SetDisplayName("장판탑");
        }

        // 탑 밑동에서 보라 구슬이 떠오르는 효과입니다. 적이 탑 크기를 잴 때 이 파티클 경계도 들어가므로
        // 에셋에서 가로 퍼짐을 탑 폭 안으로 묶어 두었습니다.
        if (FindDefaultComponent(Engine::UParticleSystemComponent::StaticClass(), Core::FName{ AuraComponentName }) == nullptr) {
            auto Aura{ CoreUObject::NewObject<Engine::UParticleSystemComponent>() };
            Aura->SetName(AuraComponentName);
            Aura->SetTemplatePath(AuraParticlePath);
            Aura->SetCollisionPreset(PhysicsRuntime::ECollisionPreset::NoCollision);
            Aura->SetRaycastEnabled(false);
            AddComponent(std::move(Aura));
        }

        return true;
    }

    const TowerDefense::Balance::FTowerLevelStats* ATDPoolTower::FindLevelStats(Int32 Level) const {
        return TowerDefense::Balance::FindPoolTowerLevel(Level);
    }

    const char* ATDPoolTower::GetEnemyMeshPath() const {
        // 적 팀은 같은 크기로 만든 SF 메시를 씁니다. Tools/generate_scifi_towers.ps1로 만듭니다.
        return "Meshes/SciFi/SM_SciFi_Pool.masset";
    }

    const ATDTower::FTowerPieces* ATDPoolTower::FindLevelPieces(Int32 Level) const {
        if (Level < 1 || Level > static_cast<Int32>(PoolLevelPieces.size())) {
            return nullptr;
        }

        return &PoolLevelPieces[static_cast<std::size_t>(Level - 1)];
    }

    float ATDPoolTower::GetPieceScale(Int32 Level) const {
        const Int32 Index{ std::clamp(Level, 1, static_cast<Int32>(PotScales.size())) - 1 };
        return PotScales[static_cast<std::size_t>(Index)];
    }

    const char* ATDPoolTower::GetPowerLabel() const {
        return "장판 초당 피해";
    }

    void ATDPoolTower::Tick(float DeltaTime) {
        ATDTower::Tick(DeltaTime);

        // 부서졌거나 게임이 끝나면 TickTower가 불리지 않으므로 여기서 장판을 걷습니다.
        const TowerDefense::UHealthComponent* Health{ GetHealthComponent() };
        const TowerDefense::ATDGameMode* GameMode{ TowerDefense::ATDGameMode::Get(this) };

        if (Health == nullptr || Health->IsDead() || (GameMode != nullptr && GameMode->IsGameOver())) {
            if (auto* Field{ CoreUObject::Cast<TowerDefense::ATDPoolField>(mField.Get()) }) {
                Field->HideField();
            }
            mDamageTimer = 0.0f;
        }
    }

    void ATDPoolTower::EndPlay() {
        // 타워가 사라지면 장판 액터도 함께 지웁니다.
        if (Engine::AActor * Field{ mField.Get() }) {
            Field->Destroy();
        }
        mField = {};

        ATDTower::EndPlay();
    }

    void ATDPoolTower::TickTower(float DeltaTime) {
        const TowerDefense::UHealthComponent* Health{ GetHealthComponent() };
        const TowerDefense::UAttackComponent* Stats{ GetAttackComponent() };

        if (Health == nullptr || Stats == nullptr) {
            return;
        }

        // 장판은 탑 발밑을 중심으로 늘 깔려 있습니다. 강화로 반경(Range)이 바뀌면 크기도 따라갑니다.
        const float Radius{ Stats->GetRange() };
        ShowField(Radius);

        const TowerDefense::ETeam HitTeam{ GetOpposingTeam(Health->GetTeam()) };

        if (HitTeam == TowerDefense::ETeam::Neutral) {
            return;
        }

        // 쿨타임 없이 초당 피해를 짧은 간격(Cooldown)으로 나눠 계속 넣습니다.
        const float Interval{ std::max(Stats->GetCooldown(), 0.05f) };
        mDamageTimer += DeltaTime;

        if (mDamageTimer < Interval) {
            return;
        }

        const float Seconds{ mDamageTimer };
        mDamageTimer = 0.0f;

        // 피해로 대상이 죽거나 사라질 수 있으므로 먼저 약한 참조로 모아 둡니다.
        Core::TArray<CoreUObject::TObjectRef<Engine::AActor>> Targets{};

        for (Engine::AActor* Target : TowerDefense::Combat::FindTargets(this, GetActorLocation(), Radius, HitTeam)) {
            Targets.push_back(Target);
        }

        for (const CoreUObject::TObjectRef<Engine::AActor>& Ref : Targets) {
            Engine::AActor* Target{ Ref.Get() };
            const TowerDefense::UHealthComponent* TargetHealth{ TowerDefense::Combat::FindHealth(Target) };

            if (Target == nullptr || TargetHealth == nullptr || TargetHealth->IsDead()) {
                continue;
            }

            // 잃은 체력 비율만큼 피해가 오릅니다. 다 죽어 가는 적은 최대 PoolMissingHPBonus배입니다.
            const float MaxHP{ TargetHealth->GetMaxHP() };
            const float Missing{ MaxHP > 0.0f ? std::clamp(1.0f - TargetHealth->GetHP() / MaxHP, 0.0f, 1.0f) : 0.0f };
            const float Bonus{ 1.0f + (TowerDefense::Balance::PoolMissingHPBonus - 1.0f) * Missing };

            TowerDefense::FDamageInfo Info{};
            Info.Amount = Stats->GetDamage() * Seconds * Bonus;
            Info.Instigator = this;
            Info.HitLocation = Target->GetActorLocation();
            TowerDefense::Combat::ApplyDamage(Target, Info);
        }
    }

    void ATDPoolTower::ShowField(float Radius) {
        auto* Field{ CoreUObject::Cast<TowerDefense::ATDPoolField>(mField.Get()) };

        // 처음 깔 때 장판 액터를 만듭니다.
        if (Field == nullptr) {
            Engine::UWorld* World{ GetWorld() };
            Field = World != nullptr ? CoreUObject::Cast<TowerDefense::ATDPoolField>(World->SpawnActor(TowerDefense::ATDPoolField::StaticClass())) : nullptr;

            if (Field == nullptr) {
                return;
            }

            mField = Field;
        }

        Field->ShowField(GetActorLocation(), Radius);
    }

}
