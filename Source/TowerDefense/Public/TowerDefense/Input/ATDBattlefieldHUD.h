#pragma once

#include "Engine/AGameHUD.h"
#include "ATDBattlefieldHUD.generated.h"

namespace TowerDefense {

    UCLASS()
    class ATDBattlefieldHUD final : public Engine::AGameHUD {
        GENERATED_BODY()

    public:
        void BeginPlay() override;
    };

}
