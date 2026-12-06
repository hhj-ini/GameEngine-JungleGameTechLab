#include "Engine/Particles/Module/UParticleModuleScrollNoise.h"
#include "Engine/Particles/FParticleRenderData.h"

#include <algorithm>
#include <cmath>

namespace Engine {

    namespace {

        /**
         * @brief 반복 텍스처에서 같은 위치인 0~1 안의 이동량으로 바꿉니다. 오래 실행해도 셰이더의 정밀도가 줄지 않습니다.
         */
        float WrappedOffset(float Speed, float Seconds) {
            const double Offset{static_cast<double>(Speed) * static_cast<double>(Seconds)};

            return std::isfinite(Offset) ? static_cast<float>(Offset - std::floor(Offset)) : 0.0f;
        }

        float Finite(float Value, float Fallback) {
            return std::isfinite(Value) ? Value : Fallback;
        }

    }

    Engine::UParticleModuleScrollNoise::UParticleModuleScrollNoise() {
        SetName("Scroll Noise");
    }

    Engine::UParticleModuleScrollNoise::~UParticleModuleScrollNoise() = default;

    void Engine::UParticleModuleScrollNoise::Apply(Engine::FParticleUVEffect& Effect, float Seconds) const {
        Effect.mEnabled = true;
        Effect.mTiling = {Finite(mTextureTiling.x, 1.0f), Finite(mTextureTiling.y, 1.0f)};
        Effect.mOffset = {WrappedOffset(mTextureScroll.x, Seconds), WrappedOffset(mTextureScroll.y, Seconds)};
        // 타일이나 스크롤을 쓰면 텍스처를 반복하고, 아니면 흔들린 좌표가 반대쪽 가장자리를 가져오지 않게 자릅니다.
        Effect.mWrapTexture = Effect.mTiling.x != 1.0f || Effect.mTiling.y != 1.0f || mTextureScroll.x != 0.0f || mTextureScroll.y != 0.0f;
        Effect.mNoiseTiling = {Finite(mNoiseTiling.x, 1.0f), Finite(mNoiseTiling.y, 1.0f)};
        Effect.mNoiseOffset = {WrappedOffset(mNoiseScroll.x, Seconds), WrappedOffset(mNoiseScroll.y, Seconds)};
        Effect.mDistortion = Finite(mDistortion, 0.0f);
        Effect.mBrightness = std::clamp(Finite(mBrightnessNoise, 0.0f), 0.0f, 1.0f);
        Effect.mErosion = std::clamp(Finite(mErosion, 0.0f), 0.0f, 1.0f);
        Effect.mSoftness = std::clamp(Finite(mErosionSoftness, 0.2f), 0.001f, 1.0f);
        Effect.mDissolveWithAlpha = mDissolveWithAlpha;
        Effect.mRandomOffset = mRandomOffset;
    }

    const Core::FString& Engine::UParticleModuleScrollNoise::GetNoiseMaterialPath() const {
        return mNoiseMaterial;
    }

    void Engine::UParticleModuleScrollNoise::SetNoiseMaterialPath(const Core::FString& Path) {
        mNoiseMaterial = Path;
    }

    void Engine::UParticleModuleScrollNoise::SetTextureMotion(const FVector2& Tiling, const FVector2& Scroll) {
        mTextureTiling = Tiling;
        mTextureScroll = Scroll;
    }

    void Engine::UParticleModuleScrollNoise::SetNoiseMotion(const FVector2& Tiling, const FVector2& Scroll) {
        mNoiseTiling = Tiling;
        mNoiseScroll = Scroll;
    }

    void Engine::UParticleModuleScrollNoise::SetDistortion(float Distortion, float Brightness) {
        mDistortion = Distortion;
        mBrightnessNoise = Brightness;
    }

    void Engine::UParticleModuleScrollNoise::SetErosion(float Erosion, float Softness, bool DissolveWithAlpha) {
        mErosion = Erosion;
        mErosionSoftness = Softness;
        mDissolveWithAlpha = DissolveWithAlpha;
    }

    void Engine::UParticleModuleScrollNoise::SetRandomOffset(bool RandomOffset) {
        mRandomOffset = RandomOffset;
    }

}
