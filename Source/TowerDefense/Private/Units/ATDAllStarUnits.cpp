#include "TowerDefense/Units/ATDAllStarUnits.h"
#include "TowerDefense/Combat/UAttackComponent.h"
#include "TowerDefense/Input/ATDBattlefieldHUD.h"
#include "TowerDefense/Input/UCommandableComponent.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Core/Math/FRandomStream.h"
#include "Engine/Component/UParticleSystemComponent.h"
#include "Engine/Component/USkeletalMeshComponent.h"
#include "Engine/UWorld.h"

namespace TowerDefense {
    namespace {
        struct FTraineeLab {
            const char* Mesh;
            const char* CardName;
            const char* Portrait;
        };
        constexpr FTraineeLab TraineeLabs[]{
            {"Maps/AllStarShowcase/Rigged/SWAI/SWAI", "SW-AI랩 교육생", "UI/Portraits/SWAI.png"},
            {"Maps/AllStarShowcase/Rigged/GameLab/GameLab", "게임랩 교육생", "UI/Portraits/GameLab.png"},
            {"Maps/AllStarShowcase/Rigged/TechLab/TechLab", "테크랩 교육생", "UI/Portraits/TechLab.png"}
        };
        Engine::UParticleSystemComponent* AddEffect(Engine::AActor& unit, const char* name, const char* path) {
            auto part = CoreUObject::NewObject<Engine::UParticleSystemComponent>();
            auto* effect = part.get();
            effect->SetName(name);
            effect->SetAutoActivate(false);
            effect->SetRaycastEnabled(false);
            if (!unit.AddComponent(std::move(part))) return nullptr;
            effect->SetTemplatePath(path);
            return effect;
        }

        // 화면 밖 유닛의 타격음은 생략된다. 종류별 규칙은 ETDSoundKind에 있다.
        void PlayBattleCue(ATDUnit& unit, const wchar_t* clip, ETDSoundKind kind = ETDSoundKind::Combat) {
            if (auto* hud = CoreUObject::Cast<ATDBattlefieldHUD>(unit.GetWorld()->GetHUD())) {
                hud->PlayUnitSound(clip, unit.GetActorLocation(), kind);
            }
        }
    }

    void ATDTrainee::CopySpawnSettingsFrom(const ATDUnit& unitTemplate) {
        ATDUnit::CopySpawnSettingsFrom(unitTemplate);
        FRandomStream random;
        random.GenerateNewSeed();
        const int roll = random.RandRange(1, 100);
        const Core::FString prefix = TraineeLabs[roll <= 60 ? 0 : roll <= 90 ? 1 : 2].Mesh;
        GetMesh()->SetMeshPath(prefix + ".masset");
        GetMesh()->SetSkeletonPath(prefix + "_Skeleton.masset");
    }

    void ATDTrainee::BeginPlay() {
        ATDUnit::BeginPlay();
        if (IsSpawnTemplate()) return;
        // 선배치 유닛과 생산 유닛 모두 확정된 메시에서 카드 정보를 가져온다.
        for (const auto& lab : TraineeLabs) {
            if (GetMesh()->GetMeshPath() != Core::FString(lab.Mesh) + ".masset") continue;
            for (const auto& part : GetComponents()) {
                if (auto* command = CoreUObject::Cast<UCommandableComponent>(part.get())) {
                    command->SetCardName(lab.CardName);
                    command->SetHudIconPath(lab.Portrait);
                    break;
                }
            }
            break;
        }
        mKeycaps = AddEffect(*this, "Keycaps", "Particles/KeyboardHit.masset");
        if (auto* attack = GetAttackComponent()) {
            attack->GetOnAttackFired().AddDynamic(this, &ATDTrainee::OnKeyboardHit);
        }
    }

    void ATDTrainee::OnKeyboardHit(Engine::AActor* target) {
        PlayBattleCue(*this, L"Trainee_KeyHit");
        PlayBattleCue(*this, L"Trainee_KeycapRattle");
        if (auto* effect = mKeycaps.Get()) {
            FTransform hit;
            const FVector towardTrainee = (GetActorLocation() - target->GetActorLocation()).Normalized();
            hit.mLocation = target->GetActorLocation() + towardTrainee * 0.48f + FVector{0, 0, 0.15f};
            effect->SetTransform(hit);
            effect->ActivateSystem(true);
        }
    }
}
