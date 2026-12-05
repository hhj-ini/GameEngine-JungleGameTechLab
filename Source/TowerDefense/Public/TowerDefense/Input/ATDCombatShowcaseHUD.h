#pragma once

#include "TowerDefense/Input/ATDBattlefieldHUD.h"
#include "ATDCombatShowcaseHUD.generated.h"

namespace TowerDefense {
    class ATDUnit;

    UCLASS()
    class ATDCombatShowcaseHUD final : public TowerDefense::ATDBattlefieldHUD {
        GENERATED_BODY()
    public:
        bool InitializeDefaultComponents() override;
        void BeginPlay() override;
        void Tick(float DeltaTime) override;
        bool HandleMenuKeys(const Core::FInput& Input) override;
        void CollectHUDDrawCommands(Engine::FWidgetDrawList& List, const FVector2& Size, const Engine::FSceneView* View) const override;
    private:
        void StartTake();
        ATDUnit* SpawnPerformer(const char* TemplateName, float X, float Yaw);
        CoreUObject::TObjectRef<ATDUnit> mPerformer{}, mTarget{};
        int mIndex{};
        float mTime{};
        bool mRestart{true};
        bool mAutoAdvance{true};
    };
}
