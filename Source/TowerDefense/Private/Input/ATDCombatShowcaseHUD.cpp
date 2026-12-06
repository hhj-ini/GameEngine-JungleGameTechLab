#include "TowerDefense/Input/ATDCombatShowcaseHUD.h"
#include "TowerDefense/Units/ATDAllStarUnits.h"
#include "TowerDefense/Units/IMovementProvider.h"
#include "TowerDefense/Combat/CombatLibrary.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Input/UCommandableComponent.h"
#include "Core/Input.h"
#include "Core/Literals/UnitLiterals.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/ACameraActor.h"
#include "Engine/APlayerController.h"
#include "Engine/Component/UCameraComponent.h"
#include "Engine/Component/UCapsuleComponent.h"
#include "Engine/UI/FWidgetDrawList.h"
#include "Engine/ULevel.h"
#include "Engine/UWorld.h"
#include <algorithm>
#include <iterator>

namespace TowerDefense {
    namespace {
        struct FTake {
            const char* Source;
            const char* Title;
            const char* Action;
            const char* Target;
            float Distance;
            float DeathTime{4.5f};
        };
        constexpr FTake Takes[]{
            {"ShowSWAI","SW-AI랩 교육생","키보드 타격","EnemyDummy",1.0f},
            {"ShowGameLab","게임랩 교육생","키보드 타격","EnemyDummy",1.0f},
            {"ShowTechLab","게임테크랩 교육생","키보드 타격","EnemyDummy",1.0f},
            {"ShowCoach","신원미상의 코치","물음표와 느낌표로 적 기절","EnemyDummy",3.2f,6.f},
            {"ShowClaude","Claude Haiku 5.5","획 회전 · 발사","AllyDummy",3.2f},
            {"ShowGemini","Gemini 3.5 Flash-Lite","별 결정 2연사","AllyDummy",3.2f},
            {"ShowGPT","GPT-6 Luna","답변 입력 후 말풍선 발사","AllyDummy",3.8f},
            {"ShowDino","크롬 공룡","돌진 예고 · 직선 돌진","AllyDummy",3.5f},
        };
        constexpr int TakeCount = static_cast<int>(std::size(Takes));
        // 두 배우를 사거리 안의 마크에 고정한다. 공격 상태·노티파이·착탄은 전장 유닛이 처리한다.
        class FStageMarks final : public IMovementProvider {
            bool RequestMove(ATDUnit&, const FVector&) override { return true; }
            Engine::EPathFollowingStatus Advance(ATDUnit&, float) override { return Engine::EPathFollowingStatus::Arrived; }
            void Stop(ATDUnit&) override {}
        };
        FStageMarks StageMarks;
    }

    bool ATDCombatShowcaseHUD::InitializeDefaultComponents() {
        return Engine::AGameHUD::InitializeDefaultComponents();
    }

    void ATDCombatShowcaseHUD::BeginPlay() {
        Engine::AGameHUD::BeginPlay();
        InitializeUnitSounds();
    }

    ATDUnit* ATDCombatShowcaseHUD::SpawnPerformer(const char* name, float x, float yaw) {
        auto* world = GetWorld();
        auto* source = CoreUObject::Cast<ATDUnit>(world->FindActor(name));
        if (!source) return nullptr;
        auto* unit = CoreUObject::Cast<ATDUnit>(world->SpawnActorDeferred(source->GetClass()));
        if (!unit) return nullptr;
        unit->SetActorTransform({{x, 0, .91f}, FRotator{0,yaw,0}.Quaternion(), {1,1,1}});
        // 전시 순서에서 고른 교육생 외형을 그대로 복사한다.
        unit->ATDUnit::CopySpawnSettingsFrom(*source);
        unit->SetMovementProvider(&StageMarks);
        unit->FinishSpawning();
        unit->GetCapsuleComponent()->SetHiddenInGame(true);
        return unit;
    }

