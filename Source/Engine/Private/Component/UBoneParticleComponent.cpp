#include "Engine/Component/UBoneParticleComponent.h"
#include "Engine/Component/USkeletalMeshComponent.h"
#include "Engine/Component/UStaticMeshComponent.h"
#include "Engine/AActor.h"
#include "Engine/UWorld.h"
#include "Asset/USkeleton.h"
#include "Core/Literals/UnitLiterals.h"
#include "Core/Math/FQuat.h"
#include "Core/Math/FTransform.h"
#include "CoreUObject/Reflection/Cast.h"

#include <string_view>

using namespace Core::Literals;

namespace Engine {

    namespace {

        /**
         * @brief 본 이름에서 "mixamorig:" 같은 네임스페이스 접두어를 뺍니다.
         */
        std::string_view StripNamespace(std::string_view Name) {
            const auto Separator{Name.find_last_of(':')};

            return Separator == std::string_view::npos ? Name : Name.substr(Separator + 1);
        }

        Index_t FindBone(const Engine::USkeletalMeshComponent& Mesh, const Core::FString& BoneName) {
            if (const Index_t Exact{Mesh.GetBoneIndex(BoneName)}; Exact != InvalidIndex) {
                return Exact;
            }

            const Asset::USkeleton* Skeleton{Mesh.GetSkeleton()};

            if (Skeleton == nullptr) {
                return InvalidIndex;
            }

            const auto& Bones{Skeleton->GetBones()};

            for (Index_t Index{}; Index < Bones.size(); ++Index) {
                if (StripNamespace(Bones[Index].GetName()) == StripNamespace(BoneName)) {
                    return Index;
                }
            }

            return InvalidIndex;
        }

    }

    Engine::UBoneParticleComponent::UBoneParticleComponent()
        : mNotifyDuration{0.5_s} {
        // 애니메이션이 본 포즈를 정하고 물리 섞기까지 끝난 뒤에 따라가야 한 프레임 늦지 않습니다.
        SetTickGroup(Engine::ETickingGroup::PostUpdateWork);
    }

    Engine::UBoneParticleComponent::~UBoneParticleComponent() = default;

    const Core::FString& Engine::UBoneParticleComponent::GetBoneName() const {
        return mBoneName;
    }

    void Engine::UBoneParticleComponent::SetBoneName(const Core::FString& BoneName) {
        mBoneName = BoneName;
    }

    const FVector& Engine::UBoneParticleComponent::GetLocationOffset() const {
        return mLocationOffset;
    }

    bool Engine::UBoneParticleComponent::SetLocationOffset(const FVector& Offset) {
        if (!Offset.IsFinite()) {
            return false;
        }

        mLocationOffset = Offset;

        return true;
    }

    const FRotator& Engine::UBoneParticleComponent::GetRotationOffset() const {
        return mRotationOffset;
    }

    void Engine::UBoneParticleComponent::SetRotationOffset(const FRotator& Offset) {
        mRotationOffset = Offset;
    }

    bool Engine::UBoneParticleComponent::IsFollowBoneRotation() const {
        return mFollowBoneRotation;
    }

    void Engine::UBoneParticleComponent::SetFollowBoneRotation(bool Follow) {
        mFollowBoneRotation = Follow;
    }

    Engine::EBoneParticleActivation Engine::UBoneParticleComponent::GetActivation() const {
        return mActivation;
    }

    void Engine::UBoneParticleComponent::SetActivation(Engine::EBoneParticleActivation Activation) {
        if (mActivation == Activation) {
            return;
        }

        mActivation = Activation;
        mPendingTrigger = false;
        mTriggered = false;

        if (IsRegistered()) {
            if (ShouldActivateOnRestart()) {
                ActivateSystem(true);
            } else {
                DeactivateSystem();
            }
        }
    }

    const Core::FString& Engine::UBoneParticleComponent::GetNotifyName() const {
        return mNotifyName;
    }

    void Engine::UBoneParticleComponent::SetNotifyName(const Core::FString& NotifyName) {
        mNotifyName = NotifyName;
    }

    Core::FTime Engine::UBoneParticleComponent::GetNotifyDuration() const {
        return mNotifyDuration;
    }

    bool Engine::UBoneParticleComponent::SetNotifyDuration(Core::FTime Duration) {
        if (!Duration.IsFinite() || Duration < Core::FTime{}) {
            return false;
        }

        mNotifyDuration = Duration;

        return true;
    }

    const Core::FString& Engine::UBoneParticleComponent::GetStopNotifyName() const {
        return mStopNotifyName;
    }

    void Engine::UBoneParticleComponent::SetStopNotifyName(const Core::FString& NotifyName) {
        mStopNotifyName = NotifyName;
    }

    void Engine::UBoneParticleComponent::Trigger() {
        mPendingTrigger = true;
    }

    void Engine::UBoneParticleComponent::Stop() {
        mPendingTrigger = false;

        if (mTriggered) {
            DeactivateSystem();
            mTriggered = false;
        }
    }

    Core::TArray<Core::FString> Engine::UBoneParticleComponent::GetAvailableBoneNames() const {
        Core::TArray<Core::FString> Names{};
        const Engine::USkeletalMeshComponent* Mesh{FindTargetMesh()};
        const Asset::USkeleton* Skeleton{Mesh != nullptr ? Mesh->GetSkeleton() : nullptr};

        if (Skeleton == nullptr) {
            return Names;
        }

        for (const auto& Bone : Skeleton->GetBones()) {
            Names.emplace_back(Bone.GetName());
        }

        return Names;
    }

