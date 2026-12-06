#include "TowerDefense/Economy/ATDBase.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/Component/UStaticMeshComponent.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Economy/UProductionComponent.h"
#include "TowerDefense/Input/UTDBuildingComponent.h"
#include "TowerDefense/Input/ATDPlayerController.h"
#include "Engine/UWorld.h"
#include "TowerDefense/Economy/TowerDefenseBalance.h"
#include "TowerDefense/Units/ATDUnit.h"
#include "Core/Math/FTransform.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/Component/USceneComponent.h"

#include <array>
#include <utility>

namespace {
    constexpr const char* MeshComponentName{ "BaseMesh" };
    constexpr const char* HealthComponentName{ "Health" };
    constexpr const char* ProductionComponentName{ "Production" };
    constexpr const char* BuildingComponentName{ "Building" };
    constexpr const char* FeetComponentName{ "Feet" };

    constexpr float BaseMaxHP{ 2000.0f };
    // 성 폭(약 2.7m)에 맞춘 몸집입니다.
    constexpr float BaseHitRadius{ 1.5f };

    struct FKeepPiece {
        const char* ComponentName;
        const char* MeshFile;
        float Height; // 원본 1배 기준 바닥에서의 높이(m)
    };

    // 아래부터 쌓는 본진 조각입니다. 첫 칸은 기존 이름(BaseMesh)을 그대로 씁니다.
    constexpr std::array<FKeepPiece, 4> KeepPieces{ {
        { MeshComponentName, "SM_KeepBase.masset", 0.0f },
        { "KeepMid", "SM_KeepMid.masset", 1.31f },
        { "KeepRoof", "SM_KeepRoof.masset", 1.77f },
        { "Flag", "SM_Flag.masset", 2.55f },
    } };

    constexpr float KeepScale{ 3.0f };
    constexpr const char* AllyMeshFolder{ "Meshes/Castle/Ally/" };
    constexpr const char* EnemyMeshFolder{ "Meshes/Castle/Enemy/" };

    // FindDefaultComponent는 이름이 없으면 첫 메시를 돌려주므로, 이름이 정확히 맞는 것만 찾습니다.
    Engine::UStaticMeshComponent* FindMeshByName(const Engine::AActor& Actor, const char* Name) {
        const Core::FName Wanted{ Name };

        for (const auto& Component : Actor.GetComponents()) {
            if (Component->GetFName() == Wanted) {
                return CoreUObject::Cast<Engine::UStaticMeshComponent>(Component.get());
            }
        }

        return nullptr;
    }
}

namespace TowerDefense {

    TowerDefense::ATDBase::ATDBase() = default;

    TowerDefense::ATDBase::~ATDBase() = default;

    bool TowerDefense::ATDBase::InitializeDefaultComponents() {
        if (!GetComponents().empty()) {
            return false;
        }

        auto Feet{ CoreUObject::NewObject<Engine::USceneComponent>() };
        Feet->SetName(FeetComponentName);

        if (!AddComponent(std::move(Feet))) {
            return false;
        }

        for (const FKeepPiece& Info : KeepPieces) {
            auto Piece{ CoreUObject::NewObject<Engine::UStaticMeshComponent>() };
            Piece->SetName(Info.ComponentName);
            Piece->SetMeshPath(Core::FString{ AllyMeshFolder } + Info.MeshFile);
            Piece->SetTransform(FTransform{
                FVector{ 0.0f, 0.0f, Info.Height * KeepScale },
                FQuat{},
                FVector{ KeepScale, KeepScale, KeepScale } });

            if (!AddComponent(std::move(Piece))) {
                return false;
            }
        }

        auto Health{ CoreUObject::NewObject<TowerDefense::UHealthComponent>() };
        Health->SetName(HealthComponentName);
        Health->SetMaxHP(BaseMaxHP);
        Health->SetHitRadius(BaseHitRadius);

        if (!AddComponent(std::move(Health))) {
            return false;
        }

        auto Production{ CoreUObject::NewObject<TowerDefense::UProductionComponent>() };
        Production->SetName(ProductionComponentName);

        if (!AddComponent(std::move(Production))) {
            return false;
        }

        auto Building{ CoreUObject::NewObject<TowerDefense::UTDBuildingComponent>() };
        Building->SetName(BuildingComponentName);

        return AddComponent(std::move(Building));
    }

    void TowerDefense::ATDBase::BeginPlay() 
    {
        Engine::AActor::BeginPlay();

        ApplyTeamVisual();

        if (TowerDefense::UHealthComponent * Health{ GetHealthComponent() }) {
            Health->SetTeam(mBaseTeam);

            if (TowerDefense::ATDGameMode * GameMode{ TowerDefense::ATDGameMode::Get(this) }) {
                GameMode->RegisterBase(Health);
            }
        }

        // 생산 버튼은 아군 본진만 씁니다.
        if (mBaseTeam != TowerDefense::ETeam::Ally) {
            return;
        }

        if (TowerDefense::UTDBuildingComponent * Building{ GetBuildingComponent() }) {
            Building->SetActionHandler([this](Core::FString& Reason) { return TryProduceUnit(Reason); });
            Building->SetCycleHandler([this] { SelectNextUnit(); });
        }

        ApplyProductionOption();
    }

