#include "FLuaRuntime.h"

#include "Core/Literals/UnitLiterals.h"
#include "Core/Math/FBox.h"
#include "Core/Math/FRotator.h"
#include "Core/Math/FQuat.h"
#include "Core/Math/FTransform.h"
#include "Core/Math/MathUtility.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/FReflectionRegistry.h"
#include "Engine/AActor.h"
#include "Engine/ACharacter.h"
#include "Engine/AGameMode.h"
#include "Engine/AHUD.h"
#include "Engine/AParticleSystemActor.h"
#include "Engine/APlayerController.h"
#include "Engine/AStaticMeshActor.h"
#include "Engine/UGameInstance.h"
#include "Engine/Component/UActorComponent.h"
#include "Engine/Component/UBillboardTextComponent.h"
#include "Engine/Component/UCameraComponent.h"
#include "Engine/Component/UParticleSystemComponent.h"
#include "Engine/Component/UPathFollowingComponent.h"
#include "Engine/Component/UPrimitiveComponent.h"
#include "Engine/Component/UProjectileMovementComponent.h"
#include "Engine/Component/USimpleVehicleMovementComponent.h"
#include "Engine/Component/USkeletalMeshComponent.h"
#include "Engine/Component/UStaticMeshComponent.h"
#include "Engine/Component/UVehicleMovementComponent.h"
#include "Engine/FWorldHit.h"
#include "Engine/MeshPicking.h"
#include "Core/Math/FRay.h"
#include "Engine/Navigation/UNavigationSystem.h"
#include "Engine/UWorld.h"
#include "Engine/Component/UParticleSystemComponent.h"
#include "Engine/Audio/FSoundPlayer.h"
#include "Engine/ULevel.h"
#include "PhysicsRuntime/FPhysicsRuntime.h"
#include "PhysicsRuntime/FVehicleManager.h"

#include "Asset/FAssetManager.h"
#include "Core/FilePath.h"

#include <PxMaterial.h>
#include <PxPhysics.h>
#include <PxRigidActor.h>
#include <PxShape.h>

#include <cmath>
#include <algorithm>
#include <filesystem>
#include <iostream>
#include <limits>
#include <string>
#include <tuple>

// 배경 음악은 Windows에 기본으로 있는 MCI로 재생합니다(mp3, wav 지원). windows.h 매크로가 다른 코드와 부딪히지 않도록 함수 하나만 선언합니다.
struct HWND__;
extern "C" __declspec(dllimport) unsigned long __stdcall mciSendStringW(const wchar_t* Command, wchar_t* ReturnString, unsigned int ReturnLength, HWND__* Callback);
#pragma comment(lib, "winmm.lib")

using namespace Engine;
using namespace Core::Literals;

namespace {

    bool SendMusicCommand(const std::wstring& Command) {
        return mciSendStringW(Command.c_str(), nullptr, 0, nullptr) == 0;
    }

    void SetMusicVolume(float Volume) {
        // MCI 음량은 0~1000입니다.
        SendMusicCommand(L"setaudio macaw_bgm volume to " + std::to_wstring(static_cast<int>(std::clamp(Volume, 0.0f, 1.0f) * 1000.0f)));
    }

    Engine::UActorComponent* FindComponent(const Engine::AActor& Actor, const CoreUObject::UClass* Class) {
        for (const auto& Component : Actor.GetComponents()) {
            if (Component->IsA(Class)) {
                return Component.get();
            }
        }
        return nullptr;
    }

    sol::object ReadLuaProperty(const CoreUObject::UObject& Target, const Core::FString& Name, sol::this_state State) {
        const auto* Property{Target.GetClass()->FindClassProperty(Name)};
        if (Property != nullptr && Property->GetMetaData("LuaReadable") == "true") {
            const auto Value{Property->ReadValue(&Target)};
            if (const auto* Flag{std::get_if<bool>(&Value)}) {
                return sol::make_object(State, *Flag);
            }
            if (const auto* Integer{std::get_if<Int32>(&Value)}) {
                return sol::make_object(State, *Integer);
            }
            if (const auto* Number{std::get_if<float>(&Value)}) {
                return sol::make_object(State, *Number);
            }
            if (const auto* Text{std::get_if<Core::FString>(&Value)}) {
                return sol::make_object(State, *Text);
            }
        }
        return sol::make_object(State, sol::nil);
    }

    bool WriteLuaProperty(CoreUObject::UObject& Target, const Core::FString& Name, CoreUObject::EPropertyType Type, const CoreUObject::FPropertyValue& Value) {
        const auto* Property{Target.GetClass()->FindProperty(Name)};
        return Property != nullptr && Property->GetType() == Type && Property->GetMetaData("LuaWritable") == "true"
            && Property->WriteValue(&Target, Value);
    }

    Engine::UProjectileMovementComponent& ResolveMovement(const Engine::AActor& Actor) {
        if (auto* Movement{static_cast<Engine::UProjectileMovementComponent*>(FindComponent(Actor, Engine::UProjectileMovementComponent::StaticClass()))}) {
            return *Movement;
        }
        throw sol::error{"Actor needs a Projectile Movement component for Velocity"};
    }

    physx::PxShape* GetSinglePhysicsShape(const Engine::UPrimitiveComponent* Component) {
        const auto* Body{Component != nullptr ? Component->GetBodyInstance().GetPxRigidActor() : nullptr};
        physx::PxShape* Shape{};
        return Body != nullptr && Body->getNbShapes() == 1 && Body->getShapes(&Shape, 1) == 1 ? Shape : nullptr;
    }

}

void Engine::StopLuaMusic() {
    SendMusicCommand(L"close macaw_bgm");
}

AActor& FLuaRuntime::FActorRef::Resolve() const {
    auto* Actor{mActor.Get()};
    if (Actor == nullptr || Actor->IsPendingDestroy()) {
        throw sol::error{"Actor is no longer valid"};
    }
    return *Actor;
}

FLuaRuntime::FLuaComponentRef::FLuaComponentRef(UActorComponent* Component)
    : mComponent(CoreUObject::MakeObjectRef(Component)) {
}

UActorComponent* FLuaRuntime::FLuaComponentRef::Get() const {
    auto* Component{mComponent.Get()};
    const auto* Owner{Component != nullptr ? Component->GetOwner() : nullptr};
    return Owner != nullptr && !Owner->IsPendingDestroy() ? Component : nullptr;
}

UActorComponent& FLuaRuntime::FLuaComponentRef::Resolve() const {
    auto* Component{Get()};
    if (Component == nullptr) {
        throw sol::error{"Component is no longer valid"};
    }
    return *Component;
}