    void Engine::UBoneParticleComponent::Tick(float DeltaTime) {
        // 노티파이를 기다리며 남은 파티클도 없으면 본을 읽지 않습니다. 본을 읽으면 화면 밖에서 미룬 포즈 계산이 돌기 때문입니다.
        if (!IsNotifyDriven() || mPendingTrigger || mTriggered || GetActiveParticleCount() > 0) {
            FollowBone();
        }

        if (mPendingTrigger) {
            // 옮긴 뒤에 시작해야 첫 Burst가 본 위치에서 생깁니다.
            mPendingTrigger = false;
            mTriggered = true;
            mTriggerElapsed = {};
            ActivateSystem(true);
        }

        const CoreUObject::TObjectRef<Engine::UBoneParticleComponent> Self{this};

        Engine::UParticleSystemComponent::Tick(DeltaTime);

        // 파티클 이벤트를 받은 게임 코드가 이 컴포넌트를 파괴했을 수 있습니다.
        if (Self.Get() == nullptr || !mTriggered) {
            return;
        }

        mTriggerElapsed += Core::FTime::FromBase(DeltaTime);

        if (mNotifyDuration > Core::FTime{} && mTriggerElapsed >= mNotifyDuration) {
            DeactivateSystem();
            mTriggered = false;
        } else if (HasCompleted()) {
            mTriggered = false;
        }
    }

    void Engine::UBoneParticleComponent::RegisterComponent(Engine::UWorld* World) {
        Engine::UParticleSystemComponent::RegisterComponent(World);

        if (Engine::AActor* Owner{GetOwner()}; Owner != nullptr && IsRegistered() && mNotifyHandle == 0) {
            mNotifyHandle = Owner->GetOnAnimNotify().AddDynamic(this, &Engine::UBoneParticleComponent::HandleAnimNotify);
        }
    }

    void Engine::UBoneParticleComponent::UnregisterComponent() {
        if (Engine::AActor* Owner{GetOwner()}; Owner != nullptr && mNotifyHandle != 0) {
            Owner->GetOnAnimNotify().Remove(mNotifyHandle);
        }

        mNotifyHandle = 0;
        mPendingTrigger = false;
        mTriggered = false;
        Engine::UParticleSystemComponent::UnregisterComponent();
    }

    bool Engine::UBoneParticleComponent::ShouldActivateOnRestart() const {
        return !IsNotifyDriven() && Engine::UParticleSystemComponent::ShouldActivateOnRestart();
    }

    bool Engine::UBoneParticleComponent::IsNotifyDriven() const {
        const Engine::UWorld* World{GetWorld()};

        return mActivation == Engine::EBoneParticleActivation::AnimNotify && World != nullptr && (World->GetWorldType() == Engine::EWorldType::Game || World->GetWorldType() == Engine::EWorldType::PIE);
    }

    Engine::USkeletalMeshComponent* Engine::UBoneParticleComponent::FindTargetMesh() const {
        auto* Parent{GetAttachParent()};

        if (auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(Parent)}) {
            return Mesh;
        }

        if (mBoneName.empty() && Parent != nullptr && Parent->IsA<Engine::UStaticMeshComponent>()) {
            return nullptr;
        }

        const Engine::AActor* Owner{GetOwner()};

        if (Owner == nullptr) {
            return nullptr;
        }

        if (auto* Root{CoreUObject::Cast<Engine::USkeletalMeshComponent>(Owner->GetRootComponent())}) {
            return Root;
        }

        for (const auto& Component : Owner->GetComponents()) {
            if (auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(Component.get())}) {
                return Mesh;
            }
        }

        return nullptr;
    }

    void Engine::UBoneParticleComponent::FollowBone() {
        const Engine::AActor* Owner{GetOwner()};
        const Engine::USkeletalMeshComponent* Mesh{FindTargetMesh()};

        if (Owner == nullptr || Mesh == nullptr || Owner->GetRootComponent() == this) {
            return;
        }

        const FTransform& Character{Mesh->GetTransform()};
        FTransform Anchor{Character};

        if (!mBoneName.empty()) {
            const Index_t Bone{FindBone(*Mesh, mBoneName)};

            if (Bone == InvalidIndex || !Mesh->GetBoneWorldTransform(Bone, Anchor)) {
                return;
            }
        }

        const FQuat Basis{mFollowBoneRotation ? Anchor.mRotation : Character.mRotation};
        FTransform Offset{};

        Offset.SetRotator(mRotationOffset);

        // 본의 스케일은 임포트 단위에 따라 크게 다를 수 있어 쓰지 않습니다. 오프셋은 항상 m이고 크기는 이 컴포넌트의 것입니다.
        const FTransform Target{Anchor.mLocation + Basis.RotateVector(mLocationOffset), (Basis * Offset.mRotation).Normalized(), GetTransform().mScale};

        SetTransform(Target);
    }

    void Engine::UBoneParticleComponent::HandleAnimNotify(const Core::FString& NotifyName) {
        if (!IsNotifyDriven()) {
            return;
        }

        if (!mStopNotifyName.empty() && NotifyName == mStopNotifyName) {
            Stop();
        }

        if (!mNotifyName.empty() && NotifyName == mNotifyName) {
            Trigger();
        }
    }

}
