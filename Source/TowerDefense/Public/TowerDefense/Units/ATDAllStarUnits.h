#pragma once

#include "TowerDefense/Units/ATDUnit.h"
#include "ATDAllStarUnits.generated.h"

namespace Engine {
    class UParticleSystemComponent;
}

namespace TowerDefense {
    UCLASS()
    class ATDTrainee : public TowerDefense::ATDUnit {
        GENERATED_BODY()
    public:
        void CopySpawnSettingsFrom(const TowerDefense::ATDUnit& Template) override;
        void BeginPlay() override;

    private:
        void OnKeyboardHit(Engine::AActor* Target);

        CoreUObject::TObjectRef<Engine::UParticleSystemComponent> mKeycaps{};
    };
}