    void ATDCombatShowcaseHUD::StartTake() {
        using namespace Core::Literals;
        auto* world = GetWorld();
        Core::TArray<Engine::AActor*> shots;
        for (const auto& actor : world->GetPersistentLevel()->GetActors()) {
            if (CoreUObject::Cast<ATDProjectile>(actor.get()) || CoreUObject::Cast<ATDCoachQuestion>(actor.get()))
                shots.push_back(actor.get());
        }
        for (auto* shot : shots) shot->Destroy();
        if (auto* unit = mPerformer.Get()) unit->Destroy();
        if (auto* unit = mTarget.Get()) unit->Destroy();
        mTarget.Reset();
        const auto& take = Takes[mIndex];
        mPerformer = SpawnPerformer(take.Source, -take.Distance*.5f, 0);
        if (take.Target) mTarget = SpawnPerformer(take.Target, take.Distance*.5f, 180);
        if (auto* coach = CoreUObject::Cast<ATDCoach>(mPerformer.Get())) {
            for (const auto& part : coach->GetComponents()) {
                if (auto* cmd = CoreUObject::Cast<UCommandableComponent>(part.get())) {
                    cmd->SetSelected(true);
                    break;
                }
            }
        }
        if (auto* pc = world->GetFirstPlayerController()) {
            if (auto* camera = CoreUObject::Cast<Engine::ACameraActor>(world->FindActor("Showcase Camera"))) {
                camera->GetCameraComponent()->SetFieldOfView(take.Distance <= 1.0f ? 29_deg : 36_deg);
                pc->SetViewTarget(camera);
            }
            pc->SetShowMouseCursor(true);
        }
        mTime = 0;
        mRestart = false;
    }

    void ATDCombatShowcaseHUD::Tick(float dt) {
        Engine::AGameHUD::Tick(dt);
        if (mRestart) StartTake();
        const float before = mTime;
        mTime += dt;
        auto* subject = mPerformer.Get();
        auto* target = mTarget.Get();
        if (subject && target) {
            if (before < .6f && mTime >= .6f && subject->GetState() == EUnitState::Idle)
                subject->HandleCommand({ECommandType::Attack, {}, target});
            if (before < 4.75f && mTime >= 4.75f) {
                if (auto* coach = CoreUObject::Cast<ATDCoach>(subject)) coach->TryAsk(target);
            }
            const float deathTime = Takes[mIndex].DeathTime;
            if (before < deathTime && mTime >= deathTime) {
                if (auto* health = Combat::FindHealth(subject)) {
                    FDamageInfo hit{};
                    hit.Amount = health->GetMaxHP() + 1;
                    hit.Instigator = target;
                    health->ReceiveDamage(hit);
                }
            }
        }
        if (mTime >= (Takes[mIndex].Target ? 7.2f : 4.0f)) {
            if (mAutoAdvance) mIndex = (mIndex + 1) % TakeCount;
            mRestart = true;
        }
    }

    bool ATDCombatShowcaseHUD::HandleMenuKeys(const Core::FInput& input) {
        using K = Core::EKey;
        if (input.WasPressed(K::Space)) {
            mAutoAdvance = !mAutoAdvance;
            return true;
        }
        if (input.WasPressed(K::Left)) mIndex = (mIndex + TakeCount - 1) % TakeCount;
        else if (input.WasPressed(K::Right)) mIndex = (mIndex + 1) % TakeCount;
        else if (!input.WasPressed(K::R)) return false;
        mRestart = true;
        return true;
    }

    void ATDCombatShowcaseHUD::CollectHUDDrawCommands(Engine::FWidgetDrawList& list, const FVector2& size, const Engine::FSceneView* view) const {
        using H = Engine::EWidgetHorizontalAlignment;
        using V = Engine::EWidgetVerticalAlignment;
        if (view) DrawCombatantHUD(list, *view);
        const auto& take = Takes[mIndex];
        const float s = std::min(size.x/960.f, size.y/540.f);
        list.AddSolidRect({16*s,16*s,315*s,64*s},{.045f,.065f,.085f,.90f},0);
        list.AddText({29*s,19*s,295*s,33*s},take.Title,23*s,{1,1,1,1},H::Left,V::Center,1);
        list.AddText({30*s,50*s,290*s,22*s},take.Target && mTime>=take.DeathTime ? "사망 · 래그돌" : take.Action,15*s,{.65f,.86f,.90f,1},H::Left,V::Center,1);
        list.AddSolidRect({0,size.y-34*s,size.x,34*s},{.045f,.065f,.085f,.90f},0);
        const char* keys = mAutoAdvance ? "자동 순회     좌우 방향키  캐릭터 선택     R  다시 보기     Space  현재 캐릭터 반복"
                                        : "현재 캐릭터 반복     좌우 방향키  캐릭터 선택     R  다시 보기     Space  자동 순회";
        list.AddText({0,size.y-34*s,size.x,34*s},keys,15*s,{1,1,1,1},H::Center,V::Center,1);
    }
}
