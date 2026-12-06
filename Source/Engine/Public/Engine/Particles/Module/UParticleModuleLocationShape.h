/**
 * @file UParticleModuleLocationShape.h
 * @brief 생성 위치를 구 표면이나 고리 위로 옮기는 모듈입니다.
 * @ingroup Engine
 */

#pragma once

#include "Core/Types.h"
#include "Core/Math/FVector.h"
#include "CoreUObject/Reflection/TNativeEnum.h"
#include "Engine/Particles/UParticleModule.h"
#include "Engine/Particles/FParticleDistribution.h"
#include "UParticleModuleLocationShape.generated.h"

namespace Engine {

    /**
     * @brief 생성 위치를 고르는 모양입니다.
     */
    UENUM()
    enum class EParticleLocationShape : Uint8 {
        Sphere, ///< 구의 모든 방향에 고르게 놓습니다.
        Ring ///< 축에 수직인 원 위에 고르게 놓습니다.
    };

    /**
     * @brief 생성 위치를 구 표면이나 고리 위로 옮기는 모듈입니다.
     * @details 반지름을 균등 난수로 두면 그 두께만큼의 껍질이나 띠가 되고, 최소를 0으로 두면 속까지 채웁니다(중심이 더 빽빽합니다).
     *          방사 속도가 이 모양을 기준으로 계산되도록 목록의 순서와 상관없이 다른 생성 모듈보다 먼저 실행합니다.
     *          방사 속도를 음수로 주면 중심으로 모여드는 응축 효과가 됩니다.
     */
    UCLASS()
    class UParticleModuleLocationShape final : public Engine::UParticleModule {
        GENERATED_BODY()

    public:
        UParticleModuleLocationShape();

        ~UParticleModuleLocationShape() override;

    public:
        void Spawn(Engine::FParticleEmitterInstance& Owner, Int32 Offset, float SpawnTime, Engine::FBaseParticle& Particle) const override;

        void BakeDistributions() override;

        Engine::EParticleLocationShape GetShape() const;

        void SetShape(Engine::EParticleLocationShape Shape);

        Engine::FFloatDistribution& GetRadius();

        const FVector& GetRingAxis() const;

        void SetRingAxis(const FVector& Axis);

        float GetArcDegrees() const;

        void SetArcDegrees(float Degrees);

    private:
        UPROPERTY(Edit, Serialize, Category = "Shape")
        Engine::EParticleLocationShape mShape{Engine::EParticleLocationShape::Sphere};

        /**
         * @brief 에미터 원점에서의 거리(m)입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Shape")
        Engine::FFloatDistribution mRadius{};

        /**
         * @brief 고리가 둘러싸는 에미터 기준 축입니다. 기본 (0, 0, 1)은 바닥에 누운 고리, (1, 0, 0)은 정면을 보는 고리입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Shape")
        FVector mRingAxis{0.0f, 0.0f, 1.0f};

        /**
         * @brief 고리를 몇 도만큼만 그릴지입니다. 360이면 온 고리, 150이면 앞쪽 부채꼴만 그립니다.
         * @details 부채꼴의 가운데는 축이 (0, 0, 1)일 때 에미터 +X(정면)입니다. 구 모양에는 쓰지 않습니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Shape")
        float mArcDegrees{360.0f};
    };

}
