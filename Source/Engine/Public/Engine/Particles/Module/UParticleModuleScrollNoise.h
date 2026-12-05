/**
 * @file UParticleModuleScrollNoise.h
 * @brief 파티클 텍스처를 흘려보내고 노이즈로 일렁이게 하거나 갉아먹는 모듈입니다.
 * @ingroup Engine
 */

#pragma once

#include "Core/Types.h"
#include "Core/Math/FVector2.h"
#include "Engine/Particles/UParticleModule.h"
#include "UParticleModuleScrollNoise.generated.h"

namespace Engine {

    struct FParticleUVEffect;

    /**
     * @brief 에미터의 스프라이트·빔·리본에 UV 스크롤과 노이즈를 적용합니다. 메시 에미터에는 적용하지 않습니다.
     * @details 시뮬레이션을 바꾸지 않고 그리는 방법만 정합니다. 좌표는 스프라이트면 사각형(SubUV면 한 칸), 띠면 길이(U)와 폭(V)입니다.
     *          스크롤은 초당 UV 이동량이며 좌표에 더하는 방식이라 양수면 무늬가 U·V가 줄어드는 쪽(V는 화면 위쪽)으로 움직입니다.
     *          노이즈 머티리얼을 비우면 내장 반복 노이즈를 씁니다. 넣으면 기본 색 텍스처의 R 채널을 씁니다.
     */
    UCLASS()
    class UParticleModuleScrollNoise final : public Engine::UParticleModule {
        GENERATED_BODY()

    public:
        UParticleModuleScrollNoise();

        ~UParticleModuleScrollNoise() override;

    public:
        /**
         * @brief 설정을 그리기 데이터에 옮깁니다. 노이즈 머티리얼은 호출한 쪽이 경로로 로드해 채웁니다.
         * @param[in] Seconds 에미터를 만든 뒤 지난 시간(초)입니다.
         */
        void Apply(Engine::FParticleUVEffect& Effect, float Seconds) const;

        const Core::FString& GetNoiseMaterialPath() const;

        void SetNoiseMaterialPath(const Core::FString& Path);

        void SetTextureMotion(const FVector2& Tiling, const FVector2& Scroll);

        void SetNoiseMotion(const FVector2& Tiling, const FVector2& Scroll);

        /**
         * @brief 텍스처 좌표를 흔드는 폭과 밝기에 노이즈를 섞는 비율입니다.
         */
        void SetDistortion(float Distortion, float Brightness);

        void SetErosion(float Erosion, float Softness, bool DissolveWithAlpha);

        void SetRandomOffset(bool RandomOffset);

    private:
        UPROPERTY(Edit, Serialize, Category = "Texture")
        FVector2 mTextureTiling{1.0f, 1.0f};

        UPROPERTY(Edit, Serialize, Category = "Texture")
        FVector2 mTextureScroll{0.0f, 0.0f};

        UPROPERTY(Edit, Serialize, Category = "Noise", Meta = (AssetType = "Material", EmptyLabel = "Built-in noise"))
        Core::FString mNoiseMaterial{};

        UPROPERTY(Edit, Serialize, Category = "Noise")
        FVector2 mNoiseTiling{1.0f, 1.0f};

        UPROPERTY(Edit, Serialize, Category = "Noise")
        FVector2 mNoiseScroll{0.0f, 0.5f};

        /**
         * @brief 스프라이트 파티클마다 노이즈를 다른 위치에서 시작해 모두 같은 모양으로 일렁이지 않게 합니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Noise")
        bool mRandomOffset{true};

        /**
         * @brief 노이즈가 텍스처 좌표를 흔드는 폭(UV)입니다. 불꽃의 일렁임에는 0.05~0.2가 알맞습니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Effect")
        float mDistortion{0.08f};

        /**
         * @brief 색의 밝기에 노이즈를 섞는 비율(0~1)입니다. 평균 밝기는 그대로입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Effect")
        float mBrightnessNoise{0.6f};

        /**
         * @brief 노이즈 값이 낮은 곳부터 잘라 내는 비율(0~1)입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Effect")
        float mErosion{};

        UPROPERTY(Edit, Serialize, Category = "Effect")
        float mErosionSoftness{0.2f};

        /**
         * @brief true면 파티클 알파가 줄 때 옅어지는 대신 노이즈 모양으로 갉아먹히며 사라집니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Effect")
        bool mDissolveWithAlpha{};
    };

}