void FLuaRuntime::RegisterBindings(sol::state_view Lua) {
    auto Vector{Lua.new_usertype<FVector>("Vector", sol::constructors<FVector(), FVector(float, float, float)>())};
    Vector["x"] = &FVector::x;
    Vector["y"] = &FVector::y;
    Vector["z"] = &FVector::z;
    Vector["Length"] = &FVector::Length;
    Vector["LengthSquared"] = &FVector::LengthSquared;
    Vector["Normalized"] = &FVector::Normalized;
    Vector[sol::meta_function::addition] = [](const FVector& Left, const FVector& Right) {
        return Left + Right;
    };
    Vector[sol::meta_function::subtraction] = [](const FVector& Left, const FVector& Right) {
        return Left - Right;
    };
    Vector[sol::meta_function::multiplication] = sol::overload([](const FVector& Value, float Scalar) {
        return Value * Scalar;
    }, [](float Scalar, const FVector& Value) {
        return Value * Scalar;
    });

    auto Rotator{Lua.new_usertype<FRotator>("Rotator", sol::constructors<FRotator(), FRotator(float, float, float)>())};
    Rotator["Pitch"] = &FRotator::pitch;
    Rotator["Yaw"] = &FRotator::yaw;
    Rotator["Roll"] = &FRotator::roll;

    auto Quat{Lua.new_usertype<FQuat>("Quat", sol::constructors<FQuat(), FQuat(const FVector&, float)>())};
    Quat["Normalized"] = &FQuat::Normalized;
    Quat["RotateVector"] = &FQuat::RotateVector;
    Quat[sol::meta_function::multiplication] = [](const FQuat& Left, const FQuat& Right) {
        return Left * Right;
    };

    auto Transform{Lua.new_usertype<FTransform>("Transform", sol::constructors<FTransform()>())};
    Transform["Location"] = &FTransform::mLocation;
    Transform["Rotation"] = &FTransform::mRotation;
    Transform["Scale"] = &FTransform::mScale;
    Transform["GetRotator"] = &FTransform::GetRotator;
    Transform["SetRotator"] = &FTransform::SetRotator;

    Lua.new_enum<Engine::EDepthOfFieldApertureShape>("DepthOfFieldApertureShape", {
        {"Circle", Engine::EDepthOfFieldApertureShape::Circle},
        {"Pentagon", Engine::EDepthOfFieldApertureShape::Pentagon},
        {"Hexagon", Engine::EDepthOfFieldApertureShape::Hexagon}
    });

    // 액터·컴포넌트에 지정할 수 있는 그룹만 노출합니다. 내부 경계 그룹은 SetTickGroup이 거부합니다.
    Lua.new_enum<Engine::ETickingGroup>("TickGroup", {
        {"PrePhysics", Engine::ETickingGroup::PrePhysics},
        {"DuringPhysics", Engine::ETickingGroup::DuringPhysics},
        {"PostPhysics", Engine::ETickingGroup::PostPhysics},
        {"PostUpdateWork", Engine::ETickingGroup::PostUpdateWork}
    });

    Lua.new_enum<Engine::EPathFollowingStatus>("PathFollowingStatus", {
        {"Idle", Engine::EPathFollowingStatus::Idle},
        {"Moving", Engine::EPathFollowingStatus::Moving},
        {"Arrived", Engine::EPathFollowingStatus::Arrived},
        {"Blocked", Engine::EPathFollowingStatus::Blocked}
    });

    auto DepthOfField{Lua.new_usertype<Engine::FDepthOfFieldSettings>("DepthOfFieldSettings", sol::constructors<Engine::FDepthOfFieldSettings()>())};
    DepthOfField["Enabled"] = &Engine::FDepthOfFieldSettings::mEnabled;
    DepthOfField["FocalDistance"] = sol::property([](const Engine::FDepthOfFieldSettings& Settings) {
        return Settings.mFocalDistance.GetBase();
    }, [](Engine::FDepthOfFieldSettings& Settings, float Meters) {
        Settings.mFocalDistance = Core::FLength::FromBase(Meters);
    });
    DepthOfField["MaxBlurRadius"] = &Engine::FDepthOfFieldSettings::mMaxBlurRadius;
    DepthOfField["FStop"] = &Engine::FDepthOfFieldSettings::mFStop;
    DepthOfField["ApertureShape"] = &Engine::FDepthOfFieldSettings::mApertureShape;
    DepthOfField["NearBlur"] = &Engine::FDepthOfFieldSettings::mNearBlur;
    DepthOfField["FarBlur"] = &Engine::FDepthOfFieldSettings::mFarBlur;

    auto Hit{Lua.new_usertype<Engine::FHitResult>("HitResult", sol::no_constructor)};
    Hit["BlockingHit"] = sol::readonly(&Engine::FHitResult::mBlockingHit);
    Hit["ImpactPoint"] = sol::readonly(&Engine::FHitResult::mImpactPoint);
    Hit["Normal"] = sol::readonly(&Engine::FHitResult::mNormal);
    Hit["Time"] = sol::readonly(&Engine::FHitResult::mTime);
    Hit["Distance"] = sol::property([](const Engine::FHitResult& Value) {
        return Value.mDistance.GetBase();
    });
    Hit["Location"] = sol::readonly(&Engine::FHitResult::mLocation);
    Hit["ImpactNormal"] = sol::readonly(&Engine::FHitResult::mImpactNormal);
    Hit["StartPenetrating"] = sol::readonly(&Engine::FHitResult::mStartPenetrating);
    Hit["PenetrationDepth"] = sol::property([](const Engine::FHitResult& Value) {
        return Value.mPenetrationDepth.GetBase();
    });
    Hit["SurfaceFriction"] = sol::property([](const Engine::FHitResult& Value) -> sol::optional<float> {
        const auto* Shape{GetSinglePhysicsShape(Value.GetComponent())};
        physx::PxMaterial* Material{};
        if (Shape != nullptr && Shape->getMaterials(&Material, 1) == 1 && Material != nullptr) {
            return Material->getDynamicFriction();
        }
        return sol::nullopt;
    });

    auto RaycastHit{Lua.new_usertype<Engine::FWorldHit>("RaycastHit", sol::no_constructor)};
    RaycastHit["IsHit"] = sol::property([](const Engine::FWorldHit& Value) {
        return Value.mActor.Get() != nullptr;
    });
    RaycastHit["Actor"] = sol::property([](const Engine::FWorldHit& Value) -> sol::optional<FActorRef> {
        auto* Target{Value.mActor.Get()};
        if (Target == nullptr || Target->IsPendingDestroy()) {
            return sol::nullopt;
        }

        return FActorRef{Value.mActor};
    });
    RaycastHit["Position"] = sol::readonly(&Engine::FWorldHit::mPosition);
    RaycastHit["Distance"] = sol::property([](const Engine::FWorldHit& Value) {
        return Value.mDistance.GetBase();
    });

    auto Component{Lua.new_usertype<FLuaComponentRef>("Component", sol::no_constructor)};
    Component["IsValid"] = [](const FLuaComponentRef& Ref) {
        return Ref.Get() != nullptr;
    };
    Component["SetBoolProperty"] = [](const FLuaComponentRef& Ref, const Core::FString& Name, bool Value) {
        return WriteLuaProperty(Ref.Resolve(), Name, CoreUObject::EPropertyType::Boolean, Value);
    };
    Component["GetProperty"] = [](const FLuaComponentRef& Ref, const Core::FString& Name, sol::this_state State) {
        return ReadLuaProperty(Ref.Resolve(), Name, State);
    };
    Component["SetActorProperty"] = [](const FLuaComponentRef& Ref, const Core::FString& Name, const FActorRef& Actor) {
        return WriteLuaProperty(Ref.Resolve(), Name, CoreUObject::EPropertyType::ObjectReference, CoreUObject::FObjectReference{Actor.mActor});
    };
    Component["SetVectorProperty"] = [](const FLuaComponentRef& Ref, const Core::FString& Name, const FVector& Value) {
        return Value.IsFinite() && WriteLuaProperty(Ref.Resolve(), Name, CoreUObject::EPropertyType::Vector, Value);
    };
    Component["Name"] = sol::property([](const FLuaComponentRef& Ref) {
        return Ref.Resolve().GetName();
    });
    Component["Owner"] = sol::property([](const FLuaComponentRef& Ref) {
        return FActorRef{CoreUObject::MakeObjectRef(Ref.Resolve().GetOwner())};
    });
    Component["GetTickGroup"] = [](const FLuaComponentRef& Ref) {
        return Ref.Resolve().GetTickGroup();
    };
    // 변경은 다음 프레임 배치부터 적용됩니다.
    Component["SetTickGroup"] = [](const FLuaComponentRef& Ref, Engine::ETickingGroup Group) {
        return Ref.Resolve().SetTickGroup(Group);
    };
    Component["RequestPathMove"] = [](const FLuaComponentRef& Ref, const FVector& Goal) {
        Engine::UPathFollowingComponent* PathFollowing{CoreUObject::Cast<Engine::UPathFollowingComponent>(&Ref.Resolve())};
        Engine::ACharacter* Character{PathFollowing != nullptr ? CoreUObject::Cast<Engine::ACharacter>(PathFollowing->GetOwner()) : nullptr};
        return Character != nullptr && Goal.IsFinite() && PathFollowing->RequestMove(*Character, Goal);
    };
    Component["AdvancePathMove"] = [](const FLuaComponentRef& Ref, float DeltaTime) {
        Engine::UPathFollowingComponent* PathFollowing{CoreUObject::Cast<Engine::UPathFollowingComponent>(&Ref.Resolve())};
        Engine::ACharacter* Character{PathFollowing != nullptr ? CoreUObject::Cast<Engine::ACharacter>(PathFollowing->GetOwner()) : nullptr};
        return Character != nullptr ? PathFollowing->Advance(*Character, DeltaTime) : Engine::EPathFollowingStatus::Idle;
    };
    Component["CancelPathMove"] = [](const FLuaComponentRef& Ref) {
        if (Engine::UPathFollowingComponent* PathFollowing{CoreUObject::Cast<Engine::UPathFollowingComponent>(&Ref.Resolve())}) {
            PathFollowing->CancelMove();
        }
    };
    Component["SetAnimGraphFloat"] =[](const FLuaComponentRef& Ref, const Core::FString& Name, float Value) {
        auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};
        return Mesh != nullptr && Mesh->SetAnimGraphFloat(Name, Value);
    };
    Component["SetAnimGraphBool"] = [](const FLuaComponentRef& Ref, const Core::FString& Name, bool Value) {
        auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};
        return Mesh != nullptr && Mesh->SetAnimGraphBool(Name, Value);
    };
    Component["RestartAnimGraphPlayer"] = [](const FLuaComponentRef& Ref, const Core::FString& Name) {
        auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};
        return Mesh != nullptr && Mesh->RestartAnimGraphPlayer(Name);
    };
    Component["IsAnimGraphPlayerFinished"] = [](const FLuaComponentRef& Ref, const Core::FString& Name) {
        const auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};
        return Mesh != nullptr && Mesh->IsAnimGraphPlayerFinished(Name);
    };
    Component["GetDepthOfFieldSettings"] = [](const FLuaComponentRef& Ref) -> sol::optional<Engine::FDepthOfFieldSettings> {
        if (const auto* Camera{CoreUObject::Cast<Engine::UCameraComponent>(&Ref.Resolve())}) {
            return Camera->GetDepthOfFieldSettings();
        }

        return sol::nullopt;
    };
    Component["SetDepthOfFieldSettings"] = [](const FLuaComponentRef& Ref, const Engine::FDepthOfFieldSettings& Settings) {
        auto* Camera{CoreUObject::Cast<Engine::UCameraComponent>(&Ref.Resolve())};
        return Camera != nullptr && Camera->SetDepthOfFieldSettings(Settings);
    };
    Component["SetDepthOfFieldFocalDistance"] = [](const FLuaComponentRef& Ref, float Distance) {
        auto* Camera{CoreUObject::Cast<Engine::UCameraComponent>(&Ref.Resolve())};
        return Camera != nullptr && Camera->SetDepthOfFieldFocalDistance(Core::FLength::FromBase(Distance));
    };
    // 렌즈 값은 mm 단위로 주고받습니다. 카메라 컴포넌트가 아니면 nil 또는 false를 반환합니다.
    Component["GetFocalLength"] = [](const FLuaComponentRef& Ref) -> sol::optional<float> {
        if (const auto* Camera{CoreUObject::Cast<Engine::UCameraComponent>(&Ref.Resolve())}) {
            return Camera->GetFocalLength().GetBase() * 1000.0f;
        }

        return sol::nullopt;
    };
    Component["SetFocalLength"] = [](const FLuaComponentRef& Ref, float Millimeters) {
        auto* Camera{CoreUObject::Cast<Engine::UCameraComponent>(&Ref.Resolve())};
        return Camera != nullptr && Camera->SetFocalLength(Core::FLength::FromBase(Millimeters * 0.001f));
    };
    Component["GetSensorHeight"] = [](const FLuaComponentRef& Ref) -> sol::optional<float> {
        if (const auto* Camera{CoreUObject::Cast<Engine::UCameraComponent>(&Ref.Resolve())}) {
            return Camera->GetSensorHeight().GetBase() * 1000.0f;
        }

        return sol::nullopt;
    };
    Component["SetSensorHeight"] = [](const FLuaComponentRef& Ref, float Millimeters) {
        auto* Camera{CoreUObject::Cast<Engine::UCameraComponent>(&Ref.Resolve())};
        return Camera != nullptr && Camera->SetSensorHeight(Core::FLength::FromBase(Millimeters * 0.001f));
    };
    Component["SetUseFieldOfView"] = [](const FLuaComponentRef& Ref, bool UseFieldOfView) {
        auto* Camera{CoreUObject::Cast<Engine::UCameraComponent>(&Ref.Resolve())};
        return Camera != nullptr && Camera->SetUseFieldOfView(UseFieldOfView);
    };
    Component["SetDriveTorque"] = [](const FLuaComponentRef& Ref, float Torque, Uint32 WheelIndex) {
        auto* Movement{CoreUObject::Cast<Engine::USimpleVehicleMovementComponent>(&Ref.Resolve())};
        return Movement != nullptr && Movement->SetDriveTorque(Torque * 1_Nm, WheelIndex);
    };
    Component["SetBrakeTorque"] = [](const FLuaComponentRef& Ref, float Torque, Uint32 WheelIndex) {
        auto* Movement{CoreUObject::Cast<Engine::USimpleVehicleMovementComponent>(&Ref.Resolve())};
        return Movement != nullptr && Movement->SetBrakeTorque(Torque * 1_Nm, WheelIndex);
    };
    Component["SetSteerAngle"] = [](const FLuaComponentRef& Ref, float AngleDegrees, Uint32 WheelIndex) {
        auto* Movement{CoreUObject::Cast<Engine::USimpleVehicleMovementComponent>(&Ref.Resolve())};
        return Movement != nullptr && Movement->SetSteerAngle(AngleDegrees * 1_deg, WheelIndex);
    };
    Component["SetDriveInput"] = [](const FLuaComponentRef& Ref, float Throttle, float Brake, float Steering) {
        auto* Movement{CoreUObject::Cast<Engine::UVehicleMovementComponent>(&Ref.Resolve())};
        return Movement != nullptr && Movement->SetDriveInput(Throttle, Brake, Steering);
    };
    Component["ResetDrive"] = [](const FLuaComponentRef& Ref) {
        auto* Movement{CoreUObject::Cast<Engine::UVehicleMovementComponent>(&Ref.Resolve())};
        return Movement != nullptr && Movement->ResetDrive();
    };
    Component["SetWheelMesh"] = [](const FLuaComponentRef& Ref, Uint32 WheelIndex, sol::optional<FLuaComponentRef> MeshRef) {
        auto* Movement{CoreUObject::Cast<Engine::UVehicleMovementComponent>(&Ref.Resolve())};
        auto* Mesh{MeshRef ? CoreUObject::Cast<Engine::UStaticMeshComponent>(&MeshRef->Resolve()) : nullptr};

        // nil은 연결 해제이고, 스태틱 메시가 아닌 컴포넌트는 거부합니다.
        return Movement != nullptr && (!MeshRef || Mesh != nullptr) && Movement->SetWheelMesh(WheelIndex, Mesh);
    };
    Component["SetWheelSkeletalMesh"] = [](const FLuaComponentRef& Ref, sol::optional<FLuaComponentRef> MeshRef) {
        auto* Movement{CoreUObject::Cast<Engine::UVehicleMovementComponent>(&Ref.Resolve())};
        auto* Mesh{MeshRef ? CoreUObject::Cast<Engine::USkeletalMeshComponent>(&MeshRef->Resolve()) : nullptr};

        return Movement != nullptr && (!MeshRef || Mesh != nullptr) && Movement->SetWheelSkeletalMesh(Mesh);
    };
    Component["SetWheelBone"] = [](const FLuaComponentRef& Ref, Uint32 WheelIndex, sol::optional<Core::FString> BoneName) {
        auto* Movement{CoreUObject::Cast<Engine::UVehicleMovementComponent>(&Ref.Resolve())};

        return Movement != nullptr && Movement->SetWheelBone(WheelIndex, BoneName.value_or(Core::FString{}));
    };
    // 차종 교체용입니다. 바퀴 수와 서스펜션 값은 유지하고 위치·반지름·폭만 바꾸며, 값이 바뀌면 차량을 다시 등록합니다.
    Component["SetWheelGeometry"] = [](const FLuaComponentRef& Ref, const sol::table& Wheels) {
        auto* Movement{CoreUObject::Cast<Engine::UVehicleMovementComponent>(&Ref.Resolve())};
        if (Movement == nullptr || Wheels.size() != Movement->GetWheelSettings().size()) {
            return false;
        }

        auto Settings{Movement->GetWheelSettings()};
        for (Index_t Index{}; Index < Settings.size(); ++Index) {
            const auto Wheel{Wheels.get<sol::optional<sol::table>>(Index + 1)};
            if (!Wheel) {
                return false;
            }

            const auto Offset{Wheel->get<sol::optional<FVector>>("Offset")};
            const auto Radius{Wheel->get<sol::optional<float>>("Radius")};
            const auto Width{Wheel->get<sol::optional<float>>("Width")};
            if (!Offset || !Radius || !Width || !Offset->IsFinite()) {
                return false;
            }

            Settings[Index].mCenterOffset = *Offset;
            Settings[Index].mRadius = Core::FLength::FromBase(*Radius);
            Settings[Index].mWidth = Core::FLength::FromBase(*Width);
        }

        return Movement->SetWheelSettings(Settings);
    };
    // 스켈레톤을 먼저 바꿔 새 메시가 이전 스켈레톤과 짝지어진 포즈를 거치지 않게 합니다.
    Component["SetSkeletalMesh"] = [](const FLuaComponentRef& Ref, const Core::FString& MeshPath, const Core::FString& SkeletonPath) {
        auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};

        return Mesh != nullptr && Mesh->SetSkeletonPath(SkeletonPath) && Mesh->SetMeshPath(MeshPath) && Mesh->GetSkeletalMesh() != nullptr && Mesh->GetSkeleton() != nullptr;
    };
    Component["RestartParticles"] = [](const FLuaComponentRef& Ref) {
        if (auto* Particles = CoreUObject::Cast<Engine::UParticleSystemComponent>(&Ref.Resolve())) {
            Particles->ActivateSystem(true);
            return true;
        }
        return false;
    };
    Component["SetSkeletalCollisionEnabled"] = [](const FLuaComponentRef& Ref, bool Enabled) {
        auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};
        if (Mesh == nullptr) {
            return false;
        }

        Mesh->SetCollisionEnabled(Enabled);
        return true;
    };
    Component["SetStaticMeshCollisionEnabled"] = [](const FLuaComponentRef& Ref, bool Enabled) {
        auto* Mesh{CoreUObject::Cast<Engine::UStaticMeshComponent>(&Ref.Resolve())};
        if (Mesh == nullptr) {
            return false;
        }

        Mesh->SetCollisionEnabled(Enabled);
        return true;
    };
    Component["GetBoneWorldLocation"] = [](const FLuaComponentRef& Ref, const Core::FString& BoneName) -> sol::optional<FVector> {
        const auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};
        FTransform Transform{};
        if (Mesh != nullptr && Mesh->GetBoneWorldTransform(Mesh->GetBoneIndex(BoneName), Transform)) {
            return Transform.mLocation;
        }
        return sol::nullopt;
    };
    Component["GetDriveState"] = [](const FLuaComponentRef& Ref) {
        const auto* Movement{CoreUObject::Cast<Engine::UVehicleMovementComponent>(&Ref.Resolve())};
        return Movement != nullptr ? std::tuple{Movement->GetCurrentGear(), Movement->GetForwardSpeed().GetBase()} : std::tuple{Int32{}, 0.0f};
    };
    Component["SetText"] = [](const FLuaComponentRef& Ref, const Core::FString& Text) {
        auto* Billboard{CoreUObject::Cast<Engine::UBillboardTextComponent>(&Ref.Resolve())};
        return Billboard != nullptr && Billboard->SetText(Text);
    };
    Component["SetVehicleDrivable"] = [](const FLuaComponentRef& Ref, bool Drivable) {
        const auto* Primitive{CoreUObject::Cast<Engine::UPrimitiveComponent>(&Ref.Resolve())};
        auto* Body{Primitive != nullptr ? Primitive->GetBodyInstance().GetPxRigidActor() : nullptr};
        const auto Count{Body != nullptr ? Body->getNbShapes() : 0u};

        for (physx::PxU32 Index{}; Index < Count; ++Index) {
            physx::PxShape* Shape{};
            if (Body->getShapes(&Shape, 1, Index) == 1) {
                PhysicsRuntime::FVehicleManager::SetDrivableSurface(*Shape, Drivable);
            }
        }

        return Count != 0;
    };
    Component["SetPhysicsVelocity"] = [](const FLuaComponentRef& Ref, const FVector& Linear, const FVector& Angular) {
        auto* Primitive{CoreUObject::Cast<Engine::UPrimitiveComponent>(&Ref.Resolve())};
        return Primitive != nullptr && Linear.IsFinite() && Angular.IsFinite() &&
               Primitive->SetPhysicsLinearVelocity(Linear) && Primitive->SetPhysicsAngularVelocity(Angular);
    };
    Component["GetPhysicsVelocity"] = [](const FLuaComponentRef& Ref) -> std::tuple<sol::optional<FVector>, sol::optional<FVector>> {
        const auto* Primitive{CoreUObject::Cast<Engine::UPrimitiveComponent>(&Ref.Resolve())};
        if (Primitive == nullptr || !Primitive->IsSimulatingPhysics()) {
            return {};
        }

        return {Primitive->GetPhysicsLinearVelocity(), Primitive->GetPhysicsAngularVelocity()};
    };
    Component["GetWorldBounds"] = [](const FLuaComponentRef& Ref) -> std::tuple<sol::optional<FVector>, sol::optional<FVector>> {
        const auto* Primitive{CoreUObject::Cast<Engine::UPrimitiveComponent>(&Ref.Resolve())};
        if (Primitive == nullptr) {
            return {};
        }

        const FBox Bounds{Primitive->GetWorldBounds()};
        return {Bounds.mMinimum, Bounds.mMaximum};
    };
    Component["SetPhysicsFriction"] = [](const FLuaComponentRef& Ref, float StaticFriction, float DynamicFriction) {
        auto& Target{Ref.Resolve()};
        auto* Shape{GetSinglePhysicsShape(CoreUObject::Cast<Engine::UPrimitiveComponent>(&Target))};
        auto* World{Target.GetWorld()};
        auto* Runtime{World != nullptr ? World->GetPhysicsRuntime() : nullptr};
        auto* Physics{Runtime != nullptr ? Runtime->GetPhysics() : nullptr};
        if (Shape == nullptr || Physics == nullptr || !std::isfinite(StaticFriction) || !std::isfinite(DynamicFriction) || DynamicFriction < 0.0f || StaticFriction < DynamicFriction) {
            return false;
        }

        auto* Material{Physics->createMaterial(StaticFriction, DynamicFriction, 0.0f)};
        if (Material == nullptr) {
            return false;
        }

        Material->setFrictionCombineMode(physx::PxCombineMode::eMIN);
        Shape->setMaterials(&Material, 1);
        Material->release();
        return true;
    };
    Component["AddForce"] = [](const FLuaComponentRef& Ref, const FVector& Force) {
        auto* Primitive{CoreUObject::Cast<Engine::UPrimitiveComponent>(&Ref.Resolve())};
        return Primitive != nullptr && Primitive->IsSimulatingPhysics() && Force.IsFinite() && Primitive->AddForce(Force);
    };
    Component["SetSimulatePhysics"] = [](const FLuaComponentRef& Ref, bool Simulate) {
        auto* Primitive{CoreUObject::Cast<Engine::UPrimitiveComponent>(&Ref.Resolve())};
        if (Primitive == nullptr) {
            return false;
        }

        Primitive->SetSimulatePhysics(Simulate);
        return true;
    };
    Component["SetBodySimulatePhysics"] = [](const FLuaComponentRef& Ref, const Core::FString& BoneName, bool Simulate) {
        auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};
        return Mesh != nullptr && Mesh->SetBodySimulatePhysics(BoneName, Simulate);
    };
    Component["SetAllBodiesBelowSimulatePhysics"] = [](const FLuaComponentRef& Ref, const Core::FString& BoneName, bool Simulate, sol::optional<bool> IncludeSelf) {
        auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};
        return Mesh != nullptr && Mesh->SetAllBodiesBelowSimulatePhysics(BoneName, Simulate, IncludeSelf.value_or(true));
    };
    Component["IsBodySimulatingPhysics"] = [](const FLuaComponentRef& Ref, const Core::FString& BoneName) {
        const auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};
        return Mesh != nullptr && Mesh->IsBodySimulatingPhysics(BoneName);
    };
    Component["SetBodyPhysicsBlendWeight"] = [](const FLuaComponentRef& Ref, const Core::FString& BoneName, float Weight) {
        auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};
        return Mesh != nullptr && Mesh->SetBodyPhysicsBlendWeight(BoneName, Weight);
    };
    Component["SetAllBodiesBelowPhysicsBlendWeight"] = [](const FLuaComponentRef& Ref, const Core::FString& BoneName, float Weight, sol::optional<bool> IncludeSelf) {
        auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};
        return Mesh != nullptr && Mesh->SetAllBodiesBelowPhysicsBlendWeight(BoneName, Weight, IncludeSelf.value_or(true));
    };
    Component["AddImpulseToBody"] = [](const FLuaComponentRef& Ref, const Core::FString& BoneName, const FVector& Impulse, sol::optional<bool> VelocityChange) {
        auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};
        return Mesh != nullptr && Mesh->AddImpulseToBody(BoneName, Impulse, VelocityChange.value_or(false));
    };
    Component["AddImpulseAtLocationToBody"] = [](const FLuaComponentRef& Ref, const Core::FString& BoneName, const FVector& Impulse, const FVector& Location) {
        auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(&Ref.Resolve())};
        return Mesh != nullptr && Mesh->AddImpulseAtLocationToBody(BoneName, Impulse, Location);
    };
    Component["SetHiddenInGame"] = [](const FLuaComponentRef& Ref, bool Hidden) {
        auto* Primitive{CoreUObject::Cast<Engine::UPrimitiveComponent>(&Ref.Resolve())};
        if (Primitive == nullptr) {
            return false;
        }

        Primitive->SetHiddenInGame(Hidden);
        return true;
    };
    // 이 컴포넌트의 스케일만 바꿉니다. Actor:SetActorTransform과 달리 다른 컴포넌트에 비율을 전파하지 않으며,
    // 물리 바디가 있으면 새 크기로 다시 만듭니다(차량이면 바디 재생성 이벤트로 다시 등록됩니다).
    Component["SetComponentScale"] = [](const FLuaComponentRef& Ref, const FVector& Scale) {
        auto* Scene{CoreUObject::Cast<Engine::USceneComponent>(&Ref.Resolve())};
        if (Scene == nullptr || !Scale.IsFinite() || Scale.x <= 0.0f || Scale.y <= 0.0f || Scale.z <= 0.0f) {
            return false;
        }

        FTransform Transform{Scene->GetTransform()};
        Transform.mScale = Scale;
        return Scene->SetTransform(Transform);
    };
    Lua["SkeletalMeshComponent"] = Lua.get<sol::table>("Component");
    Lua["CameraComponent"] = Lua.get<sol::table>("Component");

    auto Actor{Lua.new_usertype<FActorRef>("Actor", sol::no_constructor)};
    Actor["Raycast"] = [](const FActorRef& Ref, const FVector& Origin, const FVector& Direction) {
        FRay Ray{Origin, Direction};
        Engine::FWorldHit Hit{};
        if (Origin.IsFinite() && Ray.mDirection.Normalize()) {
            float Closest{std::numeric_limits<float>::max()};
            Engine::RaycastActor(Ref.Resolve(), Ray, Closest, Hit);
        }
        return Hit;
    };
    Actor["GetProperty"] = [](const FActorRef& Ref, const Core::FString& Name, sol::this_state State) {
        return ReadLuaProperty(Ref.Resolve(), Name, State);
    };
    Actor["SetBoolProperty"] = [](const FActorRef& Ref, const Core::FString& Name, bool Value) {
        return WriteLuaProperty(Ref.Resolve(), Name, CoreUObject::EPropertyType::Boolean, Value);
    };
    Actor["SetStringProperty"] = [](const FActorRef& Ref, const Core::FString& Name, const Core::FString& Value) {
        return WriteLuaProperty(Ref.Resolve(), Name, CoreUObject::EPropertyType::String, Value);
    };
    // HUD 액터에서만 동작합니다. 예: World.GetHUD():SetWidgetFont("ResultTitle", "Paperlogy-Black")
    Actor["SetWidgetFont"] = [](const FActorRef& Ref, const Core::FString& WidgetName, const Core::FString& FontName) {
        auto* Hud{CoreUObject::Cast<Engine::AHUD>(&Ref.Resolve())};

        return Hud != nullptr && Hud->SetWidgetFont(WidgetName, FontName);
    };
    Actor["GetActorProperty"] = [](const FActorRef& Ref, const Core::FString& Name) -> sol::optional<FActorRef> {
        const auto& Owner{Ref.Resolve()};
        const auto* Property{Owner.GetClass()->FindProperty(Name)};
        if (Property == nullptr || Property->GetType() != CoreUObject::EPropertyType::ObjectReference
            || Property->GetMetaData("LuaReadable") != "true") {
            return sol::nullopt;
        }
        const auto Value{Property->ReadValue(&Owner)};
        const auto* Reference{std::get_if<CoreUObject::FObjectReference>(&Value)};
        auto* Target{Reference != nullptr ? CoreUObject::Cast<Engine::AActor>(Reference->Resolve()) : nullptr};
        if (Target == nullptr || Target->IsPendingDestroy()) {
            return sol::nullopt;
        }
        return FActorRef{CoreUObject::MakeObjectRef(Target)};
    };
    Actor["SetActorProperty"] = [](const FActorRef& Ref, const Core::FString& Name, sol::optional<FActorRef> Target) {
        CoreUObject::FObjectReference Value{};
        if (Target) {
            Value = CoreUObject::FObjectReference{Target->mActor};
        }
        return WriteLuaProperty(Ref.Resolve(), Name, CoreUObject::EPropertyType::ObjectReference, Value);
    };
    Actor["SetFloatProperty"] = [](const FActorRef& Ref, const Core::FString& Name, float Value) {
        return std::isfinite(Value) && WriteLuaProperty(Ref.Resolve(), Name, CoreUObject::EPropertyType::Float, Value);
    };
    Actor["SetVector4Property"] = [](const FActorRef& Ref, const Core::FString& Name, float X, float Y, float Z, float W) {
        const FVector4 Value{X, Y, Z, W};
        return Value.IsFinite() && WriteLuaProperty(Ref.Resolve(), Name, CoreUObject::EPropertyType::Vector4, Value);
    };
    Actor["IsValid"] = [](const FActorRef& Ref) {
        const auto* Target{Ref.mActor.Get()};
        return Target != nullptr && !Target->IsPendingDestroy();
    };
    Actor["SetVisible"] = [](const FActorRef& Ref, bool Visible) {
        Ref.Resolve().SetVisible(Visible);
    };
    Actor["GetName"] = [](const FActorRef& Ref) {
        return Ref.Resolve().GetName();
    };
    Actor["UUID"] = sol::property([](const FActorRef& Ref) {
        return Ref.mActor.GetGuid().ToString();
    });
    Actor["GetTickGroup"] = [](const FActorRef& Ref) {
        return Ref.Resolve().GetTickGroup();
    };
    Actor["SetTickGroup"] = [](const FActorRef& Ref, Engine::ETickingGroup Group) {
        return Ref.Resolve().SetTickGroup(Group);
    };
    Actor["GetActorTransform"] =[](const FActorRef& Ref) {
        return Ref.Resolve().GetActorTransform();
    };
    Actor["SetActorTransform"] = [](const FActorRef& Ref, const FTransform& Value) {
        return Ref.Resolve().SetActorTransform(Value);
    };
    Actor["GetActorLocation"] = [](const FActorRef& Ref) {
        return Ref.Resolve().GetActorLocation();
    };
    Actor["SetActorLocation"] = [](const FActorRef& Ref, const FVector& NewLocation, sol::optional<bool> Sweep) {
        if (!NewLocation.IsFinite()) {
            throw sol::error{"Invalid actor location"};
        }

        Engine::FHitResult Hit{};
        const bool Moved{Ref.Resolve().SetActorLocation(NewLocation, Sweep.value_or(false), &Hit)};

        return std::make_tuple(Moved, Hit);
    };
    Actor["AddActorWorldOffset"] = [](const FActorRef& Ref, const FVector& DeltaLocation, sol::optional<bool> Sweep) {
        if (!DeltaLocation.IsFinite()) {
            throw sol::error{"Invalid actor offset"};
        }

        Engine::FHitResult Hit{};
        const bool Moved{Ref.Resolve().AddActorWorldOffset(DeltaLocation, Sweep.value_or(false), &Hit)};

        return std::make_tuple(Moved, Hit);
    };
    Actor["GetComponentByClass"] = [](const FActorRef& Ref, const Core::FString& ClassName) -> sol::optional<FLuaComponentRef> {
        const auto* Class{CoreUObject::FReflectionRegistry::FindClass(ClassName)};
        if (Class == nullptr || !Class->IsChildOf(Engine::UActorComponent::StaticClass())) {
            throw sol::error{"Invalid component class: " + ClassName};
        }
        if (auto* Found{FindComponent(Ref.Resolve(), Class)}) {
            return FLuaComponentRef{Found};
        }
        return sol::nullopt;
    };
    Actor["GetComponentByName"] = [](const FActorRef& Ref, const Core::FString& Name) -> sol::optional<FLuaComponentRef> {
        for (const auto& Component : Ref.Resolve().GetComponents()) {
            if (Component->GetName() == Name) {
                return FLuaComponentRef{Component.get()};
            }
        }
        return sol::nullopt;
    };
    Actor["GetSkeletalMeshComponent"] =[](const FActorRef& Ref) -> sol::optional<FLuaComponentRef> {
        if (auto* Found{FindComponent(Ref.Resolve(), Engine::USkeletalMeshComponent::StaticClass())}) {
            return FLuaComponentRef{Found};
        }
        return sol::nullopt;
    };
    Actor["GetCameraComponent"] = [](const FActorRef& Ref) -> sol::optional<FLuaComponentRef> {
        if (auto* Found{FindComponent(Ref.Resolve(), Engine::UCameraComponent::StaticClass())}) {
            return FLuaComponentRef{Found};
        }
        return sol::nullopt;
    };
    Actor["Location"] = sol::property([](const FActorRef& Ref) {
        return Ref.Resolve().GetActorTransform().mLocation;
    }, [](const FActorRef& Ref, const FVector& Value) {
        auto& Target{Ref.Resolve()};
        auto Pose{Target.GetActorTransform()};
        Pose.mLocation = Value;
        if (!Target.SetActorTransform(Pose)) {
            throw sol::error{"Invalid actor transform"};
        }
    });
    Actor["Velocity"] = sol::property([](const FActorRef& Ref) {
        return ResolveMovement(Ref.Resolve()).GetVelocity();
    }, [](const FActorRef& Ref, const FVector& Value) {
        if (!ResolveMovement(Ref.Resolve()).SetVelocity(Value)) {
            throw sol::error{"Invalid movement velocity"};
        }
    });
    Actor["StopMovement"] = [](const FActorRef& Ref) {
        ResolveMovement(Ref.Resolve()).StopMovement();
    };
    Actor["PrintLocation"] = [](const FActorRef& Ref) {
        const auto& Target{Ref.Resolve()};
        const auto Location{Target.GetActorTransform().mLocation};
        std::clog << Target.GetName() << " Location " << Location.x << ' ' << Location.y << ' ' << Location.z << '\n';
    };

    auto World{Lua.create_named_table("World")};
    // 화면 밖 본진처럼 시야와 무관한 대상을 찾을 때 사용합니다.
    World["FindComponentsByClass"] = [this](const Core::FString& ClassName, sol::this_state State) {
        auto Result{sol::state_view{State}.create_table()};
        const auto* Class{CoreUObject::FReflectionRegistry::FindClass(ClassName)};
        if (Class == nullptr || !Class->IsChildOf(Engine::UActorComponent::StaticClass())) {
            throw sol::error{"Invalid component class: " + ClassName};
        }
        for (const auto* Level : mWorld.GetActiveLevels()) {
            for (const auto& Actor : Level->GetActors()) {
                if (!Actor->IsPendingDestroy()) {
                    for (const auto& Component : Actor->GetComponents()) {
                        if (Component->IsA(Class)) {
                            Result.add(FLuaComponentRef{Component.get()});
                        }
                    }
                }
            }
        }
        return Result;
    };
    // 현재 화면에 투영한 액터 원점을 기준으로 사각형 안의 컴포넌트를 모읍니다.
    World["FindComponentsInScreenRect"] = [this](const Core::FString& ClassName, float Left, float Top, float Right, float Bottom, sol::this_state State) {
        auto Result{sol::state_view{State}.create_table()};
        const auto* Class{CoreUObject::FReflectionRegistry::FindClass(ClassName)};
        if (Class == nullptr || !Class->IsChildOf(Engine::UActorComponent::StaticClass())) {
            throw sol::error{"Invalid component class: " + ClassName};
        }
        if (!mPointerView) {
            return Result;
        }

        for (const auto* Level : mWorld.GetActiveLevels()) {
            for (const auto& Target : Level->GetActors()) {
                if (Target->IsPendingDestroy() || !Target->IsVisible()) {
                    continue;
                }

                auto* Component{FindComponent(*Target, Class)};
                FVector2 Pixel{};
                if (Component != nullptr && Core::Math::Project(Target->GetActorLocation(), mPointerView->mViewProjection, mPointerView->mSize, Pixel)
                    && Pixel.x >= Left && Pixel.x <= Right && Pixel.y >= Top && Pixel.y <= Bottom) {
                    Result.add(FLuaComponentRef{Component});
                }
            }
        }

        return Result;
    };
    World["FindActor"] = [this](const Core::FString& Name) -> sol::optional<FActorRef> {
        if (auto* Found{mWorld.FindActor(Name)}) {
            return FActorRef{CoreUObject::MakeObjectRef(Found)};
        }
        return sol::nullopt;
    };
    const auto SpawnMesh = [this](const Core::FString& Name, const Core::FString& MeshPath, const FTransform& Transform, bool CollisionEnabled, const Core::FString* MarkerMaterial) -> sol::optional<FActorRef> {
        if (MeshPath.empty() || mWorld.GetAssets() == nullptr) {
            return sol::nullopt;
        }

        auto* MeshActor{CoreUObject::Cast<Engine::AStaticMeshActor>(mWorld.SpawnActor(Engine::AStaticMeshActor::StaticClass()))};
        if (MeshActor == nullptr) {
            return sol::nullopt;
        }

        const auto Handle{CoreUObject::MakeObjectRef<Engine::AActor>(MeshActor)};
        auto* Mesh{MeshActor->GetStaticMeshComponent()};
        Mesh->SetCollisionEnabled(CollisionEnabled);
        if (MarkerMaterial != nullptr) {
            Mesh->SetRaycastEnabled(false);
            Mesh->SetCastShadow(false);
        }
        if (!MeshActor->SetName(Name) || !MeshActor->SetActorTransform(Transform) || !Mesh->SetMeshPath(MeshPath)
            || (MarkerMaterial != nullptr && !Mesh->SetMaterialPath(*MarkerMaterial))) {
            mWorld.DestroyActor(Handle);
            return sol::nullopt;
        }

        return FActorRef{Handle};
    };
    World["SpawnStaticMesh"] = [SpawnMesh](const Core::FString& Name, const Core::FString& MeshPath, const FTransform& Transform, sol::optional<bool> CollisionEnabled) {
        return SpawnMesh(Name, MeshPath, Transform, CollisionEnabled.value_or(false), nullptr);
    };
    World["SpawnMarkerMesh"] = [SpawnMesh](const Core::FString& Name, const Core::FString& MeshPath, const Core::FString& MaterialPath, const FTransform& Transform) {
        return SpawnMesh(Name, MeshPath, Transform, false, &MaterialPath);
    };
    World["DestroyActor"] = [this](const FActorRef& Ref) {
        return mWorld.DestroyActor(Ref.mActor);
    };
    // 파티클(Content 기준 경로)을 Location에 한 번 띄우고 액터를 돌려줍니다. 다 쓰면 World.DestroyActor로 지웁니다.
    // 언리얼 UGameplayStatics::SpawnEmitterAtLocation과 같습니다. 예: World.SpawnParticle("Particles/PS_UnitHit.masset", Vector(0, 0, 1))
    World["SpawnParticle"] = [this](const Core::FString& Path, const FVector& Location) -> sol::optional<FActorRef> {
        auto* Effect{CoreUObject::Cast<Engine::AParticleSystemActor>(mWorld.SpawnActorDeferred(Engine::AParticleSystemActor::StaticClass()))};
        Engine::UParticleSystemComponent* Particles{Effect != nullptr ? Effect->GetParticleSystemComponent() : nullptr};
        if (Particles == nullptr) {
            return sol::nullopt;
        }
        Effect->SetActorLocation(Location);
        Particles->SetTemplatePath(Path);
        Effect->FinishSpawning();
        return FActorRef{CoreUObject::MakeObjectRef<Engine::AActor>(Effect)};
    };
    World["FindReachableNavigationPoint"] = [this](const FVector& Start, const FVector& Goal) -> sol::optional<FVector> {
        const auto* Navigation{mWorld.GetSubsystem<Engine::UNavigationSystem>()};
        if (Navigation == nullptr) {
            return sol::nullopt;
        }

        const Engine::FNavigationPath Path{Navigation->FindPath(Start, Goal)};
        if (Path.mStatus != Engine::ENavigationPathStatus::Complete || Path.mPoints.empty()) {
            return sol::nullopt;
        }

        return Path.mPoints.back();
    };
    World["Raycast"] = [this](const FVector& Origin, const FVector& Direction, const sol::optional<FActorRef>& Ignored) {
        return mWorld.Raycast(Origin, Direction, Ignored ? &Ignored->Resolve() : nullptr);
    };
    World["SetActiveCamera"] = [this](const FActorRef& Ref) {
        auto* Camera{static_cast<Engine::UCameraComponent*>(FindComponent(Ref.Resolve(), Engine::UCameraComponent::StaticClass()))};
        return Camera != nullptr && mWorld.SetActiveCamera(Camera);
    };
	World["OpenScene"] = [this](const Core::FString& ScenePath) {
		return mWorld.OpenScene(ScenePath);
	};
	// 지금 월드를 불러온 장면 경로(예: "Maps/MapGame.masset")입니다. 파일에서 열지 않은 월드면 빈 문자열입니다.
	World["GetScenePath"] = [this]() {
		return mWorld.GetScenePath();
	};
	World["RequestLevelTransition"] = [this](const Core::FString& TargetScenePath, sol::optional<Core::FString> TargetTag) {
		return mWorld.RequestLevelTransition(TargetScenePath, TargetTag.value_or(Core::FString{}));
	};
	World["RequestLevelTransitionWithLoadingScreen"] = [this](const Core::FString& TargetScenePath, sol::optional<Core::FString> TargetTag, sol::optional<Core::FString> WidgetAssetPath) {
		Engine::FLevelTransitionRequest Request{};
		Request.mMode = Engine::ELevelTransitionMode::LoadingScreen;
		Request.mTargetScenePath = TargetScenePath;
		Request.mTargetPlayerStartTag = TargetTag.value_or(Core::FString{});
		Request.mLoadingWidgetAssetPath = WidgetAssetPath.value_or(Core::FString{});

		return mWorld.RequestLevelTransitionWithConfig(Request);
	};
	World["GetGameMode"] = [this]() -> sol::optional<FActorRef> {
		if (Engine::AGameMode* Mode{mWorld.GetAuthGameMode()}) {
			return FActorRef{CoreUObject::MakeObjectRef(Mode)};
		}

		return sol::nullopt;
	};
	World["GetPlayerController"] = [this]() -> sol::optional<FActorRef> {
		if (Engine::APlayerController* Controller{mWorld.GetFirstPlayerController()}) {
			return FActorRef{CoreUObject::MakeObjectRef(Controller)};
		}

		return sol::nullopt;
	};
	World["GetHUD"] = [this]() -> sol::optional<FActorRef> {
		if (Engine::AHUD* Hud{mWorld.GetHUD()}) {
			return FActorRef{CoreUObject::MakeObjectRef(Hud)};
		}

		return sol::nullopt;
	};
	World["GetSelectedPlayerPawnClass"] = [this]() -> Core::FString {
		const Engine::UGameInstance* GameInstance{mWorld.GetGameInstance()};

		return GameInstance != nullptr ? GameInstance->GetSelectedPlayerPawnClassName() : Core::FString{};
	};
	World["SetSelectedPlayerPawnClass"] = [this](const Core::FString& ClassName) {
		Engine::UGameInstance* GameInstance{mWorld.GetGameInstance()};

		return GameInstance != nullptr && GameInstance->SetSelectedPlayerPawnClassName(ClassName);
	};
	World["GetSessionValue"] = [this](const Core::FString& Key) -> sol::optional<Core::FString> {
		const Engine::UGameInstance* GameInstance{mWorld.GetGameInstance()};
		Core::FString Value{};

		if (GameInstance != nullptr && GameInstance->TryGetSessionValue(Key, Value)) {
			return Value;
		}

		return sol::nullopt;
	};
	World["SetSessionValue"] = [this](const Core::FString& Key, const Core::FString& Value) {
		Engine::UGameInstance* GameInstance{mWorld.GetGameInstance()};

		return GameInstance != nullptr && GameInstance->SetSessionValue(Key, Value);
	};

    Lua.new_enum<Core::EKey>("Key", {
        {"Control", Core::EKey::Control},
        {"Digit0", Core::EKey::Digit0}, {"Digit1", Core::EKey::Digit1},
        {"Digit2", Core::EKey::Digit2}, {"Digit3", Core::EKey::Digit3},
        {"Digit4", Core::EKey::Digit4}, {"Digit5", Core::EKey::Digit5},
        {"Digit6", Core::EKey::Digit6}, {"Digit7", Core::EKey::Digit7},
        {"Digit8", Core::EKey::Digit8}, {"Digit9", Core::EKey::Digit9},
        {"W", Core::EKey::W}, {"A", Core::EKey::A}, {"S", Core::EKey::S},
        {"D", Core::EKey::D}, {"C", Core::EKey::C}, {"V", Core::EKey::V},
        {"F", Core::EKey::F}, {"Q", Core::EKey::Q}, {"R", Core::EKey::R},
        {"E", Core::EKey::E}, {"X", Core::EKey::X}, {"K", Core::EKey::K},
        {"H", Core::EKey::H}, {"Z", Core::EKey::Z}, {"G", Core::EKey::G}, {"T", Core::EKey::T}, {"N", Core::EKey::N}, {"Space", Core::EKey::Space},
        {"F2", Core::EKey::F2}, {"Backspace", Core::EKey::Backspace}, {"Delete", Core::EKey::Delete}, {"Shift", Core::EKey::Shift},
        {"LeftShift", Core::EKey::LeftShift}, {"RightShift", Core::EKey::RightShift}, {"MouseLeft", Core::EKey::MouseLeft},
        {"MouseRight", Core::EKey::MouseRight}, {"MouseMiddle", Core::EKey::MouseMiddle}, {"Left", Core::EKey::Left},
        {"Right", Core::EKey::Right}, {"Up", Core::EKey::Up}, {"Down", Core::EKey::Down},
    });

    // 배경 음악 하나를 틀고 끕니다. 경로는 스크립트처럼 Content 기준입니다. 예: Audio.PlayMusic("Audio/BGM.mp3", 0.8, true, 5) — 5초 지점부터
    auto Audio{Lua.create_named_table("Audio")};
    Audio["PlayMusic"] = [this](const Core::FString& Path, sol::optional<float> Volume, sol::optional<bool> Loop, sol::optional<float> StartSeconds) {
        Core::FString Error{};
        const auto* Assets{mWorld.GetAssets()};
        const auto Resolved{Assets != nullptr ? Assets->ResolvePath(Core::FilePath::FromUtf8(Path), Error) : std::filesystem::path{}};
        std::error_code Missing{};

        if (Resolved.empty() || !std::filesystem::is_regular_file(Resolved, Missing)) {
            throw sol::error{"Cannot find music file: " + Path};
        }

        StopLuaMusic();

        if (!SendMusicCommand(L"open \"" + Resolved.wstring() + L"\" type mpegvideo alias macaw_bgm")) {
            return false;
        }

        SetMusicVolume(Volume.value_or(1.0f));

        // 시작 위치(초)부터 재생합니다. 반복하면 곡 처음부터 다시 돕니다.
        SendMusicCommand(L"set macaw_bgm time format milliseconds");
        const auto From{std::to_wstring(static_cast<long long>(std::max(StartSeconds.value_or(0.0f), 0.0f) * 1000.0f))};

        return SendMusicCommand(L"play macaw_bgm from " + From + (Loop.value_or(true) ? L" repeat" : L""));
    };
    Audio["SetMusicVolume"] = [](float Volume) {
        SetMusicVolume(Volume);
    };
    Audio["StopMusic"] = [] {
        StopLuaMusic();
    };
    // 짧은 효과음(wav)을 한 번 냅니다. 배경 음악과 따로 겹쳐 납니다. 예: Audio.PlaySound("Audio/Spawn.wav", 0.8, "Reply")
    // 세 번째 값은 소리 종류(UI·Voice·Reply·Combat·Death·Warning·Alert)이고, 없으면 UI입니다. 클릭 응답은 Reply, 저절로 나는 대사는 Voice. 종류마다 우선순위·동시 재생 수가 다릅니다.
    const auto ToSoundKind = [](const sol::optional<Core::FString>& Kind) {
        const Core::FString Name{Kind.value_or("UI")};
        if (Name == "Voice") return Engine::ESoundKind::Voice;
        if (Name == "Reply") return Engine::ESoundKind::Reply;
        if (Name == "Warning") return Engine::ESoundKind::Warning;
        if (Name == "Combat") return Engine::ESoundKind::Combat;
        if (Name == "AttackCue") return Engine::ESoundKind::AttackCue;
        if (Name == "Death") return Engine::ESoundKind::Death;
        if (Name == "Alert") return Engine::ESoundKind::Alert;
        if (Name == "Loop") return Engine::ESoundKind::Loop;
        return Engine::ESoundKind::UI;
    };
    Audio["PlaySound"] = [this, ToSoundKind](const Core::FString& Path, sol::optional<float> Volume, sol::optional<Core::FString> Kind) {
        return Engine::FSoundPlayer::PlaySound2D(&mWorld, Path, Volume.value_or(1.0f), ToSoundKind(Kind));
    };
    // Location에서 난 소리처럼 화면 중앙과의 거리만큼 줄여 냅니다(15m 안 100%, 40m 밖 무음). 종류가 없으면 Combat입니다.
    // 예: Audio.PlaySoundAt("Audio/Attack_Thunder.wav", Vector(30, 0, 1), 1.0, "Combat") → 화면 중앙에서 27.5m면 50%
    Audio["PlaySoundAt"] = [this, ToSoundKind](const Core::FString& Path, const FVector& Location, sol::optional<float> Volume, sol::optional<Core::FString> Kind) {
        return Engine::FSoundPlayer::PlaySoundAtLocation(&mWorld, Path, Location, Volume.value_or(1.0f), ToSoundKind(Kind ? Kind : sol::optional<Core::FString>{"Combat"}));
    };

    auto Input{Lua.create_named_table("Input")};
    Input["IsDown"] = [this](Core::EKey Key) {
        return mFrameInput.IsDown(Key, Core::EInputRoute::Game);
    };
    Input["WasPressed"] = [this](Core::EKey Key) {
        return mFrameInput.WasPressed(Key, Core::EInputRoute::Game);
    };
    Input["GetMouseWheel"] = [this] {
        return mFrameInput.GetMouseWheel(Core::EInputRoute::Game);
    };
    Input["WasReleased"] = [this](Core::EKey Key) {
        return mFrameInput.WasReleased(Key, Core::EInputRoute::Game);
    };
    Input["GetPointerPosition"] = [this]() -> std::tuple<sol::optional<float>, sol::optional<float>> {
        if (!mPointerView) {
            return {sol::nullopt, sol::nullopt};
        }

        const FVector2 Pixel{mFrameInput.GetMousePosition(Core::EInputRoute::Game)};
        return {Pixel.x, Pixel.y};
    };
    Input["GetOutsideViewportDirection"] = [this]() {
        const auto Direction{mFrameInput.GetOutsideViewportDirection()};
        return std::tuple{Direction.x, Direction.y};
    };
    Input["GetViewportSize"] = [this]() -> std::tuple<sol::optional<float>, sol::optional<float>> {
        if (mViewportSize.x <= 0 || mViewportSize.y <= 0) {
            return {sol::nullopt, sol::nullopt};
        }
        return {mViewportSize.x, mViewportSize.y};
    };
    Input["IsWorldInputActive"] = [this] {
        const auto* Controller{mWorld.GetFirstPlayerController()};
        const bool CapturedPress{mFrameInput.IsDown(Core::EKey::MouseLeft) && !mFrameInput.IsDown(Core::EKey::MouseLeft, Core::EInputRoute::Game)};
        return mFrameInput.IsGameInputEnabled() && !mFrameInput.LostFocusThisFrame() && !CapturedPress
            && (!Controller || Controller->GetInputMode() != EPlayerInputMode::UIOnly);
    };
    Input["GetPointerRay"] = [this]() -> std::tuple<sol::optional<FVector>, sol::optional<FVector>> {
        if (!mPointerRay) {
            return {sol::nullopt, sol::nullopt};
        }

        return {mPointerRay->mOrigin, mPointerRay->mDirection};
    };
    Input["GetMouseDelta"] = [this] {
        const auto Delta{mFrameInput.GetMouseDelta(Core::EInputRoute::Game)};
        return std::tuple{Delta.x, Delta.y};
    };
}
