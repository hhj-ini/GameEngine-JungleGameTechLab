/**
 * @file UBoneParticleComponent.h
 * @brief 같은 액터의 스켈레탈 메시 본을 따라다니는 파티클 컴포넌트입니다.
 * @ingroup Engine
 */

#pragma once

#include "Core/Types.h"
#include "Core/Literals/QuantityTypes.h"
#include "Core/Math/FRotator.h"
#include "Core/Math/FVector.h"
#include "CoreUObject/Reflection/TNativeEnum.h"
#include "CoreUObject/TDelegate.h"
#include "Engine/Component/UParticleSystemComponent.h"

#include "UBoneParticleComponent.generated.h"

namespace Engine {

    class USkeletalMeshComponent;

    /**
     * @brief 붙인 이펙트를 언제 재생할지 정합니다.
     */
    UENUM()
    enum class EBoneParticleActivation : Uint8 {
        Always, ///< Auto Activate 설정대로 계속 재생합니다. 오라·주먹 기운처럼 늘 켜 두는 이펙트에 씁니다.
        AnimNotify ///< 게임 실행 중에는 지정한 애니메이션 노티파이를 받을 때만 재생합니다.
    };

    /**
     * @brief 같은 액터의 스켈레탈 메시 본 위치를 매 프레임 따라가는 파티클 컴포넌트입니다.
     * @details 대상 메시는 부모로 붙인 스켈레탈 메시이고, 없으면 액터의 첫 스켈레탈 메시입니다.
     *          본 포즈가 정해진 뒤에 움직이도록 PostUpdateWork 그룹에서 Tick합니다.
     *          위치와 회전은 이 컴포넌트가 매 Tick 덮어쓰므로 Offset 속성으로 조정합니다. 크기는 컴포넌트의 Scale을 그대로 씁니다.
     *          본 이름이 비어 있고 정적 메시가 부모이면 부착된 트랜스폼을 사용합니다.
     *          액터의 루트 컴포넌트면 액터를 끌고 다니지 않도록 따라가지 않습니다.
     *          편집 월드에서는 노티파이 방식도 Auto Activate대로 재생해 놓일 자리를 확인할 수 있습니다.
     */
    UCLASS()
    class UBoneParticleComponent final : public Engine::UParticleSystemComponent {
        GENERATED_BODY()

    public:
        UBoneParticleComponent();

        ~UBoneParticleComponent() override;

    public:
        const Core::FString& GetBoneName() const;

        /**
         * @brief 따라갈 본 이름입니다. 비우면 메시 컴포넌트의 원점(발밑)을 따라갑니다.
         * @details 이름이 그대로 없으면 "mixamorig:" 같은 접두어를 뺀 이름으로도 찾습니다.
         */
        void SetBoneName(const Core::FString& BoneName);

        const FVector& GetLocationOffset() const;

        bool SetLocationOffset(const FVector& Offset);

        const FRotator& GetRotationOffset() const;

        void SetRotationOffset(const FRotator& Offset);

        bool IsFollowBoneRotation() const;

        /**
         * @brief true면 본의 회전을, false면 메시 컴포넌트(캐릭터가 보는 방향)의 회전을 따릅니다.
         */
        void SetFollowBoneRotation(bool Follow);

        Engine::EBoneParticleActivation GetActivation() const;

        void SetActivation(Engine::EBoneParticleActivation Activation);

        const Core::FString& GetNotifyName() const;

        void SetNotifyName(const Core::FString& NotifyName);

        Core::FTime GetNotifyDuration() const;

        /**
         * @brief 노티파이를 받은 뒤 파티클을 생성하는 시간입니다. 0이면 템플릿의 루프가 끝날 때까지입니다.
         * @return 음수나 유한하지 않은 값이면 false입니다.
         */
        bool SetNotifyDuration(Core::FTime Duration);

        const Core::FString& GetStopNotifyName() const;

        /**
         * @brief 이 노티파이를 받으면 재생 중인 이펙트의 생성을 멈춥니다. 비우면 Notify Duration으로만 멈춥니다.
         * @details 이미 생긴 파티클은 수명이 다할 때까지 남습니다. 시작과 끝 노티파이가 따로 있는 빔·기 모으기에 씁니다.
         */
        void SetStopNotifyName(const Core::FString& NotifyName);

        /**
         * @brief 노티파이를 받은 것처럼 다음 Tick에 이펙트를 처음부터 재생합니다. 게임 코드에서 직접 불러도 됩니다.
         */
        void Trigger();

        /**
         * @brief Trigger로 시작한 재생의 생성을 멈춥니다. 멈춤 노티파이를 받았을 때와 같습니다.
         */
        void Stop();

        /**
         * @brief 대상 스켈레탈 메시의 본 이름 목록입니다. 대상이 없으면 비어 있습니다.
         */
        Core::TArray<Core::FString> GetAvailableBoneNames() const;

        void Tick(float DeltaTime) override;

        void RegisterComponent(Engine::UWorld* World) override;

        void UnregisterComponent() override;

    protected:
        bool ShouldActivateOnRestart() const override;

    private:
        /**
         * @brief 게임 월드에서 노티파이를 기다리는 설정이면 true입니다.
         */
        bool IsNotifyDriven() const;

        Engine::USkeletalMeshComponent* FindTargetMesh() const;

        /**
         * @brief 대상 본의 현재 위치로 이 컴포넌트를 옮깁니다. 대상이나 본이 없으면 그대로 둡니다.
         */
        void FollowBone();

        void HandleAnimNotify(const Core::FString& NotifyName);

    private:
        UPROPERTY(Edit, Serialize, Category = "Attachment", Name = "BoneName", Meta = (BoneName), Getter = GetBoneName, Setter = SetBoneName)
        Core::FString mBoneName{};

        UPROPERTY(Edit, Serialize, Category = "Attachment", Name = "LocationOffset", Getter = GetLocationOffset, Setter = SetLocationOffset)
        FVector mLocationOffset{};

        UPROPERTY(Edit, Serialize, Category = "Attachment", Name = "RotationOffset", Getter = GetRotationOffset, Setter = SetRotationOffset)
        FRotator mRotationOffset{};

        UPROPERTY(Edit, Serialize, Category = "Attachment", Name = "FollowBoneRotation", Getter = IsFollowBoneRotation, Setter = SetFollowBoneRotation)
        bool mFollowBoneRotation{};

        UPROPERTY(Edit, Serialize, Category = "Activation", Name = "PlayWhen", Getter = GetActivation, Setter = SetActivation)
        Engine::EBoneParticleActivation mActivation{Engine::EBoneParticleActivation::Always};

        UPROPERTY(Edit, Serialize, Category = "Activation", Name = "NotifyName", Getter = GetNotifyName, Setter = SetNotifyName)
        Core::FString mNotifyName{};

        UPROPERTY(Edit, Serialize, Category = "Activation", Name = "NotifyDuration", Getter = GetNotifyDuration, Setter = SetNotifyDuration)
        Core::FTime mNotifyDuration{};

        UPROPERTY(Edit, Serialize, Category = "Activation", Name = "StopNotifyName", Getter = GetStopNotifyName, Setter = SetStopNotifyName)
        Core::FString mStopNotifyName{};

        CoreUObject::FDelegateHandle mNotifyHandle{};

        /**
         * @brief 아직 재생을 시작하지 않은 Trigger가 있으면 true입니다.
         */
        bool mPendingTrigger{};

        /**
         * @brief Trigger로 시작한 재생이 아직 파티클을 생성하는 중이면 true입니다.
         */
        bool mTriggered{};

        Core::FTime mTriggerElapsed{};
    };

}