    void ATDBase::Tick(float DeltaTime)
    {
        Engine::AActor::Tick(DeltaTime);

        const TowerDefense::UProductionComponent* Production{ GetProductionComponent() };
        TowerDefense::UTDBuildingComponent* Building{ GetBuildingComponent() };

        if (Production == nullptr || Building == nullptr) {
            return;
        }

        const TowerDefense::ATDGameMode* GameMode{ TowerDefense::ATDGameMode::Get(this) };
        const Int32 CurrentWave{ GameMode != nullptr ? GameMode->GetCurrentWave() : -1 };
        if (CurrentWave != mLastAppliedWave) {
            mLastAppliedWave = CurrentWave;
            ApplyProductionOption();
        }

        // HUD가 매 프레임 남은 시간을 읽으므로 매 Tick 갱신합니다.
        const Core::TArray<TowerDefense::FProductionOrder>& Queue{ Production->GetQueue() };
        Building->SetProductionQueue(static_cast<Int32>(Queue.size()), Queue.empty() ? 0.0f : Queue.front().Remaining);

        if (Queue.empty()) {
            Building->SetProductionFront({}, 0.0f);
            return;
        }

        // 대기열 맨 앞 병종의 이름을 수치표에서 찾습니다. 템플릿 이름이 곧 병종 구분입니다.
        const TowerDefense::FProductionOrder& Front{ Queue.front() };
        Core::FString FrontName{ Front.TemplateName };

        for (const TowerDefense::Balance::FUnitStats& Stats : TowerDefense::Balance::ProducibleUnits) {
            if (Front.TemplateName == Stats.TemplateName) {
                FrontName = Stats.DisplayName;
                break;
            }
        }

        Building->SetProductionFront(FrontName, Front.BuildTime);
    }

    void TowerDefense::ATDBase::SelectNextUnit() {
        SelectUnit((mUnitIndex + 1) % Balance::ProducibleUnitCount);
    }

    void ATDBase::SelectUnit(Int32 Index) {
        if (!Balance::FindProducibleUnit(Index)) {
            return;
        }
        mUnitIndex = Index;
        ApplyProductionOption();
    }

    void TowerDefense::ATDBase::ApplyProductionOption() {
        const TowerDefense::Balance::FUnitStats* Stats{ TowerDefense::Balance::FindProducibleUnit(mUnitIndex) };
        TowerDefense::UTDBuildingComponent* Building{ GetBuildingComponent() };

        if (Stats == nullptr || Building == nullptr || mBaseTeam != TowerDefense::ETeam::Ally) {
            return;
        }

        const TowerDefense::ATDGameMode* GameMode{ TowerDefense::ATDGameMode::Get(this) };
        const float BuildTime{ GameMode != nullptr ? GameMode->GetScaledUnitBuildTime(Stats->BuildTime) : Stats->BuildTime };
        Building->SetProductionOption(Stats->DisplayName, Stats->Cost, BuildTime);
    }

    bool TowerDefense::ATDBase::TryProduceUnit(Core::FString& Reason) {
        Reason.clear();

        TowerDefense::UProductionComponent* Production{ GetProductionComponent() };

        if (Production == nullptr) {
            Reason = "생산 불가";
            return false;
        }

        auto* Controller{CoreUObject::Cast<ATDPlayerController>(GetWorld()->GetFirstPlayerController())};
        if (!Controller || !Controller->BeginTraining(static_cast<float>(mUnitIndex))) {
            Reason = "생산 불가";
            return false;
        }

        return true;
    }

    void TowerDefense::ATDBase::ApplyTeamVisual() {
        const char* Folder{ mBaseTeam == TowerDefense::ETeam::Enemy ? EnemyMeshFolder : AllyMeshFolder };

        for (const FKeepPiece& Info : KeepPieces) {
            // 조각 칸이 없는 예전 맵 본진(Body 하나)은 건드리지 않습니다.
            if (Engine::UStaticMeshComponent * Piece{ FindMeshByName(*this, Info.ComponentName) }) {
                Piece->SetMeshPath(Core::FString{ Folder } + Info.MeshFile);
            }
        }
    }

    TowerDefense::ETeam TowerDefense::ATDBase::GetBaseTeam() const {
        return mBaseTeam;
    }

    Engine::UStaticMeshComponent* TowerDefense::ATDBase::GetMeshComponent() const {
        return static_cast<Engine::UStaticMeshComponent*>(FindDefaultComponent(Engine::UStaticMeshComponent::StaticClass(), Core::FName{ MeshComponentName }));
    }

    TowerDefense::UHealthComponent* TowerDefense::ATDBase::GetHealthComponent() const {
        return static_cast<TowerDefense::UHealthComponent*>(FindDefaultComponent(TowerDefense::UHealthComponent::StaticClass(), Core::FName{ HealthComponentName }));
    }

    TowerDefense::UProductionComponent* TowerDefense::ATDBase::GetProductionComponent() const {
        return static_cast<TowerDefense::UProductionComponent*>(FindDefaultComponent(TowerDefense::UProductionComponent::StaticClass(), Core::FName{ ProductionComponentName }));
    }

    TowerDefense::UTDBuildingComponent* TowerDefense::ATDBase::GetBuildingComponent() const {
        return static_cast<TowerDefense::UTDBuildingComponent*>(FindDefaultComponent(TowerDefense::UTDBuildingComponent::StaticClass(), Core::FName{ BuildingComponentName }));
    }
}
