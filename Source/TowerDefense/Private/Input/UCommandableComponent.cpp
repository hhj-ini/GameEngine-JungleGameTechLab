/**
 * @file UCommandableComponent.cpp
 * @brief 유닛의 명령 수신, 선택 상태와 발밑 링 표시를 처리합니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Input/UCommandableComponent.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/AActor.h"
#include "Engine/Component/UStaticMeshComponent.h"
#include "TowerDefense/Combat/CombatLibrary.h"
#include "TowerDefense/Combat/UHealthComponent.h"

namespace TowerDefense {

    TowerDefense::UCommandableComponent::UCommandableComponent() = default;

    TowerDefense::UCommandableComponent::~UCommandableComponent() = default;

    void UCommandableComponent::EndPlay() {
        SetSelected(false);
        Engine::UActorComponent::EndPlay();
    }

    void TowerDefense::UCommandableComponent::IssueCommand(const TowerDefense::FUnitCommand& Command) {
        mOnCommand.Broadcast(Command);
    }

    bool TowerDefense::UCommandableComponent::IsSelected() const {
        return mSelected;
    }

    bool TowerDefense::UCommandableComponent::TrySetSelected(bool Selected) {
        if (Selected) {
            const auto* Health{TowerDefense::Combat::FindHealth(GetOwner())};
            if (Health == nullptr || Health->GetTeam() != TowerDefense::ETeam::Ally || Health->IsDead()) {
                return false;
            }
        }

        SetSelected(Selected);
        return true;
    }

    void TowerDefense::UCommandableComponent::SetSelected(bool Selected) {
        if (mSelected == Selected) {
            return;
        }

        mSelected = Selected;
        auto* Ring{mSelectionRing.Get()};
        if (Selected && Ring == nullptr) {
            Ring = CreateSelectionRing();
            mSelectionRing = CoreUObject::MakeObjectRef(Ring);
        }

        if (Ring != nullptr) {
            Ring->SetHiddenInGame(!Selected);
        }

        mOnSelectionChanged.Broadcast(mSelected);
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
        Mesh->SetMeshPath("Meshes/SelectionRing.masset");
        Mesh->SetMaterialPath("Materials/SelectionGreen.masset");

        // 원본 메시의 바깥 반경은 1.18m입니다.
        const float Scale{mSelectRadius / 1.18f};
        FTransform Pose{};
        Pose.mLocation = Owner->GetActorLocation();
        Pose.mScale = {Scale, Scale, 1.0f};
        Mesh->SetTransform(Pose);

        auto* Ring{Mesh.get()};
        return Owner->AddComponent(std::move(Mesh)) ? Ring : nullptr;
    }

    float TowerDefense::UCommandableComponent::GetSelectRadius() const {
        return mSelectRadius;
    }

    TowerDefense::UCommandableComponent::FCommandDelegate& TowerDefense::UCommandableComponent::GetOnCommand() {
        return mOnCommand;
    }

    TowerDefense::UCommandableComponent::FSelectionDelegate& TowerDefense::UCommandableComponent::GetOnSelectionChanged() {
        return mOnSelectionChanged;
    }

}
