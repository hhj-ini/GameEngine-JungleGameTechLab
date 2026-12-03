/**
 * @file ATDPlayerController.cpp
 * @brief 플레이어 컨트롤러의 스텁 구현입니다. 설치 상태 전환만 채웠고 클릭 판별은 A가 채웁니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Input/ATDPlayerController.h"

namespace TowerDefense {

    TowerDefense::ATDPlayerController::ATDPlayerController() {
        SetInputMode(Engine::EPlayerInputMode::GameAndUI);
        SetShowMouseCursor(true);
        SetUseMouseLook(false);
    }

    TowerDefense::ATDPlayerController::~ATDPlayerController() = default;

    void TowerDefense::ATDPlayerController::Input(const Core::FInput& Input, float DeltaTime) {
        Engine::APlayerController::Input(Input, DeltaTime);
        // TODO(A): 헤더의 클릭 판별 순서대로 HUD → Placing → Raycast 판별 → UCommandableComponent::IssueCommand
    }

    bool ATDPlayerController::SetAttackTargeting(bool Active) {
        if (Active && mInputState != EInputState::Default) {
            return false;
        }
        mAttackTargeting = Active;
        return true;
    }

    bool ATDPlayerController::CancelPendingInput() {
        if (mInputState == EInputState::Placing) {
            CancelPlacing();
            return true;
        }
        if (mAttackTargeting) {
            mAttackTargeting = false;
            return true;
        }
        return false;
    }

    TowerDefense::EInputState TowerDefense::ATDPlayerController::GetInputState() const {
        return mInputState;
    }

    void TowerDefense::ATDPlayerController::BeginPlacing(const CoreUObject::UClass* TowerClass, Int32 Cost) {
        mInputState = TowerDefense::EInputState::Placing;
        mAttackTargeting = false;
        mPlacingTowerClass = TowerClass;
        mPlacingCost = Cost;
    }

    void TowerDefense::ATDPlayerController::CancelPlacing() {
        mInputState = TowerDefense::EInputState::Default;
        mPlacingTowerClass = nullptr;
        mPlacingCost = 0;
    }

}
