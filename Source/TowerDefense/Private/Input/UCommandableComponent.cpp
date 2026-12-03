/**
 * @file UCommandableComponent.cpp
 * @brief 명령 수신 컴포넌트의 구현입니다. 이벤트를 넘겨 주는 통로라서 스텁 단계에서 완성입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Input/UCommandableComponent.h"
#include "TowerDefense/Combat/CombatLibrary.h"
#include "TowerDefense/Combat/UHealthComponent.h"

namespace TowerDefense {

    TowerDefense::UCommandableComponent::UCommandableComponent() = default;

    TowerDefense::UCommandableComponent::~UCommandableComponent() = default;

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
        mOnSelectionChanged.Broadcast(mSelected);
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
