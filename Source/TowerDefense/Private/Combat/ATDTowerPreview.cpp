/**
 * @file ATDTowerPreview.cpp
 * @brief 타워 설치 미리보기 액터 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/ATDTowerPreview.h"
#include "Core/Math/FTransform.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/Component/USceneComponent.h"
#include "Engine/Component/UStaticMeshComponent.h"
#include "TowerDefense/Combat/ATDTower.h"

#include <array>
#include <cstddef>
#include <utility>

namespace {
    constexpr std::size_t GhostCount{ TowerDefense::ATDTower::PieceCount };
    constexpr std::array<const char*, GhostCount> GhostComponentNames{ "Ghost0", "Ghost1", "Ghost2", "Ghost3" };
    constexpr const char* ValidMaterialPath{ "Materials/PreviewValid.masset" };
    constexpr const char* BlockedMaterialPath{ "Materials/PreviewBlocked.masset" };
    // 미리보기는 지은 직후 모습인 1단계를 보여 줍니다.
    constexpr Int32 PreviewLevel{ 1 };
    constexpr float HiddenScale{ 0.001f };

    Engine::UStaticMeshComponent* FindGhost(const Engine::AActor& Actor, std::size_t Index) {
        const Core::FName Wanted{ GhostComponentNames[Index] };

        for (const auto& Component : Actor.GetComponents()) {
            if (Component->GetFName() == Wanted) {
                return CoreUObject::Cast<Engine::UStaticMeshComponent>(Component.get());
            }
        }

        return nullptr;
    }
}

namespace TowerDefense {

    ATDTowerPreview::ATDTowerPreview() = default;

    ATDTowerPreview::~ATDTowerPreview() = default;

    bool ATDTowerPreview::InitializeDefaultComponents() {
        if (!GetComponents().empty()) {
            return false;
        }

        auto Root{ CoreUObject::NewObject<Engine::USceneComponent>() };
        Root->SetName("PreviewRoot");
        if (!AddComponent(std::move(Root))) {
            return false;
        }

        for (std::size_t Index{}; Index < GhostCount; ++Index) {
            auto Ghost{ CoreUObject::NewObject<Engine::UStaticMeshComponent>() };
            Ghost->SetName(GhostComponentNames[Index]);
            Ghost->SetMaterialPath(ValidMaterialPath);
            Ghost->SetCollisionPreset(PhysicsRuntime::ECollisionPreset::NoCollision);
            Ghost->SetCollisionEnabled(false);
            Ghost->SetRaycastEnabled(false);
            Ghost->SetCastShadow(false);
            Ghost->SetCastFarShadow(false);
            Ghost->SetHiddenInGame(true);
            Ghost->SetTransform(FTransform{ FVector{}, FQuat{}, FVector{ HiddenScale, HiddenScale, HiddenScale } });

            if (!AddComponent(std::move(Ghost))) {
                return false;
            }
        }

        return true;
    }

    void ATDTowerPreview::ShowTower(const CoreUObject::UClass* TowerClass, const FVector& Feet, bool Blocked) {
        const bool ClassChanged{ TowerClass != mClass };
        const bool Moved{ (Feet - mFeet).LengthSquared() > 0.0001f };

        if (mVisible && !ClassChanged && !Moved && Blocked == mBlocked) {
            return;
        }

        if (ClassChanged && !ATDTower::FindClassLayout(TowerClass, PreviewLevel, mLayout)) {
            HideTower();
            mClass = nullptr;
            return;
        }

        const ATDTower::FLevelLayout& Layout{ mLayout };

        // 컴포넌트 Transform은 월드 기준입니다. 루트를 먼저 옮긴 뒤 칸마다 월드 위치로 다시 맞춥니다.
        SetActorLocation(Feet);

        for (std::size_t Index{}; Index < GhostCount; ++Index) {
            Engine::UStaticMeshComponent* Ghost{ FindGhost(*this, Index) };

            if (Ghost == nullptr) {
                continue;
            }

            const ATDTower::FPieceLayout& Slot{ Layout[Index] };
            const bool Used{ Slot.MeshPath != nullptr };

            if (Used && (ClassChanged || !mVisible)) {
                Ghost->SetMeshPath(Slot.MeshPath);
            }

            if (Blocked != mBlocked || !mVisible || ClassChanged) {
                Ghost->SetMaterialPath(Blocked ? BlockedMaterialPath : ValidMaterialPath);
            }

            // 안 쓰는 칸은 메시가 없으면 기본 정육면체라 발밑에 아주 작게 접어 둡니다.
            const float Scale{ Used ? Slot.Scale : HiddenScale };
            Ghost->SetTransform(FTransform{ Feet + FVector{ 0.0f, 0.0f, Used ? Slot.Height : 0.0f }, FQuat{FRotator{0, Slot.Yaw, 0}}, FVector{ Scale, Scale, Scale } });
            Ghost->SetHiddenInGame(!Used);
        }

        mClass = TowerClass;
        mFeet = Feet;
        mBlocked = Blocked;
        mVisible = true;
    }

    void ATDTowerPreview::HideTower() {
        if (!mVisible) {
            return;
        }

        for (std::size_t Index{}; Index < GhostCount; ++Index) {
            if (Engine::UStaticMeshComponent* Ghost{ FindGhost(*this, Index) }) {
                Ghost->SetHiddenInGame(true);
            }
        }

        mVisible = false;
    }

}
