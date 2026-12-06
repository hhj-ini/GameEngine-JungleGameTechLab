#include "TowerDefense/Cinematic/ATDCinematicDirector.h"

#include "TowerDefense/Cinematic/ATDCinematicHUD.h"

#include "CoreUObject/Reflection/Cast.h"
#include "Engine/AParticleSystemActor.h"
#include "Engine/Audio/FSoundPlayer.h"
#include "Engine/Component/UParticleSystemComponent.h"
#include "Engine/Component/USkeletalMeshComponent.h"
#include "Engine/Component/UStaticMeshComponent.h"
#include "Asset/FAssetManager.h"
#include "Core/FilePath.h"
#include "Core/Math/FRotator.h"
#include "Core/Math/FTransform.h"
#include "Engine/UGameInstance.h"
#include "Engine/ULevel.h"
#include "Engine/UWorld.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <sstream>

namespace TowerDefense {

    void ATDCinematicDirector::BeginPlay() {
        Engine::AActor::BeginPlay();

        // 시간 순서대로 실행하도록 정렬합니다. 같은 시간이면 적어 둔 순서를 지킵니다.
        std::stable_sort(mEvents.begin(), mEvents.end(), [](const FCinematicEventKey& A, const FCinematicEventKey& B) {
            return A.mTime < B.mTime;
        });
        mElapsed = 0.0f;
        mNextEvent = 0;
        mFinished = false;

        ApplyMeshSwaps();
        BindBoneFollows();
    }

    void ATDCinematicDirector::Tick(float DeltaTime) {
        Engine::AActor::Tick(DeltaTime);
        if (mFinished) {
            return;
        }

        // 시간이 지난 이벤트를 차례대로 실행합니다. 예: 3.5초 대사 키는 mElapsed가 3.5를 넘는 첫 프레임에 실행.
        mElapsed += DeltaTime;
        while (!mFinished && mNextEvent < mEvents.size() && mEvents[mNextEvent].mTime <= mElapsed) {
            Fire(mEvents[mNextEvent++]);
        }

        UpdateFlicker(DeltaTime);
        UpdateBoneFollows();

        // 띄운 파티클은 3초 뒤 지웁니다.
        for (Index_t Index{}; Index < mEffects.size();) {
            mEffects[Index].Remaining -= DeltaTime;
            if (mEffects[Index].Remaining <= 0.0f) {
                if (Engine::AActor* Actor{mEffects[Index].Actor.Get()}) {
                    Actor->Destroy();
                }
                mEffects.erase(mEffects.begin() + Index);
            } else {
                ++Index;
            }
        }
    }

    void ATDCinematicDirector::EndPlay() {
        Engine::FSoundPlayer::StopSound(mMusicId);
        mMusicId = 0;
        Engine::AActor::EndPlay();
    }

    void ATDCinematicDirector::RequestSkip() {
        if (mFinished || mElapsed < 1.0f) {
            return;
        }
        Finish();
    }

