/**
 * @file UCommandableComponent.cpp
 * @brief 유닛의 명령 수신, 선택 상태와 발밑 링 표시를 처리합니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Input/UCommandableComponent.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/AActor.h"
#include "Engine/Component/UCapsuleComponent.h"
#include "TowerDefense/Units/ATDAllStarUnits.h"
#include "Engine/Component/UStaticMeshComponent.h"
#include "Engine/UWorld.h"
#include "TowerDefense/Combat/CombatLibrary.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Input/ATDPlayerController.h"
#include "TowerDefense/Input/ATDBattlefieldHUD.h"

namespace TowerDefense {

    TowerDefense::UCommandableComponent::UCommandableComponent() = default;

    TowerDefense::UCommandableComponent::~UCommandableComponent() = default;

    void UCommandableComponent::EndPlay() {
        SetSelectionPreview(false);
        SetSelected(false);
        Engine::UActorComponent::EndPlay();
    }

    void TowerDefense::UCommandableComponent::IssueCommand(const TowerDefense::FUnitCommand& Command) {
        mOnCommand.Broadcast(Command);
    }

    bool TowerDefense::UCommandableComponent::IsSelected() const {
        return mSelected;
    }

    bool UCommandableComponent::IsLivingAlly() const {
        const auto* Health{TowerDefense::Combat::FindHealth(GetOwner())};
        return Health != nullptr && GetOwner()->IsVisible() && Health->GetTeam() == TowerDefense::ETeam::Ally && !Health->IsDead();
    }

    bool TowerDefense::UCommandableComponent::TrySetSelected(bool Selected) {
        if (Selected && !IsLivingAlly()) {
            return false;
        }

        SetSelected(Selected);
        return true;
    }

    bool UCommandableComponent::CanIssueOrder() {
        auto* World{GetWorld()};
        const auto* Mode{ATDGameMode::Get(GetOwner())};
        if (World == nullptr || !IsSelected() || (Mode != nullptr && Mode->IsGameOver())) {
            return false;
        }

        if (!IsLivingAlly()) {
            SetSelected(false);
            return false;
        }
        if (const auto* Unit{CoreUObject::Cast<ATDUnit>(GetOwner())}; Unit && Unit->IsQuestionStunned()) return false;

        const auto* Controller{CoreUObject::Cast<ATDPlayerController>(World->GetFirstPlayerController())};
        return Controller != nullptr && Controller->GetInputState() == EInputState::Default;
    }

    bool UCommandableComponent::TryPlaySelectionVoice(bool requested) {
        if (!requested || !mSelectionVoice || !IsSelected() || !IsLivingAlly()) return false;
        auto* hud = CoreUObject::Cast<ATDBattlefieldHUD>(GetWorld()->GetHUD());
        if (!hud) return false;
        hud->PlaySelectionVoice(mSelectionVoice);
        return true;
    }

    bool UCommandableComponent::TryIssueMove(const FVector& Destination) {
        if (!Destination.IsFinite() || !CanIssueOrder()) {
            return false;
        }

        mMoveDestination = Destination;
        IssueCommand({ECommandType::Move, Destination, {}});
        // 동기 브로드캐스트 도중 첫 경로 요청이 실패하면 HandleCommand가 Idle로 돌아간다.
        const auto* Unit{CoreUObject::Cast<ATDUnit>(GetOwner())};
        return !Unit || Unit->GetState() == EUnitState::Move;
    }

    bool UCommandableComponent::TryIssueAttackMove(const FVector& Destination) {
        if (!Destination.IsFinite() || !CanIssueOrder()) {
            return false;
        }

        IssueCommand({ECommandType::AttackMove, Destination, {}});
        const auto* Unit{CoreUObject::Cast<ATDUnit>(GetOwner())};
        return !Unit || Unit->GetState() == EUnitState::Move;
    }

    bool UCommandableComponent::TryIssueStop(bool Requested) {
        if (!Requested || !CanIssueOrder()) {
            return false;
        }

        IssueCommand({ECommandType::Stop, {}, {}});
        return true;
    }

    float UCommandableComponent::GetQuestionCooldown() const {
        const auto* Coach{CoreUObject::Cast<ATDCoach>(GetOwner())};
        return Coach ? Coach->GetQuestionCooldown() : 0.f;
    }

    bool UCommandableComponent::IsCoach() const {
        return CoreUObject::Cast<ATDCoach>(GetOwner()) != nullptr;
    }

    bool UCommandableComponent::PreviewQuestion(const CoreUObject::TObjectRef<Engine::AActor>& Target) {
        const auto* Coach{CoreUObject::Cast<ATDCoach>(GetOwner())};
        return Coach && Coach->CanAsk(CoreUObject::Cast<ATDUnit>(Target.Get()));
    }

    bool UCommandableComponent::TryIssueQuestion(const CoreUObject::TObjectRef<Engine::AActor>& Target) {
        auto* Coach{CoreUObject::Cast<ATDCoach>(GetOwner())};
        return Coach && CanIssueOrder() && Coach->TryAsk(CoreUObject::Cast<ATDUnit>(Target.Get()));
    }

    bool UCommandableComponent::TryIssueAttack(const CoreUObject::TObjectRef<Engine::AActor>& Target) {
        const auto* Actor{Target.Get()};
        if (Actor == nullptr || Actor->IsPendingDestroy() || Actor->GetWorld() != GetWorld() || !CanIssueOrder()) {
            return false;
        }

        const auto* Health{Combat::FindHealth(Actor)};
        if (Health == nullptr || !Health->IsLivingEnemy()) {
            return false;
        }

        IssueCommand({ECommandType::Attack, {}, Target});
        const auto* Unit{CoreUObject::Cast<ATDUnit>(GetOwner())};
        return !Unit || Unit->GetState() == EUnitState::Chase;
    }

    void TowerDefense::UCommandableComponent::SetSelected(bool Selected) {
        if (mSelected == Selected) {
            return;
        }

        mSelected = Selected;
        UpdateSelectionRing();
        mOnSelectionChanged.Broadcast(mSelected);
    }

    bool UCommandableComponent::SetSelectionPreview(bool Preview) {
        Preview = Preview && IsLivingAlly();
        if (mSelectionPreview != Preview) {
            mSelectionPreview = Preview;
            UpdateSelectionRing();
        }
        return true;
    }

    void UCommandableComponent::UpdateSelectionRing() {
        const bool Visible{mSelected || mSelectionPreview};
        auto* Ring{mSelectionRing.Get()};
        if (Visible && Ring == nullptr) {
            Ring = CreateSelectionRing();
            mSelectionRing = CoreUObject::MakeObjectRef(Ring);
        }

        if (Ring != nullptr) {
            if (Visible) {
                Ring->SetMeshPath(mSelected ? "Meshes/SelectionRing.masset" : "Meshes/SelectionPreviewRing.masset");
            }
            Ring->SetHiddenInGame(!Visible);
        }
    }

    Engine::UStaticMeshComponent* UCommandableComponent::CreateSelectionRing() {
        auto* Owner{GetOwner()};
        if (Owner == nullptr || Owner->GetRootComponent() == nullptr) {
            return nullptr;
        }

        auto Mesh{CoreUObject::NewObject<Engine::UStaticMeshComponent>()};
        Mesh->SetName("Selection Ring");
        Mesh->SetCollisionEnabled(false);
        Mesh->SetRaycastEnabled(false);
        Mesh->SetCastShadow(false);
        Mesh->SetMaterialPath("Materials/SelectionGreen.masset");

        // 원본 메시의 바깥 반경은 1.18m입니다.
        const float Scale{mSelectRadius / 1.18f};
        FTransform Pose{};
        Pose.mLocation = Owner->GetActorLocation();
        if (const auto* Capsule{CoreUObject::Cast<Engine::UCapsuleComponent>(Owner->GetRootComponent())}) {
            Pose.mLocation.z -= Capsule->GetScaledCapsuleHalfHeight().GetBase();
        }
        Pose.mScale = {Scale, Scale, 1.0f};
        Mesh->SetTransform(Pose);

        auto* Ring{Mesh.get()};
        return Owner->AddComponent(std::move(Mesh)) ? Ring : nullptr;
    }

    float TowerDefense::UCommandableComponent::GetSelectRadius() const {
        return mSelectRadius;
    }

    const Core::FString& UCommandableComponent::GetUnitName() const {
        return mUnitName;
    }

    const Core::FString& UCommandableComponent::GetHudIconPath() const {
        return mHudIconPath;
    }

    TowerDefense::UCommandableComponent::FCommandDelegate& TowerDefense::UCommandableComponent::GetOnCommand() {
        return mOnCommand;
    }

    TowerDefense::UCommandableComponent::FSelectionDelegate& TowerDefense::UCommandableComponent::GetOnSelectionChanged() {
        return mOnSelectionChanged;
    }

}
