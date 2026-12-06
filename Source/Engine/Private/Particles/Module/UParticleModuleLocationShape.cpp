#include "Engine/Particles/Module/UParticleModuleLocationShape.h"
#include "Engine/Particles/FBaseParticle.h"
#include "Engine/Particles/FParticleEmitterInstance.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Engine {

    Engine::UParticleModuleLocationShape::UParticleModuleLocationShape() {
        SetName("Location Shape");
        mSpawnModule = true;
        mSpawnFirst = true;
        mRadius.mMode = Engine::EDistributionMode::Constant;
        mRadius.mConstant = 0.3f;
        mRadius.mMinValue = 0.25f;
        mRadius.mMaxValue = 0.35f;

        // Build 전에도 기본값으로 동작하도록 미리 굽습니다.
        BakeDistributions();
    }

    Engine::UParticleModuleLocationShape::~UParticleModuleLocationShape() = default;

    void Engine::UParticleModuleLocationShape::Spawn(Engine::FParticleEmitterInstance& Owner, Int32, float, Engine::FBaseParticle& Particle) const {
        constexpr float FullTurn{2.0f * std::numbers::pi_v<float>};

        const float Radius{mRadius.GetValue(Owner.mEmitterTime, Owner.mRandomStream)};
        const float Fraction{Owner.mRandomStream.GetFraction()};
        // 고리는 정면(각도 90도)을 가운데로 둔 부채꼴만 쓸 수 있습니다. 360도면 예전처럼 온 고리입니다.
        const float Arc{std::clamp(mArcDegrees, 0.0f, 360.0f) * std::numbers::pi_v<float> / 180.0f};
        const float Angle{mShape == Engine::EParticleLocationShape::Ring ? std::numbers::pi_v<float> * 0.5f + (Fraction - 0.5f) * Arc : Fraction * FullTurn};
        const float Cosine{std::cos(Angle)};
        const float Sine{std::sin(Angle)};
        FVector Direction{};

        if (mShape == Engine::EParticleLocationShape::Sphere) {
            // 높이를 균등하게 고르면 구 표면에 고르게 퍼집니다.
            const float Height{Owner.mRandomStream.GetFraction() * 2.0f - 1.0f};
            const float Ring{std::sqrt(std::max(1.0f - Height * Height, 0.0f))};

            Direction = {Ring * Cosine, Ring * Sine, Height};
        } else {
            const FVector Axis{mRingAxis.Length() < 0.0001f ? FVector{0.0f, 0.0f, 1.0f} : mRingAxis.Normalized()};
            const FVector Reference{std::abs(Axis.z) < 0.99f ? FVector{0.0f, 0.0f, 1.0f} : FVector{1.0f, 0.0f, 0.0f}};
            const FVector Side{Reference.Cross(Axis).Normalized()};

            Direction = Side * Cosine + Axis.Cross(Side) * Sine;
        }

        Particle.mLocation += Owner.EmitterToSimulationVector(Direction * Radius);
    }

    void Engine::UParticleModuleLocationShape::BakeDistributions() {
        mRadius.Bake();
    }

    Engine::EParticleLocationShape Engine::UParticleModuleLocationShape::GetShape() const {
        return mShape;
    }

    void Engine::UParticleModuleLocationShape::SetShape(Engine::EParticleLocationShape Shape) {
        mShape = Shape;
    }

    Engine::FFloatDistribution& Engine::UParticleModuleLocationShape::GetRadius() {
        return mRadius;
    }

    const FVector& Engine::UParticleModuleLocationShape::GetRingAxis() const {
        return mRingAxis;
    }

    void Engine::UParticleModuleLocationShape::SetRingAxis(const FVector& Axis) {
        mRingAxis = Axis;
    }

    float Engine::UParticleModuleLocationShape::GetArcDegrees() const {
        return mArcDegrees;
    }

    void Engine::UParticleModuleLocationShape::SetArcDegrees(float Degrees) {
        mArcDegrees = Degrees;
    }

}
