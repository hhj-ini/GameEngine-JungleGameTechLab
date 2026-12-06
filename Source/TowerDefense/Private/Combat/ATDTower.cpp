/**
 * @file ATDTower.cpp
 * @brief 타워 액터 구현입니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Combat/ATDTower.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "CoreUObject/Reflection/UClass.h"
#include "Engine/Component/UStaticMeshComponent.h"
#include "Engine/Component/UBoxComponent.h"
#include "TowerDefense/Combat/UAttackComponent.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Combat/CombatLibrary.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Economy/TowerDefenseBalance.h"
#include "TowerDefense/Input/UTDBuildingComponent.h"
#include "TowerDefense/Combat/ATDProjectile.h"
#include "TowerDefense/Waves/AWaveRunner.h"
#include "Engine/ULevel.h"
#include "Core/Math/FTransform.h"
#include "Engine/Component/USceneComponent.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Core/Log/Log.h"
#include "Engine/Component/UPrimitiveComponent.h"
#include "Engine/Navigation/UNavigationSystem.h"
#include "Engine/UWorld.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <memory>
#include <unordered_map>
#include <utility>

namespace {
    constexpr const char* HealthComponentName{ "Health" };
    constexpr const char* AttackComponentName{ "Attack" };
    constexpr const char* BuildingComponentName{ "Building" };
    constexpr const char* FeetComponentName{ "Feet" };

    constexpr std::size_t TowerPieceCount{ TowerDefense::ATDTower::PieceCount };
    constexpr std::array<const char*, TowerPieceCount> PieceComponentNames{ "Piece0", "Piece1", "Piece2", "Piece3" };

    // 조각표를 따로 두지 않은 타워의 기본 크기입니다. Kenney Castle Kit 몸통 조각(원본 1m)을 폭 1.6m로 키웁니다.
    constexpr float TowerScale{ 2.4f };
    constexpr float PieceFloorHeight{ 1.0f };
    // 타워가 땅에서 차지하는 기본 칸 크기(m)입니다. 건설 격자 한 칸과 같습니다.
    constexpr float DefaultFootprintSize{ 2.0f };
    // 안 쓰는 칸을 접어 두는 크기입니다. 0이면 변환이 무효가 될 수 있어 아주 작은 값을 씁니다.
    constexpr float UnusedPieceScale{ 0.001f };

    // 건설 중 아직 안 드러난 윗부분을 그리는 반투명 윤곽 칸입니다. 설치 미리보기와 같은 초록 반투명 재질을 씁니다.
    constexpr std::array<const char*, TowerDefense::ATDTower::PieceCount> GhostComponentNames{ "BuildGhost0", "BuildGhost1", "BuildGhost2", "BuildGhost3" };
    constexpr const char* GhostMaterialPath{ "Materials/PreviewValid.masset" };
    // 기준선이 이만큼(m) 움직였을 때만 렌더 상태를 다시 보냅니다.
    constexpr float ConstructionCutStep{ 0.02f };
    // 기준선 바로 아래에서 빛나는 띠의 두께(m)와 세기입니다.
    constexpr float ConstructionGlowBand{ 0.35f };
    constexpr float ConstructionGlowStrength{ 2.5f };
    // 외형이 거의 납작해도 기준선이 움직일 거리가 있게 하는 최소 높이(m)입니다.
    constexpr float MinConstructionHeight{ 0.1f };

    using FTowerPieces = TowerDefense::ATDTower::FTowerPieces;

    // 기본 경비탑은 이동 기즈모 하나입니다. 발밑 중앙에 오도록 옮겨 둔 메시라 단계가 오를수록 크기만 커집니다.
    constexpr const char* GuardGizmoMesh{ "Meshes/Gizmo/SM_GizmoTower.masset" };
    constexpr std::array<FTowerPieces, 3> TowerLevelPieces{ {
        { GuardGizmoMesh, nullptr, nullptr, nullptr },
        { GuardGizmoMesh, nullptr, nullptr, nullptr },
        { GuardGizmoMesh, nullptr, nullptr, nullptr },
    } };
    // 기즈모는 높이 1.12m, 폭 1.13m입니다. 단계별 배율입니다.
    constexpr std::array<float, 3> GuardGizmoScales{ 3.0f, 3.6f, 4.2f };
    static_assert(GuardGizmoScales.size() == TowerLevelPieces.size(), "단계 수와 크기표 수가 같아야 합니다.");

    static_assert(TowerLevelPieces.size() == TowerDefense::Balance::TowerLevels.size(), "단계 수와 조각표 수가 같아야 합니다.");

    // FindDefaultComponent는 이름이 없으면 첫 메시를 돌려주므로, 칸마다 이름이 정확히 맞는 것만 찾습니다.
    Engine::UStaticMeshComponent* FindMeshByName(const Engine::AActor& Actor, const char* Name) {
        const Core::FName Wanted{ Name };

        for (const auto& Component : Actor.GetComponents()) {
            if (Component->GetFName() == Wanted) {
                return CoreUObject::Cast<Engine::UStaticMeshComponent>(Component.get());
            }
        }

        return nullptr;
    }

    // 상대팀 getter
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

    TowerDefense::ATDTower::ATDTower() = default;

    TowerDefense::ATDTower::~ATDTower() = default;

    bool TowerDefense::ATDTower::InitializeDefaultComponents() 
    {
        if (!GetComponents().empty()) 
        {
            return false;
        }

        // Feet가 루트(바닥)입니다. 조각은 그 위로 쌓이고 루트를 따라 움직입니다.
        auto Feet{ CoreUObject::NewObject<Engine::USceneComponent>() };
        Feet->SetName(FeetComponentName);

        if (!AddComponent(std::move(Feet))) 
        {
            return false;
        }

        // 칸은 최대 단계만큼 미리 만들어 둡니다. 실제 모양은 BeginPlay에서 단계에 맞춥니다.
        const FTowerPieces* MaxPieces{ FindLevelPieces(TowerDefense::Balance::TowerMaxLevel) };
        const float MaxScale{ GetPieceScale(TowerDefense::Balance::TowerMaxLevel) };

        for (std::size_t Index{}; Index < TowerPieceCount; ++Index)
        {
            auto Piece{ CoreUObject::NewObject<Engine::UStaticMeshComponent>() };
            Piece->SetName(PieceComponentNames[Index]);
            const bool HasMesh{ MaxPieces != nullptr && (*MaxPieces)[Index] != nullptr };
            if (HasMesh) {
                Piece->SetMeshPath((*MaxPieces)[Index]);
            }
            Piece->SetHiddenInGame(true);
            // 최대 단계에도 안 쓰는 칸(메시 없음 = 기본 정육면체)은 처음부터 0에 가깝게 접어 둡니다.
            const float PieceScale{ HasMesh ? MaxScale : UnusedPieceScale };
            Piece->SetTransform(FTransform{
                FVector{ 0.0f, 0.0f, HasMesh ? PieceFloorHeight * MaxScale * static_cast<float>(Index) : 0.0f },
                FQuat{},
                FVector{ PieceScale, PieceScale, PieceScale } });

            if (!AddComponent(std::move(Piece))) 
            {
                return false;
            }
        }

        auto Health{ CoreUObject::NewObject<TowerDefense::UHealthComponent>() };
        Health->SetName(HealthComponentName);
        Health->SetTeam(TowerDefense::ETeam::Ally);

        if (!AddComponent(std::move(Health))) 
        {
            return false;
        }

        auto Attack{ CoreUObject::NewObject<TowerDefense::UAttackComponent>() };
        Attack->SetName(AttackComponentName);

        if (!AddComponent(std::move(Attack))) 
        {
            return false;
        }

        auto Building{ CoreUObject::NewObject<TowerDefense::UTDBuildingComponent>() };
        Building->SetName(BuildingComponentName);
        Building->SetDisplayName("경비탑");

        return AddComponent(std::move(Building));
    }

    void TowerDefense::ATDTower::BeginPlay() {
        Engine::AActor::BeginPlay();

        if (FindLevelStats(mLevel) == nullptr) 
        {
            mLevel = 1;
        }

        ApplyLevelStats();

        // 지면 장판 데칼이 타워 메시에 덮이지 않도록 바닥·지형에만 투영되게 합니다.
        for (const auto& Component : GetComponents()) {
            if (auto* Mesh{ CoreUObject::Cast<Engine::UStaticMeshComponent>(Component.get()) }) {
                Mesh->SetReceivesDecals(false);
            }
        }

        if (TowerDefense::UAttackComponent * Attack{ GetAttackComponent() }) {
            Attack->SetProjectileClass(TowerDefense::ATDProjectile::StaticClass());
        }

        if (TowerDefense::UTDBuildingComponent * Building{ GetBuildingComponent() }) {
            // Building은 이 타워가 소유하므로 this 캡처는 타워보다 오래 살지 않습니다.
            Building->SetActionHandler([this](Core::FString& Reason) { return TryUpgrade(Reason); });
            Building->SetPowerLabel(GetPowerLabel());
            RefreshUpgradeState();
        }

        if (TowerDefense::UHealthComponent * Health{ GetHealthComponent() }) {
            Health->GetOnDeath().AddDynamic(this, &TowerDefense::ATDTower::HandleDeath);
        }
    }

    void TowerDefense::ATDTower::HandleDeath(Engine::AActor* Killer) {
        (void)Killer;
        // 사망 알림을 방송하는 도중이므로 바로 지우지 않고 다음 Tick에 지웁니다.
        mPendingRemoval = true;
    }

    bool TowerDefense::ATDTower::TryUpgrade(Core::FString& Reason) {
        Reason.clear();

        const TowerDefense::Balance::FTowerLevelStats* Next{ FindLevelStats(mLevel + 1) };
        TowerDefense::ATDGameMode* GameMode{ TowerDefense::ATDGameMode::Get(this) };
        const TowerDefense::UHealthComponent* Health{ GetHealthComponent() };

        if (mUnderConstruction) {
            Reason = "건설 중";
            return false;
        }

        if (Next == nullptr) {
            Reason = "최대 단계";
            return false;
        }

        if (GameMode == nullptr || GameMode->IsGameOver() || Health == nullptr || Health->IsDead()) {
            Reason = "강화 불가";
            return false;
        }

        if (!GameMode->TrySpendGold(Next->UpgradeCost)) {
            Reason = "골드 부족";
            return false;
        }

        ++mLevel;
        ApplyLevelStats();
        RefreshUpgradeState();

        return true;
    }

    Int32 TowerDefense::ATDTower::GetLevel() const {
        return mLevel;
    }

    void TowerDefense::ATDTower::ApplyLevelStats() {
        ApplyLevelVisual();

        const TowerDefense::Balance::FTowerLevelStats* Stats{ FindLevelStats(mLevel) };
        TowerDefense::UAttackComponent* Attack{ GetAttackComponent() };

        if (Stats == nullptr || Attack == nullptr) {
            return;
        }

        Attack->SetRange(Stats->Range);
        Attack->SetDamage(Stats->Damage);
        Attack->SetCooldown(Stats->Cooldown);

        if (TowerDefense::UHealthComponent * Health{ GetHealthComponent() }) {
            if (mBaseMaxHP <= 0.0f) {
                mBaseMaxHP = Health->GetMaxHP();
            }

            // 늘어난 만큼만 채워서, 맞은 타워는 깎인 양을 그대로 안고 강화됩니다.
            const float OldMaxHP{ Health->GetMaxHP() };
            const float NewMaxHP{ mBaseMaxHP * Stats->MaxHPScale };
            Health->SetMaxHP(NewMaxHP);
            Health->Heal(NewMaxHP - OldMaxHP);
        }
    }

    bool TowerDefense::ATDTower::GetLevelLayout(Int32 Level, FLevelLayout& Out) const
    {
        const FTowerPieces* Pieces{ FindLevelPieces(Level) };

        if (Pieces == nullptr) {
            return false;
        }

        // 적 팀 타워는 조각을 쌓지 않고 SF 메시 한 덩어리를 첫 칸에 둡니다. 나머지 칸은 숨깁니다.
        if (const char* EnemyMesh{ IsEnemyTower() ? GetEnemyMeshPath() : nullptr }) {
            const float EnemyScale{ GetEnemyPieceScale(Level) };
            Out = {};
            Out[0] = { EnemyMesh, 0.0f, EnemyScale };
            return true;
        }

        const float Scale{ GetPieceScale(Level) };

        for (std::size_t Index{}; Index < TowerPieceCount; ++Index) {
            Out[Index] = { (*Pieces)[Index], PieceFloorHeight * Scale * static_cast<float>(Index), Scale };
        }

        return true;
    }

    bool TowerDefense::ATDTower::FindClassLayout(const CoreUObject::UClass* TowerClass, Int32 Level, FLevelLayout& Out)
    {
        if (TowerClass == nullptr || !TowerClass->IsChildOf(TowerDefense::ATDTower::StaticClass()) || !TowerClass->CanCreate()) {
            return false;
        }

        // 조각표는 종류별 가상 함수라 인스턴스가 있어야 읽힙니다. 월드에 넣지 않으니 컴포넌트도 만들지 않습니다.
        const std::unique_ptr<CoreUObject::UObject> Instance{ TowerClass->CreateInstance() };
        const auto* Tower{ CoreUObject::Cast<TowerDefense::ATDTower>(Instance.get()) };

        return Tower != nullptr && Tower->GetLevelLayout(Level, Out);
    }

    float TowerDefense::ATDTower::GetFootprintSize() const
    {
        return DefaultFootprintSize;
    }

    float TowerDefense::ATDTower::FindClassFootprintSize(const CoreUObject::UClass* TowerClass)
    {
        if (TowerClass == nullptr || !TowerClass->IsChildOf(TowerDefense::ATDTower::StaticClass()) || !TowerClass->CanCreate()) {
            return 0.0f;
        }

        // 설치 미리보기가 매 프레임 묻기 때문에, 종류마다 임시 인스턴스를 한 번만 만들고 값을 기억합니다.
        static std::unordered_map<const CoreUObject::UClass*, float> Cache;

        if (const auto Found{ Cache.find(TowerClass) }; Found != Cache.end()) {
            return Found->second;
        }

        const std::unique_ptr<CoreUObject::UObject> Instance{ TowerClass->CreateInstance() };
        const auto* Tower{ CoreUObject::Cast<TowerDefense::ATDTower>(Instance.get()) };
        const float Size{ Tower != nullptr ? Tower->GetFootprintSize() : 0.0f };

        Cache.emplace(TowerClass, Size);
        return Size;
    }

    void TowerDefense::ATDTower::ApplyLevelVisual() 
    {
        FLevelLayout Layout{};

        if (!GetLevelLayout(mLevel, Layout)) {
            return;
        }

        const FVector Feet{ GetActorLocation() };

        for (std::size_t Index{}; Index < TowerPieceCount; ++Index) {
            Engine::UStaticMeshComponent* Piece{ FindMeshByName(*this, PieceComponentNames[Index]) };

            // 조각 칸이 없는 예전 맵 타워(Body 하나)는 건드리지 않습니다.
            if (Piece == nullptr) {
                continue;
            }

            const FPieceLayout& Slot{ Layout[Index] };
            const bool Used{ Slot.MeshPath != nullptr };

            if (Used) {
                Piece->SetMeshPath(Slot.MeshPath);

                // 맵에서 작게 숨겨 둔 빈 칸도 여기서 제 크기와 높이를 찾습니다.
                FTransform Transform{ Piece->GetTransform() };
                Transform.mLocation = Feet + FVector{ 0.0f, 0.0f, Slot.Height };
                Transform.mRotation = GetActorTransform().mRotation * FQuat{FRotator{0, Slot.Yaw, 0}};
                Transform.mScale = FVector{ Slot.Scale, Slot.Scale, Slot.Scale };
                Piece->SetTransform(Transform);
            } else {
                // 안 쓰는 칸은 숨겨도 경계·피킹에는 남습니다. 메시가 없는 칸은 기본 정육면체라,
                // 크게 키운 채로 두면 적이 그 상자까지 타워 몸집으로 재서(ATDUnit의 GetTargetRadius) 멀리서 때립니다.
                // 그래서 발밑에 거의 0 크기로 접어 둡니다.
                FTransform Transform{ Piece->GetTransform() };
                Transform.mLocation = Feet;
                Transform.mScale = FVector{ UnusedPieceScale, UnusedPieceScale, UnusedPieceScale };
                Piece->SetTransform(Transform);
            }

            Piece->SetHiddenInGame(!Used);
            Piece->SetCollisionEnabled(Used);
            Piece->SetRaycastEnabled(Used);
        }

        // 조각이 늘어나는 강화 단계에서도 피킹과 바닥 윤곽을 실제 외형에 맞춥니다.
        if (!GetMeshComponent()) return;
        constexpr const char* SelectionName{"Selection Bounds"};
        auto* Selection = CoreUObject::Cast<Engine::UBoxComponent>(FindDefaultComponent(Engine::UBoxComponent::StaticClass(), Core::FName{SelectionName}));
        if (!Selection || Selection->GetName() != SelectionName) {
            auto Box = CoreUObject::NewObject<Engine::UBoxComponent>();
            Box->SetName(SelectionName);
            Box->SetCollisionPreset(PhysicsRuntime::ECollisionPreset::NoCollision);
            Box->SetHiddenInGame(true);
            Box->SetDrawOnlyIfSelected(true);
            Box->SetGenerateOverlapEvents(false);
            Selection = Box.get();
            if (!AddComponent(std::move(Box))) return;
        }
        const FBox Bounds{GetObstacleBounds()};
        Selection->SetBoxExtent((Bounds.mMaximum - Bounds.mMinimum) * 0.5f);
        FTransform Pose{};
        Pose.mLocation = (Bounds.mMinimum + Bounds.mMaximum) * 0.5f;
        Selection->SetTransform(Pose);
    }

    void TowerDefense::ATDTower::RefreshUpgradeState() {
        TowerDefense::UTDBuildingComponent* Building{ GetBuildingComponent() };

        if (Building == nullptr) {
            return;
        }

        const TowerDefense::Balance::FTowerLevelStats* Next{ FindLevelStats(mLevel + 1) };

        // 비용 -1이면 HUD에서 강화 버튼이 동작하지 않습니다(최대 단계).
        if (Next == nullptr) {
            Building->SetUpgradeState(mLevel, -1);
            return;
        }

        // 1단계 최대 체력(mBaseMaxHP)은 ApplyLevelStats에서 처음 정해집니다. 아직이면 지금 최대 체력으로 대신합니다.
        const TowerDefense::UHealthComponent* Health{ GetHealthComponent() };
        const float BaseMaxHP{ mBaseMaxHP > 0.0f ? mBaseMaxHP : (Health != nullptr ? Health->GetMaxHP() : 0.0f) };
        const float NextMaxHP{ BaseMaxHP > 0.0f ? BaseMaxHP * Next->MaxHPScale : -1.0f };

        Building->SetUpgradeState(mLevel, Next->UpgradeCost, Next->Range, Next->Damage, NextMaxHP);
    }

    void ATDTower::Tick(float DeltaTime)
    {
        Engine::AActor::Tick(DeltaTime);

        // 부서진 타워는 장애물·설치 간격·타겟 목록에 남지 않게 제거합니다.
        if (mPendingRemoval) {
            mPendingRemoval = false;
            // 지우기 전에 자리를 기억해 둡니다. Destroy 뒤에는 NavMesh 굽기가 이 타워를 건너뛰므로 그 자리가 다시 걸을 수 있는 땅이 됩니다.
            const FBox Area{GetObstacleBounds()};
            Destroy();
            RebuildNavigationAround(Area);
            return;
        }

        const TowerDefense::ATDGameMode* GameMode{ TowerDefense::ATDGameMode::Get(this) };

        if (GameMode != nullptr && GameMode->IsGameOver()) {
            return;
        }

        const TowerDefense::UHealthComponent* Health{ GetHealthComponent() };

        if (Health == nullptr || Health->IsDead()) {
            return;
        }

        // 건설 중에는 공격·장판·회복 같은 타워 동작을 하지 않습니다. 전투 대상으로는 그대로 남아 맞고 부서질 수 있습니다.
        if (mUnderConstruction) {
            TickConstruction(DeltaTime);
            return;
        }

        TickTower(DeltaTime);
    }

    void ATDTower::BeginConstruction(float Seconds) {
        TowerDefense::UHealthComponent* Health{ GetHealthComponent() };

        if (mUnderConstruction || !std::isfinite(Seconds) || Seconds <= 0.0f || Health == nullptr || Health->IsDead()) {
            return;
        }

        mUnderConstruction = true;
        mConstructionSeconds = Seconds;
        mConstructionElapsed = 0.0f;

        // 아직 윤곽 칸이 없을 때 재야 실제 조각만으로 높이가 나옵니다.
        const FBox Bounds{ GetObstacleBounds() };
        mConstructionBottom = Bounds.mMinimum.z;
        mConstructionTop = std::max(Bounds.mMaximum.z, mConstructionBottom + MinConstructionHeight);

        Health->SetHP(Health->GetMaxHP() * TowerDefense::Balance::TowerConstructionStartHP);

        for (std::size_t Index{}; Index < TowerPieceCount; ++Index) {
            if (Engine::UStaticMeshComponent* Piece{ FindMeshByName(*this, PieceComponentNames[Index]) }) {
                mPieceCastShadow[Index] = Piece->GetCastShadow();
                mPieceCastFarShadow[Index] = Piece->GetCastFarShadow();
                Piece->SetCastShadow(false);
                Piece->SetCastFarShadow(false);
            }
        }

        if (TowerDefense::UTDBuildingComponent* Building{ GetBuildingComponent() }) {
            Building->SetConstructionState(0.0f, mConstructionSeconds);
        }

        ApplyConstructionVisual(true);
    }

    bool ATDTower::IsUnderConstruction() const {
        return mUnderConstruction;
    }

    float ATDTower::GetConstructionProgress() const {
        if (!mUnderConstruction || mConstructionSeconds <= 0.0f) {
            return 1.0f;
        }

        return std::clamp(mConstructionElapsed / mConstructionSeconds, 0.0f, 1.0f);
    }

    float ATDTower::GetConstructionSeconds() const {
        return TowerDefense::Balance::TowerConstructionSeconds;
    }

    void ATDTower::TickConstruction(float DeltaTime) {
        const float Before{ GetConstructionProgress() };
        mConstructionElapsed += std::max(DeltaTime, 0.0f);
        const float After{ GetConstructionProgress() };

        // 체력은 시작 비율에서 진행도만큼 차오릅니다. 맞아서 깎인 양은 그대로 남습니다.
        if (TowerDefense::UHealthComponent * Health{ GetHealthComponent() }) {
            const float Growth{ (1.0f - TowerDefense::Balance::TowerConstructionStartHP) * Health->GetMaxHP() };
            Health->Heal(Growth * (After - Before));
        }

        if (After >= 1.0f) {
            FinishConstruction();
            return;
        }

        if (TowerDefense::UTDBuildingComponent* Building{ GetBuildingComponent() }) {
            Building->SetConstructionState(After, mConstructionSeconds - mConstructionElapsed);
        }

        ApplyConstructionVisual(false);
    }

    void ATDTower::FinishConstruction() {
        mUnderConstruction = false;

        for (std::size_t Index{}; Index < TowerPieceCount; ++Index) {
            if (Engine::UStaticMeshComponent* Piece{ FindMeshByName(*this, PieceComponentNames[Index]) }) {
                Piece->ClearHeightClip();
                Piece->SetCastShadow(mPieceCastShadow[Index]);
                Piece->SetCastFarShadow(mPieceCastFarShadow[Index]);
            }

            if (Engine::UStaticMeshComponent* Ghost{ FindMeshByName(*this, GhostComponentNames[Index]) }) {
                Ghost->ClearHeightClip();
            }
        }

        SetConstructionGhostsVisible(false);

        if (TowerDefense::UTDBuildingComponent* Building{ GetBuildingComponent() }) {
            Building->SetConstructionState(1.0f, 0.0f);
        }

        RefreshUpgradeState();
    }

    void ATDTower::ApplyConstructionVisual(bool Force) {
        const float Cut{ mConstructionBottom + (mConstructionTop - mConstructionBottom) * GetConstructionProgress() };

        if (!Force && std::abs(Cut - mAppliedCutHeight) < ConstructionCutStep) {
            return;
        }

        mAppliedCutHeight = Cut;
        // 레이저탑처럼 조각이 도는 타워도 윤곽이 따라오게 기준선을 옮길 때마다 맞춥니다.
        SyncConstructionGhosts();

        for (std::size_t Index{}; Index < TowerPieceCount; ++Index) {
            if (Engine::UStaticMeshComponent* Piece{ FindMeshByName(*this, PieceComponentNames[Index]) }) {
                // 실제 조각은 기준선 아래만, 기준선 바로 아래는 빛나는 띠로 그립니다.
                Piece->SetHeightClip(FVector4{ Cut, 1.0f, ConstructionGlowBand, ConstructionGlowStrength });
            }

            if (Engine::UStaticMeshComponent* Ghost{ FindMeshByName(*this, GhostComponentNames[Index]) }) {
                // 윤곽은 기준선 위만 그려 실제 조각과 겹쳐 깜빡이지 않게 합니다.
                Ghost->SetHeightClip(FVector4{ Cut, -1.0f, 0.0f, 0.0f });
            }
        }
    }

    void ATDTower::SyncConstructionGhosts() {
        for (std::size_t Index{}; Index < TowerPieceCount; ++Index) {
            const Engine::UStaticMeshComponent* Piece{ FindMeshByName(*this, PieceComponentNames[Index]) };

            if (Piece == nullptr) {
                continue;
            }

            Engine::UStaticMeshComponent* Ghost{ FindMeshByName(*this, GhostComponentNames[Index]) };

            if (Ghost == nullptr) {
                auto Created{ CoreUObject::NewObject<Engine::UStaticMeshComponent>() };
                Created->SetName(GhostComponentNames[Index]);
                Created->SetMaterialPath(GhostMaterialPath);
                Created->SetCollisionPreset(PhysicsRuntime::ECollisionPreset::NoCollision);
                Created->SetCollisionEnabled(false);
                Created->SetRaycastEnabled(false);
                Created->SetCastShadow(false);
                Created->SetCastFarShadow(false);
                Created->SetReceivesDecals(false);
                Created->SetGenerateOverlapEvents(false);
                Created->SetHiddenInGame(true);
                Ghost = Created.get();

                if (!AddComponent(std::move(Created))) {
                    continue;
                }
            }

            const bool Used{ !Piece->IsHiddenInGame() };

            if (Used) {
                if (Ghost->GetMeshPath() != Piece->GetMeshPath()) {
                    Ghost->SetMeshPath(Piece->GetMeshPath());
                }

                Ghost->SetTransform(Piece->GetTransform());
            }

            Ghost->SetHiddenInGame(!(mUnderConstruction && Used));
        }
    }

    void ATDTower::SetConstructionGhostsVisible(bool Visible) {
        for (std::size_t Index{}; Index < TowerPieceCount; ++Index) {
            Engine::UStaticMeshComponent* Piece{ FindMeshByName(*this, PieceComponentNames[Index]) };

            if (Engine::UStaticMeshComponent* Ghost{ FindMeshByName(*this, GhostComponentNames[Index]) }) {
                Ghost->SetHiddenInGame(!(Visible && Piece != nullptr && !Piece->IsHiddenInGame()));
            }
        }
    }

    const TowerDefense::Balance::FTowerLevelStats* ATDTower::FindLevelStats(Int32 Level) const {
        return TowerDefense::Balance::FindTowerLevel(Level);
    }

    const ATDTower::FTowerPieces* ATDTower::FindLevelPieces(Int32 Level) const {
        if (Level < 1 || Level > static_cast<Int32>(TowerLevelPieces.size())) {
            return nullptr;
        }

        return &TowerLevelPieces[static_cast<std::size_t>(Level - 1)];
    }

    float ATDTower::GetPieceScale(Int32 Level) const {
        // 경비탑 조각표(기즈모)를 그대로 쓰는 타워만 기즈모 크기를 씁니다. 조각표만 바꾼 하위 타워(레이저·벌레·장판)는 성 조각 크기 그대로입니다.
        const FTowerPieces* Pieces{ FindLevelPieces(Level) };
        const bool UsesGuardPieces{ Pieces != nullptr && Pieces >= TowerLevelPieces.data() && Pieces < TowerLevelPieces.data() + TowerLevelPieces.size() };

        if (!UsesGuardPieces) {
            return TowerScale;
        }

        const Int32 Index{ std::clamp(Level, 1, static_cast<Int32>(GuardGizmoScales.size())) - 1 };
        return GuardGizmoScales[static_cast<std::size_t>(Index)];
    }

    const char* ATDTower::GetEnemyMeshPath() const {
        return "Meshes/SciFi/SM_SciFi_Guard.masset";
    }

    float ATDTower::GetEnemyPieceScale(Int32 Level) const {
        return GetPieceScale(Level);
    }

    bool ATDTower::IsEnemyTower() const {
        const TowerDefense::UHealthComponent* Health{ GetHealthComponent() };
        return Health != nullptr && Health->GetTeam() == TowerDefense::ETeam::Enemy;
    }

    const char* ATDTower::GetPowerLabel() const {
        return "공격력";
    }

    void ATDTower::TickTower(float DeltaTime) {
        (void)DeltaTime;

        TowerDefense::UHealthComponent* Health{ GetHealthComponent() };
        TowerDefense::UAttackComponent* Attack{ GetAttackComponent() };

        if (Health == nullptr || Attack == nullptr || !Attack->CanAttack()) {
            return;
        }

        const TowerDefense::ETeam HitTeam{ GetOpposingTeam(Health->GetTeam()) };

        // 중립은 early return
        if (HitTeam == TowerDefense::ETeam::Neutral) {
            return;
        }

        // 쏘던 대상이 살아 있고 사거리 안이면 계속 쏨
        Engine::AActor* Target{ Attack->GetTarget() };
        const TowerDefense::UHealthComponent* TargetHealth{ TowerDefense::Combat::FindHealth(Target) };

        if (TargetHealth == nullptr || TargetHealth->IsDead() || !Attack->IsInRange(Target)) {
            Target = TowerDefense::Combat::FindClosestTarget(this, GetActorLocation(), Attack->GetRange(), HitTeam);
        }

        if (Target != nullptr) {
            Attack->BeginAttack(Target);
            Attack->Fire();
        }
    }

    Engine::UStaticMeshComponent* TowerDefense::ATDTower::GetMeshComponent() const {
        return FindMeshByName(*this, PieceComponentNames[0]);
    }

    TowerDefense::UHealthComponent* TowerDefense::ATDTower::GetHealthComponent() const {
        return static_cast<TowerDefense::UHealthComponent*>(FindDefaultComponent(TowerDefense::UHealthComponent::StaticClass(), Core::FName{ HealthComponentName }));
    }

    TowerDefense::UAttackComponent* TowerDefense::ATDTower::GetAttackComponent() const {
        return static_cast<TowerDefense::UAttackComponent*>(FindDefaultComponent(TowerDefense::UAttackComponent::StaticClass(), Core::FName{ AttackComponentName }));
    }

    UTDBuildingComponent* TowerDefense::ATDTower::GetBuildingComponent() const {
        return static_cast<TowerDefense::UTDBuildingComponent*>(FindDefaultComponent(TowerDefense::UTDBuildingComponent::StaticClass(), Core::FName{ BuildingComponentName }));
    }

    FBox TowerDefense::ATDTower::GetObstacleBounds() const {
        bool Found{};
        FBox Bounds{};

        for (const auto& Component : GetComponents()) {
            const auto* Primitive{CoreUObject::Cast<Engine::UStaticMeshComponent>(Component.get())};

            if (Primitive == nullptr || !Primitive->IsRegistered() || Primitive->IsHiddenInGame()) {
                continue;
            }

            const FBox Box{Primitive->GetWorldBounds()};

            if (!Box.mMinimum.IsFinite() || !Box.mMaximum.IsFinite()) {
                continue;
            }

            Bounds = Found ? FBox{Bounds.mMinimum.Min(Box.mMinimum), Bounds.mMaximum.Max(Box.mMaximum)} : Box;
            Found = true;
        }

        // 메시가 하나도 없으면 발밑 2m 상자로 대신합니다.
        if (!Found) {
            const FVector Location{GetActorLocation()};
            Bounds = FBox{Location - FVector{1.0f, 1.0f, 1.0f}, Location + FVector{1.0f, 1.0f, 1.0f}};
        }

        return Bounds;
    }

    void TowerDefense::ATDTower::RebuildNavigationAround(const FBox& Area) const {
        auto* Navigation{GetWorld() != nullptr ? GetWorld()->GetSubsystem<Engine::UNavigationSystem>() : nullptr};

        // 아직 NavMesh가 없으면 게임 시작 때 전체로 구우므로 여기서는 할 일이 없습니다.
        if (Navigation == nullptr || !Navigation->IsNavigationBuilt()) {
            return;
        }

        const auto Start{std::chrono::steady_clock::now()};
        Core::FString Error{};
        const bool Rebuilt{Navigation->RebuildNavigationInArea(Area, Error)};
        const double Milliseconds{std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - Start).count()};
        const FVector Size{Area.mMaximum - Area.mMinimum};

        if (Rebuilt) {
            UE_LOG(LogTemp, Log, "[Nav] {}: rebuilt NavMesh tiles around {:.1f}x{:.1f}m in {:.1f}ms", GetName(), Size.x, Size.y, Milliseconds);

            // 적 웨이브가 쓰는 흐름장은 NavMesh를 보고 따로 만든 지도라, NavMesh만 고치면 적은 옛 길로 걷습니다. 같은 상자로 흐름장도 고칩니다.
            if (const Engine::ULevel* Level{GetWorld()->GetPersistentLevel()}) {
                for (const auto& Actor : Level->GetActors()) {
                    if (auto* Runner{CoreUObject::Cast<TowerDefense::AWaveRunner>(Actor.get())}) {
                        Runner->RefreshFlowField(Area);
                    }
                }
            }
        } else {
            UE_LOG(LogTemp, Warning, "[Nav] {}: tile rebuild failed: {}", GetName(), Error);
        }
    }

}
