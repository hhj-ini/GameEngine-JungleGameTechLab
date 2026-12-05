/**
 * @file ATDPlayerController.cpp
 * @brief 전장 Lua 입력이 조회하는 명령 상태와 타워 설치 요청을 관리합니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Input/ATDPlayerController.h"
#include "CoreUObject/Reflection/FReflectionRegistry.h"
#include "CoreUObject/Reflection/UClass.h"
#include "TowerDefense/Economy/ATDGameMode.h"

namespace TowerDefense {

    TowerDefense::ATDPlayerController::ATDPlayerController() {
        SetInputMode(Engine::EPlayerInputMode::GameAndUI);
        SetShowMouseCursor(true);
        SetUseMouseLook(false);
        ApplyTowerKind();

        for (const Balance::FTowerKind& Kind : Balance::BuildableTowers) {
            if (Core::FString{Kind.ClassName} == "ATDHealingTower") {
                mHealTowerName = Kind.DisplayName;
                mHealTowerCost = Kind.Cost;
            } else if (Core::FString{Kind.ClassName} == "ATDDroneTower") {
                mDroneTowerName = Kind.DisplayName;
                mDroneTowerCost = Kind.Cost;
            } else if (Core::FString{Kind.ClassName} == "ATDLaserTower") {
                mLaserTowerName = Kind.DisplayName;
                mLaserTowerCost = Kind.Cost;
            } else if (Core::FString{Kind.ClassName} == "ATDPoolTower") {
                mPoolTowerName = Kind.DisplayName;
                mPoolTowerCost = Kind.Cost;
            }
        }
    }

    void ATDPlayerController::ApplyTowerKind() {
        const Balance::FTowerKind* Kind{Balance::FindBuildableTower(mTowerIndex)};
        if (Kind == nullptr) {
            return;
        }
        mTowerName = Kind->DisplayName;
        mTowerClassName = Kind->ClassName;
        mTowerCost = Kind->Cost;
        mTowerPreviewRange = Kind->PreviewRange;
    }

    bool ATDPlayerController::SelectTower(const Core::FString& ClassName) {
        Int32 Found{-1};
        for (Int32 Index{}; Index < Balance::BuildableTowerCount; ++Index) {
            if (ClassName == Balance::BuildableTowers[static_cast<size_t>(Index)].ClassName) {
                Found = Index;
                break;
            }
        }
        if (Found < 0) {
            return false;
        }
        mTowerIndex = Found;
        ApplyTowerKind();

        // 설치 중이면 같은 미리보기에서 종류만 바꿉니다. 골드 부족은 다음 미리보기 검사가 알려 줍니다.
        if (IsPlacementActive()) {
            const auto* Class{CoreUObject::FReflectionRegistry::FindClass(mTowerClassName)};
            mPlacingTowerClass = Class != nullptr && Class->IsChildOf(Engine::AActor::StaticClass()) ? Class : nullptr;
            mPlacingCost = mTowerCost;
            mPlacementReason.clear();
        }
        return true;
    }

    TowerDefense::ATDPlayerController::~ATDPlayerController() = default;

    bool ATDPlayerController::SetAttackTargeting(bool Active) {
        if (Active) {
            const auto* Mode{ATDGameMode::Get(this)};
            if (mInputState != EInputState::Default || (Mode != nullptr && Mode->IsGameOver())) {
                return false;
            }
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
        mPlacedTower = {};
        mInputState = TowerDefense::EInputState::Placing;
        mAttackTargeting = false;
        mPlacingTowerClass = TowerClass;
        mPlacingCost = Cost;
    }

    bool ATDPlayerController::IsPlacementActive() const {
        return mInputState == EInputState::Placing;
    }

    bool ATDPlayerController::SetPlacementActive(bool Active) {
        if (!Active) {
            CancelPlacing();
            return true;
        }
        const auto* Mode{ATDGameMode::Get(this)};
        if (Mode == nullptr || Mode->IsGameOver() || (mTowerCost >= 0 && Mode->GetGold() < mTowerCost)) {
            // 설치에 못 들어갔으면 고른 종류도 기본으로 돌려, 경비탑 버튼 표시가 엇갈리지 않게 합니다.
            if (!IsPlacementActive()) {
                mTowerIndex = 0;
                ApplyTowerKind();
            }
            return false;
        }
        const auto* Class{CoreUObject::FReflectionRegistry::FindClass(mTowerClassName)};
        BeginPlacing(Class != nullptr && Class->IsChildOf(Engine::AActor::StaticClass()) ? Class : nullptr, mTowerCost);
        return true;
    }

    bool ATDPlayerController::UpdatePlacement(const FVector4& Cell) {
        auto* Mode{ATDGameMode::Get(this)};
        if (!IsPlacementActive() || Mode == nullptr || Mode->IsGameOver() || !Cell.IsFinite()) {
            return false;
        }

        const FVector Center{Cell.x, Cell.y, Cell.z};
        if (!Mode->CanPlaceTower(mPlacingTowerClass, mPlacingCost, Center, mPlacementReason)) {
            return false;
        }
        if (Cell.w == 0.0f) {
            return true;
        }
        auto* Tower{Mode->TryPlaceTower(mPlacingTowerClass, mPlacingCost, Center)};
        if (Tower == nullptr) {
            mPlacementReason = "설치 거절";
            return false;
        }
        mPlacedTower = CoreUObject::MakeObjectRef(Tower);
        CancelPlacing();
        return true;
    }

    void TowerDefense::ATDPlayerController::CancelPlacing() {
        mInputState = TowerDefense::EInputState::Default;
        mPlacingTowerClass = nullptr;
        mPlacingCost = -1;
        mPlacementReason.clear();
        // 다음 건설은 버튼이 다시 종류를 고릅니다. 그 전까지 TowerName·TowerCost는 기본(경비탑)을 가리킵니다.
        mTowerIndex = 0;
        ApplyTowerKind();
    }

}