    void ATDCinematicDirector::Fire(const FCinematicEventKey& Key) {
        ATDCinematicHUD* Hud{GetCinematicHUD()};
        Engine::UWorld* World{GetWorld()};
        using E = ECinematicEvent;

        switch (Key.mType) {
        case E::Caption:
            if (Hud) Hud->ShowCaption(Key.mText, Key.mPath);
            break;
        case E::Dialogue:
            if (Hud) Hud->ShowDialogue(Key.mTarget, Key.mText, Key.mPath);
            break;
        case E::ClearText:
            if (Hud) Hud->ClearText();
            break;
        case E::Sound:
            Engine::FSoundPlayer::PlaySound2D(World, Key.mPath, Key.mValue > 0.0f ? Key.mValue : 1.0f, Engine::ESoundKind::UI);
            break;
        case E::Music:
            Engine::FSoundPlayer::StopSound(mMusicId);
            mMusicId = Engine::FSoundPlayer::PlayLoopingSound2D(World, Key.mPath, Key.mValue > 0.0f ? Key.mValue : 0.6f);
            break;
        case E::StopMusic:
            Engine::FSoundPlayer::StopSound(mMusicId);
            mMusicId = 0;
            break;
        case E::Fade:
            if (Hud) Hud->SetFade(Key.mValue, Key.mText.empty() ? 0.5f : std::strtof(Key.mText.c_str(), nullptr));
            break;
        case E::Letterbox:
            if (Hud) Hud->SetLetterbox(Key.mValue > 0.5f);
            break;
        case E::Show:
        case E::Hide:
            for (Engine::AActor* Actor : FindActors(Key.mTarget)) {
                Actor->SetVisible(Key.mType == E::Show);
            }
            break;
        case E::Animation:
            // 언리얼 USkeletalMeshComponent::PlayAnimation(Anim, bLooping)과 같습니다. Value -1이면 한 번만, 아니면 반복.
            for (Engine::AActor* Actor : FindActors(Key.mTarget)) {
                for (const auto& Component : Actor->GetComponents()) {
                    if (auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(Component.get())}) {
                        Mesh->SetLooping(Key.mValue >= 0.0f);
                        Mesh->SetAnimationPath(Key.mPath);
                    }
                }
            }
            break;
        case E::Particle:
            // 언리얼 UGameplayStatics::SpawnEmitterAtLocation. 3초 뒤 지웁니다.
            for (Engine::AActor* Actor : FindActors(Key.mTarget)) {
                auto* Effect{World != nullptr ? CoreUObject::Cast<Engine::AParticleSystemActor>(World->SpawnActorDeferred(Engine::AParticleSystemActor::StaticClass())) : nullptr};
                Engine::UParticleSystemComponent* Particles{Effect != nullptr ? Effect->GetParticleSystemComponent() : nullptr};
                if (Particles == nullptr) {
                    continue;
                }
                Effect->SetActorLocation(Actor->GetActorLocation() + FVector{0.0f, 0.0f, Key.mValue});
                Particles->SetTemplatePath(Key.mPath);
                Effect->FinishSpawning();
                mEffects.push_back({CoreUObject::MakeObjectRef<Engine::AActor>(Effect), 3.0f});
            }
            break;
        case E::Static:
            if (Hud) Hud->ShowStatic(Key.mValue);
            break;
        case E::Flash:
            if (Hud) Hud->Flash(Key.mValue > 0.0f ? Key.mValue : 0.3f);
            break;
        case E::Title:
            if (Hud) Hud->ShowTitle(Key.mText, Key.mValue > 0.0f ? Key.mValue : 1.5f);
            break;
        case E::Flicker:
            mFlickerActors.clear();
            for (Engine::AActor* Actor : FindActors(Key.mTarget)) {
                mFlickerActors.push_back(CoreUObject::MakeObjectRef(Actor));
            }
            mFlickerRemaining = Key.mValue;
            mFlickerTimer = 0.0f;
            break;
        case E::Finish:
            Finish();
            break;
        }
    }

    void ATDCinematicDirector::Finish() {
        mFinished = true;
        Engine::FSoundPlayer::StopSound(mMusicId);
        mMusicId = 0;

        Engine::UWorld* World{GetWorld()};
        if (World == nullptr || mNextScene.empty()) {
            return;
        }

        if (!mNextEntry.empty()) {
            if (Engine::UGameInstance* Session{World->GetGameInstance()}) {
                Session->SetSessionValue("TD.Entry", mNextEntry);
            }
        }
        World->RequestLevelTransition(mNextScene);
    }

    ATDCinematicHUD* ATDCinematicDirector::GetCinematicHUD() const {
        const Engine::UWorld* World{GetWorld()};
        return World != nullptr ? CoreUObject::Cast<ATDCinematicHUD>(World->GetHUD()) : nullptr;
    }

    Core::TArray<Engine::AActor*> ATDCinematicDirector::FindActors(const Core::FString& Names) const {
        Core::TArray<Engine::AActor*> Result{};
        const Engine::UWorld* World{GetWorld()};
        if (World == nullptr) {
            return Result;
        }

        std::stringstream Stream{Names};
        Core::FString Name{};
        while (std::getline(Stream, Name, ',')) {
            for (const Engine::ULevel* Level : World->GetActiveLevels()) {
                if (Level == nullptr) {
                    continue;
                }
                for (const auto& Actor : Level->GetActors()) {
                    if (Actor != nullptr && Actor->GetName() == Name) {
                        Result.push_back(Actor.get());
                    }
                }
            }
        }
        return Result;
    }

    void ATDCinematicDirector::ApplyMeshSwaps() {
        const Engine::UWorld* World{GetWorld()};
        const Asset::FAssetManager* Assets{World != nullptr ? World->GetAssets() : nullptr};
        if (Assets == nullptr) {
            return;
        }

        for (const FCinematicMeshSwap& Swap : mMeshSwaps) {
            // 임포트 전이면(.masset 없음) 임시 상자를 그대로 둡니다.
            if (Swap.mMesh.empty() || !std::filesystem::exists(Assets->GetContentRoot() / Core::FilePath::FromUtf8(Swap.mMesh))) {
                continue;
            }

            const auto Colon{Swap.mTarget.find(':')};
            const Core::FString ActorName{Swap.mTarget.substr(0, Colon)};
            const Core::FString ComponentName{Colon == Core::FString::npos ? Core::FString{} : Swap.mTarget.substr(Colon + 1)};
            const Core::FString HideList{"," + Swap.mHide + ","};

            for (Engine::AActor* Actor : FindActors(ActorName)) {
                for (const auto& Component : Actor->GetComponents()) {
                    auto* Mesh{CoreUObject::Cast<Engine::UStaticMeshComponent>(Component.get())};
                    if (Mesh == nullptr) {
                        continue;
                    }
                    if (Mesh->GetName() == ComponentName) {
                        Mesh->SetMeshPath(Swap.mMesh);
                        Mesh->SetMaterialPath("");
                        const FRotator Rotation{Swap.mRotation.x, Swap.mRotation.y, Swap.mRotation.z};
                        Mesh->SetTransform(FTransform{Swap.mLocation, Rotation.Quaternion(), Swap.mScale});
                    } else if (HideList.find("," + Mesh->GetName() + ",") != Core::FString::npos) {
                        Mesh->SetHiddenInGame(true);
                    }
                }
            }
        }
    }

    void ATDCinematicDirector::BindBoneFollows() {
        mFollowers.clear();

        for (const FCinematicBoneFollow& Follow : mBoneFollows) {
            const Core::FString ComponentList{"," + Follow.mComponents + ","};

            for (Engine::AActor* Actor : FindActors(Follow.mActors)) {
                // 이 액터의 스켈레탈 메시에서 뼈 번호를 찾습니다. 없으면 이 액터는 건너뜁니다.
                Engine::USkeletalMeshComponent* Mesh{};
                for (const auto& Component : Actor->GetComponents()) {
                    if (auto* Skeletal{CoreUObject::Cast<Engine::USkeletalMeshComponent>(Component.get())}) {
                        Mesh = Skeletal;
                        break;
                    }
                }
                const Index_t Bone{Mesh != nullptr ? Mesh->GetBoneIndex(Follow.mBone) : InvalidIndex};
                if (Bone == InvalidIndex) {
                    continue;
                }

                const Core::FString AnchorName{Follow.mComponents.substr(0, Follow.mComponents.find(','))};
                for (const auto& Component : Actor->GetComponents()) {
                    auto* Scene{CoreUObject::Cast<Engine::USceneComponent>(Component.get())};
                    if (Scene != nullptr && ComponentList.find("," + Scene->GetName() + ",") != Core::FString::npos) {
                        mFollowers.push_back({CoreUObject::MakeObjectRef(Scene), CoreUObject::MakeObjectRef(Mesh), Bone, Follow.mHeight, Scene->GetName() == AnchorName});
                    }
                }
            }
        }
    }

    void ATDCinematicDirector::UpdateBoneFollows() {
        // 뼈 변환에서 크기는 뺍니다. 믹사모 뼈는 cm 단위라 크기 0.01이 섞여 있어 그대로 곱하면 모자가 사라집니다.
        const auto BoneOf = [](const FBoneFollower& Follower, FTransform& Out) {
            Engine::USkeletalMeshComponent* Mesh{Follower.Mesh.Get()};
            FTransform World{};
            if (Mesh == nullptr || !Mesh->GetBoneWorldTransform(Follower.Bone, World)) {
                return false;
            }
            Out = FTransform{World.mLocation, World.mRotation, FVector{1.0f, 1.0f, 1.0f}};
            return true;
        };

        // 1) 시작 0.2초 뒤(애니 첫 포즈가 나온 뒤) 한 번: 모자 받침(Anchor)을 "뼈 위치 + 위로 Height"에 맞추는 이동량을 구하고,
        //    같은 메시의 모자 조각을 모두 그만큼 옮긴 자리를 "뼈 기준 상대 변환"으로 저장합니다.
        //    예: 머리 뼈 z=1.50, Height 0.17 → 받침 z=1.67. 처음 받침이 z=1.75였다면 모든 조각을 0.08 내립니다.
        if (mElapsed >= 0.2f) {
            for (FBoneFollower& Anchor : mFollowers) {
                FTransform Bone{};
                Engine::USceneComponent* AnchorComponent{Anchor.Component.Get()};
                if (!Anchor.Anchor || Anchor.Captured || AnchorComponent == nullptr || !BoneOf(Anchor, Bone)) {
                    continue;
                }
                const FVector Shift{Bone.mLocation + FVector{0.0f, 0.0f, Anchor.Height} - AnchorComponent->GetTransform().mLocation};
                for (FBoneFollower& Piece : mFollowers) {
                    Engine::USceneComponent* PieceComponent{Piece.Component.Get()};
                    if (Piece.Captured || Piece.Mesh.Get() != Anchor.Mesh.Get() || PieceComponent == nullptr) {
                        continue;
                    }
                    FTransform Moved{PieceComponent->GetTransform()};
                    Moved.mLocation = Moved.mLocation + Shift;
                    Piece.Relative = Moved.GetRelativeTransform(Bone);
                    Piece.Captured = true;
                }
            }
        }

        // 2) 매 프레임: 모자 월드 = 상대 × 뼈 월드. 예: 고개를 30도 숙이면 모자도 30도 숙여집니다.
        for (FBoneFollower& Follower : mFollowers) {
            Engine::USceneComponent* Component{Follower.Component.Get()};
            FTransform Bone{};
            if (Follower.Captured && Component != nullptr && BoneOf(Follower, Bone)) {
                Component->SetTransform(Follower.Relative * Bone);
            }
        }
    }

    void ATDCinematicDirector::UpdateFlicker(float DeltaTime) {
        if (mFlickerActors.empty()) {
            return;
        }

        mFlickerRemaining -= DeltaTime;
        mFlickerTimer -= DeltaTime;

        // 0.06초마다 다음 노이즈 판 하나만 보이게 합니다. 판 3장이면 1초에 약 16번 바뀝니다.
        if (mFlickerTimer <= 0.0f || mFlickerRemaining <= 0.0f) {
            mFlickerTimer = 0.06f;
            mFlickerIndex = (mFlickerIndex + 1) % mFlickerActors.size();
            for (Index_t Index{}; Index < mFlickerActors.size(); ++Index) {
                if (Engine::AActor* Actor{mFlickerActors[Index].Get()}) {
                    Actor->SetVisible(mFlickerRemaining > 0.0f && Index == mFlickerIndex);
                }
            }
        }

        if (mFlickerRemaining <= 0.0f) {
            mFlickerActors.clear();
        }
    }

}
