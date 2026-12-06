/**
 * @file ATDPlayerController.cpp
 * @brief 전장 Lua 입력이 조회하는 명령 상태와 타워 설치 요청을 관리합니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Input/ATDPlayerController.h"
#include "CoreUObject/Reflection/FReflectionRegistry.h"
#include "CoreUObject/Reflection/UClass.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Economy/ATDBase.h"
#include "TowerDefense/Economy/TowerDefenseTech.h"
#include "TowerDefense/Combat/ATDTowerPreview.h"
#include "TowerDefense/Economy/UProductionComponent.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Core/Math/FRay.h"
#include "Engine/Landscape/ULandscapeComponent.h"
#include "Engine/Component/UPrimitiveComponent.h"
#include "Engine/Component/UCapsuleComponent.h"
#include "Engine/ACharacter.h"
#include "Engine/FWorldHit.h"
#include "Engine/MeshPicking.h"
#include "Engine/Navigation/UNavigationSystem.h"
#include "Engine/ULevel.h"
#include "Engine/UWorld.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace TowerDefense {

    static ATDBase* ProductionBase(const ATDPlayerController* Controller) {
        const auto* Mode{ATDGameMode::Get(Controller)};
        const auto* Health{Mode ? Mode->GetBase(ETeam::Ally) : nullptr};
        return Health && !Health->IsDead() ? CoreUObject::Cast<ATDBase>(Health->GetOwner()) : nullptr;
    }

    bool ATDPlayerController::BindPlacementGround(const CoreUObject::TObjectRef<Engine::AActor>& Ground) {
        mPlacementGround = Ground;
        mPlacementTiles.clear();
        if (!Ground.Get() || !GetWorld() || !GetWorld()->GetPersistentLevel()) {
            return false;
        }
        for (const auto& Actor : GetWorld()->GetPersistentLevel()->GetActors()) {
            for (const auto& Component : Actor->GetComponents()) {
                if (auto* Tile{CoreUObject::Cast<Engine::ULandscapeComponent>(Component.get())}) {
                    mPlacementTiles.push_back(CoreUObject::MakeObjectRef(Tile));
                }
            }
        }
        return true;
    }

    bool ATDPlayerController::ProbeGround(float X, float Y, float& Height) const {
        auto* Ground{mPlacementGround.Get()};
        if (!Ground) {
            return false;
        }
        const FRay Ray{{X, Y, Ground->GetActorLocation().z + 512.0f}, {0, 0, -1}};
        float Distance{std::numeric_limits<float>::max()};
        bool Hit{};
        if (mPlacementTiles.empty()) {
            Engine::FWorldHit Result{};
            Hit = Engine::RaycastActor(*Ground, Ray, Distance, Result);
        } else {
            for (const auto& Ref : mPlacementTiles) {
                const auto* Tile{Ref.Get()};
                if (Tile && Tile->GetWorldBounds().Intersects(Ray, Distance) && Tile->Raycast(Ray, Distance)) {
                    Hit = true;
                }
            }
        }
        if (Hit) {
            Height = Ray.mOrigin.z - Distance;
        }
        return Hit;
    }

    bool ATDPlayerController::ResolveDeployment(const FVector& Anchor, Int32 Footprint, bool Tower, FVector& Center, Core::FString& Reason) const {
        Reason = "OUTSIDE";
        const auto* Mode{ATDGameMode::Get(this)};
        if (!Mode || !Anchor.IsFinite() || mGridCellSize <= 0 || Footprint < 1) {
            return false;
        }
        const float Size{mGridCellSize};
        const float X{mGridOriginX + std::floor((Anchor.x - mGridOriginX) / Size) * Size};
        const float Y{mGridOriginY + std::floor((Anchor.y - mGridOriginY) / Size) * Size};
        const float Width{Size * Footprint};
        if (X < mDeploymentZone.x || Y < mDeploymentZone.y || X + Width > mDeploymentZone.z || Y + Width > mDeploymentZone.w) {
            return false;
        }
        Reason = "BLOCKED";
        if (Tower && X < mProtectedLane.z && Y < mProtectedLane.w && X + Width > mProtectedLane.x && Y + Width > mProtectedLane.y) {
            return false;
        }
        // Occupancy follows the live unit positions. The selection box covers the base's entire footprint.
        for (const auto* Health : Mode->GetCombatants()) {
            const auto* Owner{Health ? Health->GetOwner() : nullptr};
            if (!Owner || Health->IsDead() || Owner->IsPendingDestroy()) {
                continue;
            }
            const FVector Position{Owner->GetActorLocation()};
            if (std::abs(Position.x - X) > Width + 16 || std::abs(Position.y - Y) > Width + 16) {
                continue;
            }
            if (CoreUObject::Cast<ATDBase>(Owner)) {
                for (const auto& Component : Owner->GetComponents()) {
                    const auto* Bounds{CoreUObject::Cast<Engine::UPrimitiveComponent>(Component.get())};
                    if (Bounds && Bounds->GetName() == "Selection Bounds") {
                        const auto Box{Bounds->GetWorldBounds()};
                        if (Box.mMinimum.x < X + Width && Box.mMaximum.x > X && Box.mMinimum.y < Y + Width && Box.mMaximum.y > Y) {
                            return false;
                        }
                    }
                }
            }
            const float DX{Position.x - std::clamp(Position.x, X, X + Width)};
            const float DY{Position.y - std::clamp(Position.y, Y, Y + Width)};
            if (Position.x >= X && Position.x < X + Width && Position.y >= Y && Position.y < Y + Width) {
                return false;
            }
            float Radius{Health->GetHitRadius()};
            if (const auto* Character{CoreUObject::Cast<Engine::ACharacter>(Owner)}; Character && Character->GetCapsuleComponent()) {
                Radius = std::max(Radius, Character->GetCapsuleComponent()->GetScaledCapsuleRadius().GetBase());
            }
            if (DX * DX + DY * DY < Radius * Radius) {
                return false;
            }
        }
        const auto* Navigation{GetWorld()->GetSubsystem<Engine::UNavigationSystem>()};
        for (Int32 Row{}; Row < Footprint; ++Row) {
            for (Int32 Col{}; Col < Footprint; ++Col) {
                FVector Cell{X + (Col + 0.5f) * Size, Y + (Row + 0.5f) * Size, 0};
                if (!ProbeGround(Cell.x, Cell.y, Cell.z)) {
                    return false;
                }
                // Sample the terrain around each occupied cell, including a one-cell footprint.
                for (float DX : {-0.45f * Size, 0.45f * Size}) {
                    for (float DY : {-0.45f * Size, 0.45f * Size}) {
                        float Corner{};
                        if (!ProbeGround(Cell.x + DX, Cell.y + DY, Corner) || std::abs(Corner - Cell.z) > 0.42f * Size) {
                            return false;
                        }
                    }
                }
                if (Navigation && Navigation->GetDefaultNavData()) {
                    const auto Path{Navigation->FindPath(Cell, Cell)};
                    if (Path.mStatus != Engine::ENavigationPathStatus::Complete || Path.mPoints.empty()
                        || std::abs(Path.mPoints.front().x - Cell.x) > Size * 0.25f
                        || std::abs(Path.mPoints.front().y - Cell.y) > Size * 0.25f) {
                        return false;
                    }
                }
            }
        }
        Center = {X + Width * 0.5f, Y + Width * 0.5f, 0};
        if (!ProbeGround(Center.x, Center.y, Center.z)) {
            return false;
        }
        Reason.clear();
        return true;
    }

    bool ATDPlayerController::FindDeployment(const FVector& Anchor, Int32 Footprint, FVector& Center) const {
        Core::FString Reason;
        if (ResolveDeployment(Anchor, Footprint, false, Center, Reason)) {
            return true;
        }
        if (mGridCellSize <= 0) {
            return false;
        }
        struct FCandidate { FVector Anchor; float Distance; };
        Core::TArray<FCandidate> Candidates;
        const float Size{mGridCellSize};
        const float FirstX{mGridOriginX + std::ceil((mDeploymentZone.x - mGridOriginX) / Size) * Size};
        const float FirstY{mGridOriginY + std::ceil((mDeploymentZone.y - mGridOriginY) / Size) * Size};
        const float DesiredX{mGridOriginX + std::floor((Anchor.x - mGridOriginX) / Size) * Size};
        const float DesiredY{mGridOriginY + std::floor((Anchor.y - mGridOriginY) / Size) * Size};
        for (float Y{FirstY}; Y + Footprint * Size <= mDeploymentZone.w; Y += Size) {
            for (float X{FirstX}; X + Footprint * Size <= mDeploymentZone.z; X += Size) {
                const float DX{X - DesiredX}, DY{Y - DesiredY};
                if (DX != 0 || DY != 0) {
                    Candidates.push_back({{X + Size * 0.5f, Y + Size * 0.5f, 0}, DX * DX + DY * DY});
                }
            }
        }
        // In ties stable_sort preserves the enumeration's row/column order.
        std::stable_sort(Candidates.begin(), Candidates.end(), [](const FCandidate& A, const FCandidate& B) { return A.Distance < B.Distance; });
        for (const auto& Candidate : Candidates) {
            if (ResolveDeployment(Candidate.Anchor, Footprint, false, Center, Reason)) {
                return true;
            }
        }
        return false;
    }

    bool ATDPlayerController::BeginTraining(float Index) {
        if (!std::isfinite(Index) || Index < 0 || Index >= Balance::ProducibleUnitCount || Index != std::floor(Index)) {
            return false;
        }
        auto* Base{ProductionBase(this)};
        const auto* Stats{Balance::FindProducibleUnit(static_cast<Int32>(Index))};
        const auto* Mode{ATDGameMode::Get(this)};
        auto* Production{Base ? Base->GetProductionComponent() : nullptr};
        if (!Production || !Stats || !Mode || Mode->IsGameOver()) {
            return false;
        }
        Base->SelectUnit(static_cast<Int32>(Index));
        if (Production->GetQueue().size() >= static_cast<size_t>(Production->GetMaxQueueSize()) || Mode->GetGold() < Stats->Cost) {
            mPlacementReason = Mode->GetGold() < Stats->Cost ? "NO GOLD" : "FULL";
            return false;
        }
        BeginPlacing(nullptr, Stats->Cost);
        mTrainingIndex = static_cast<Int32>(Index);
        mFootprint = Stats->Footprint;
        return true;
    }

    bool ATDPlayerController::BeginReadyPlacement(bool Active) {
        const auto* Base{ProductionBase(this)};
        const auto* Production{Base ? Base->GetProductionComponent() : nullptr};
        if (!Active || !Production || Production->GetQueue().empty() || Production->GetQueue().front().Remaining > 0) {
            return false;
        }
        const auto& Order{Production->GetQueue().front()};
        const auto* Stats{Balance::FindProducibleUnit(Order.UnitIndex)};
        if (!Stats) {
            return false;
        }
        BeginPlacing(nullptr, 0);
        mTrainingIndex = Order.UnitIndex;
        mFootprint = Stats->Footprint;
        mReadyOrderId = Order.Id;
        return true;
    }

    void ATDPlayerController::FinishReadyPlacement(Uint32 OrderId) {
        if (OrderId != 0 && mReadyOrderId == OrderId) {
            CancelPlacing();
        }
    }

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
            } else if (Core::FString{Kind.ClassName} == "ATDTankTower") {
                mTankTowerName = Kind.DisplayName;
                mTankTowerCost = Kind.Cost;
            } else if (Core::FString{Kind.ClassName} == "ATDBuffTower") {
                mBuffTowerName = Kind.DisplayName;
                mBuffTowerCost = Kind.Cost;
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

    void ATDPlayerController::Tick(float DeltaTime) {
        Engine::APlayerController::Tick(DeltaTime);
        RefreshTechLocks();
    }

    void ATDPlayerController::UpdateTowerPreview(const FVector* Feet, bool Blocked) {
        auto* Preview{CoreUObject::Cast<ATDTowerPreview>(mTowerPreview.Get())};

        if (Feet == nullptr || mPlacingTowerClass == nullptr) {
            if (Preview != nullptr) {
                Preview->HideTower();
            }
            return;
        }

        // 처음 보일 때 만들고, 이후엔 같은 액터를 옮겨 씁니다.
        if (Preview == nullptr) {
            Engine::UWorld* World{GetWorld()};
            Preview = World != nullptr ? CoreUObject::Cast<ATDTowerPreview>(World->SpawnActor(ATDTowerPreview::StaticClass())) : nullptr;
            if (Preview == nullptr) {
                return;
            }
            mTowerPreview = CoreUObject::MakeObjectRef(static_cast<Engine::AActor*>(Preview));
        }

        Preview->ShowTower(mPlacingTowerClass, *Feet, Blocked);
    }

    void ATDPlayerController::RefreshTechLocks() {
        const auto* Mode{ATDGameMode::Get(this)};
        const auto Lock = [Mode](std::string_view ClassName) {
            return Mode != nullptr ? Tech::GetMissingRequirement(*Mode, ClassName, ETeam::Ally) : Core::FString{};
        };

        mTowerLock = Lock(mTowerClassName);
        mHealTowerLock = Lock("ATDHealingTower");
        mDroneTowerLock = Lock("ATDDroneTower");
        mLaserTowerLock = Lock("ATDLaserTower");
        mPoolTowerLock = Lock("ATDPoolTower");
        mTankTowerLock = Lock("ATDTankTower");
        mBuffTowerLock = Lock("ATDBuffTower");
    }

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
        CancelPlacing();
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
        // 선행 타워가 없으면 설치 모드에 들어가지 않습니다. 이유는 mTowerLock에 남습니다.
        RefreshTechLocks();
        if (!mTowerLock.empty()) {
            mPlacementReason = "LOCKED";
        }
        if (Mode == nullptr || Mode->IsGameOver() || !mTowerLock.empty() || (mTowerCost >= 0 && Mode->GetGold() < mTowerCost)) {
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

        const FVector Anchor{Cell.x, Cell.y, Cell.z};
        FVector Center;
        if (!ResolveDeployment(Anchor, mFootprint, mTrainingIndex < 0, Center, mPlacementReason)) {
            UpdateTowerPreview(nullptr, false);
            return false;
        }
        if (mTrainingIndex >= 0) {
            UpdateTowerPreview(nullptr, false);
            auto* Base{ProductionBase(this)};
            auto* Production{Base ? Base->GetProductionComponent() : nullptr};
            if (!Production) {
                mPlacementReason = "BLOCKED";
                return false;
            }
            const auto& Queue{Production->GetQueue()};
            if (mReadyOrderId && (Queue.empty() || Queue.front().Id != mReadyOrderId)) {
                CancelPlacing();
                return false;
            }
            if (!mReadyOrderId && static_cast<Int32>(Queue.size()) >= Production->GetMaxQueueSize()) {
                mPlacementReason = "FULL";
                return false;
            }
            if (Mode->GetGold() < mPlacingCost) {
                mPlacementReason = "NO GOLD";
                return false;
            }
            if (Cell.w == 0) {
                return true;
            }
            if (!(mReadyOrderId ? Production->RetargetReady(mReadyOrderId, Anchor) : Production->TryQueueUnit(mTrainingIndex, Anchor))) {
                mPlacementReason = "BLOCKED";
                return false;
            }
            CancelPlacing();
            return true;
        }
        const bool Placeable{Mode->CanPlaceTower(mPlacingTowerClass, mPlacingCost, Center, mPlacementReason)};
        // 놓을 수 없는 칸이어도 모양은 빨갛게 보여 줘, 어떤 타워를 어디에 놓으려는지 알 수 있게 합니다.
        UpdateTowerPreview(&Center, !Placeable);
        if (!Placeable) {
            return false;
        }
        if (Cell.w == 0.0f) {
            return true;
        }
        auto* Tower{Mode->TryPlaceTower(mPlacingTowerClass, mPlacingCost, Center)};
        if (Tower == nullptr) {
            mPlacementReason = "BLOCKED";
            return false;
        }
        mPlacedTower = CoreUObject::MakeObjectRef(Tower);
        CancelPlacing();
        return true;
    }

    void TowerDefense::ATDPlayerController::CancelPlacing() {
        mReadyOrderId = 0;
        mTrainingIndex = -1;
        mFootprint = 1;
        mInputState = TowerDefense::EInputState::Default;
        mPlacingTowerClass = nullptr;
        mPlacingCost = -1;
        mPlacementReason.clear();
        UpdateTowerPreview(nullptr, false);
        // 다음 건설은 버튼이 다시 종류를 고릅니다. 그 전까지 TowerName·TowerCost는 기본(경비탑)을 가리킵니다.
        mTowerIndex = 0;
        ApplyTowerKind();
    }

}
