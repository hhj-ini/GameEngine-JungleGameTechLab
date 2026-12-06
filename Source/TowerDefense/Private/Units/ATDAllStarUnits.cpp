#include "TowerDefense/Units/ATDAllStarUnits.h"
#include "Asset/Animation/UAnimSequence.h"
#include "Asset/FAssetManager.h"
#include "TowerDefense/Combat/UAttackComponent.h"
#include "TowerDefense/Input/ATDBattlefieldHUD.h"
#include "TowerDefense/Input/UCommandableComponent.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Core/Math/FRandomStream.h"
#include "Engine/Component/UParticleSystemComponent.h"
#include "Engine/Component/USkeletalMeshComponent.h"
#include "Engine/Component/UStaticMeshComponent.h"
#include "Engine/UWorld.h"
#include "Engine/APlayerCameraManager.h"
#include "Engine/AParticleSystemActor.h"
#include "Engine/AStaticMeshActor.h"
#include "Engine/Landscape/ULandscapeHeightfieldCollisionComponent.h"
#include "PhysicsRuntime/FPhysicsScene.h"
#include "Engine/Component/UCapsuleComponent.h"
#include "Engine/Component/UBillboardComponent.h"
#include "Engine/Component/UCharacterMovementComponent.h"
#include "Engine/Navigation/UNavigationSystem.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Economy/TowerDefenseBalance.h"
#include "TowerDefense/Combat/CombatLibrary.h"
#include "TowerDefense/Combat/UHealthComponent.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace TowerDefense {
    namespace {
        struct FTraineeLab {
            const char* Mesh;
            const char* CardName;
            const char* Portrait;
            FVector4 StripeColor;
            const wchar_t* SelectionVoice;
            const wchar_t* DeathVoice;
        };
        const FTraineeLab TraineeLabs[]{
            {"Maps/AllStarShowcase/Rigged/SWAI/SWAI", "SW-AI랩 교육생", "UI/Portraits/SWAI.png", {.12f, .49f, .27f, 1}, L"SWAI_Select", L"SWAI_Death"},
            {"Maps/AllStarShowcase/Rigged/GameLab/GameLab", "게임랩 교육생", "UI/Portraits/GameLab.png", {.19f, .65f, .80f, 1}, L"GameLab_Select", L"GameLab_Death"},
            {"Maps/AllStarShowcase/Rigged/TechLab/TechLab", "게임테크랩 교육생", "UI/Portraits/TechLab.png", {.17f, .32f, .72f, 1}, L"GameTechLab_Select", L"GameTechLab_Death"}
        };
        constexpr const char* ClaudeHotStroke = "Materials/ChargeLight.masset";
        constexpr float ChargeStep{.4f};

        bool ProjectChargeStep(const Engine::UWorld& World, FVector& Feet) {
            const auto* Nav{World.GetSubsystem<Engine::UNavigationSystem>()};
            if (!Nav || !Nav->GetDefaultNavData()) return true; // Flat showcase stage.
            const auto Path{Nav->FindPath(Feet, Feet)};
            if (Path.mStatus != Engine::ENavigationPathStatus::Complete || Path.mPoints.empty()) return false;
            const auto& Point{Path.mPoints.front()};
            if (std::hypot(Point.x - Feet.x, Point.y - Feet.y) > .1f) return false;
            Feet.z = Point.z;
            return true;
        }
        const FVector ClaudePivot{0, 0, 0.90f};
        // 로고에서 떼어 낸 획의 원점과 끝점(로고 로컬 좌표).
        const FVector ClaudeRayCenter{-0.28497f, -0.18452f, 1.46809f};
        const FVector ClaudeRayTip{-0.43641f, -0.18752f, 1.78928f};
        // 원본 로고 평면의 법선. FBX 자체에 18도 기울기가 들어 있다.
        const FVector ClaudeFront{0, -0.95106f, -0.30902f};

        Index_t FindTrack(const Asset::UAnimSequence* clip, const char* name) {
            if (!clip) return InvalidIndex;
            const auto& tracks = clip->GetDataModel().GetBoneAnimationTracks();
            for (Index_t i = 0; i < static_cast<Index_t>(tracks.size()); ++i) {
                if (tracks[i].mName == name) return i;
            }
            return InvalidIndex;
        }

        float RotorTravel(const Asset::UAnimSequence& clip, Index_t track, float from, float to) {
            return clip.GetRootTrackTransform(track, from).mRotation.AngularDistance(
                clip.GetRootTrackTransform(track, to).mRotation);
        }

        Engine::UStaticMeshComponent* AddProp(ATDUnit& unit, const char* name, const char* path) {
            auto part = CoreUObject::NewObject<Engine::UStaticMeshComponent>();
            auto* mesh = part.get();
            mesh->SetName(name);
            mesh->SetCollisionPreset(PhysicsRuntime::ECollisionPreset::NoCollision);
            mesh->SetRaycastEnabled(false);
            if (!unit.AddComponent(std::move(part))) return nullptr;
            mesh->SetAttachParent(unit.GetRootComponent());
            mesh->SetMeshPath(path);
            return mesh;
        }

        Engine::UParticleSystemComponent* AddEffect(Engine::AActor& unit, const char* name, const char* path) {
            auto part = CoreUObject::NewObject<Engine::UParticleSystemComponent>();
            auto* effect = part.get();
            effect->SetName(name);
            effect->SetAutoActivate(false);
            effect->SetRaycastEnabled(false);
            if (!unit.AddComponent(std::move(part))) return nullptr;
            effect->SetTemplatePath(path);
            return effect;
        }

        // 화면 밖 유닛의 타격음은 생략된다. 종류별 규칙은 ETDSoundKind에 있다.
        void PlayBattleCue(Engine::AActor& unit, const wchar_t* clip, ETDSoundKind kind = ETDSoundKind::Combat, float pitch = 1.f) {
            if (auto* hud = CoreUObject::Cast<ATDBattlefieldHUD>(unit.GetWorld()->GetHUD())) {
                hud->PlayUnitSound(clip, unit.GetActorLocation(), kind, 0.f, pitch);
            }
        }
    }

    void ATDChromeDino::PlayAttackMotion(UAttackComponent& Attack) {
        const auto* Target{Attack.GetTarget()};
        if (!Target || !mChargePath.empty()) return;
        FVector Feet{GetActorLocation()};
        Feet.z -= GetCapsuleComponent()->GetScaledCapsuleHalfHeight().GetBase();
        mDirection = Target->GetActorLocation() - Feet;
        mDirection.z = 0.f;
        if (mDirection.LengthSquared() < .0001f) return;
        mDirection = mDirection.Normalized();
        mChargePath.push_back(Feet);
        // Freeze the walkable straight line once. Neither the warning nor the dash homes in.
        for (int I{}; I < 14; ++I) {
            FVector Next{mChargePath.back() + mDirection * ChargeStep};
            if (!ProjectChargeStep(*GetWorld(), Next)) break;
            mChargePath.push_back(Next);
            if (!CoreUObject::Cast<ATDUnit>(Target)) {
                FBox Box;
                if (Target->ComputeActorWorldBounds(Box) &&
                    Next.x >= Box.mMinimum.x - ChargeRadius && Next.x <= Box.mMaximum.x + ChargeRadius &&
                    Next.y >= Box.mMinimum.y - ChargeRadius && Next.y <= Box.mMaximum.y + ChargeRadius) break;
            }
        }
        if (mChargePath.size() == 1) { mChargePath.clear(); return; }
        ConsumeMovementInputVector();
        GetCharacterMovement()->StopMovementImmediately();
        mWindup = 1.f;
        ShowChargeMarkers();
        mCrouch = .19f;
        GetMesh()->MoveComponent({0, 0, -mCrouch}, false);
        PlayBattleCue(*this, L"Dino_Warning.wav", ETDSoundKind::Warning);
    }

    void ATDChromeDino::ShowChargeMarkers() {
        const size_t Last{mChargePath.size() - 1};
        const size_t Count{(Last + 3) / 4};
        const auto* Scene{GetWorld()->GetPhysicsScene()};
        const auto FloorPoint = [Scene](FVector Point) {
            PhysicsRuntime::FBodySweepHit Hit;
            if (Scene && Scene->SweepSphere(Point + FVector{0, 0, 1}, {0, 0, -2},
                    Core::FLength::FromBase(.01f), Hit, [](const PhysicsRuntime::FBodyInstance& Body) {
                        return !CoreUObject::Cast<Engine::ULandscapeHeightfieldCollisionComponent>(Body.GetOwnerComponent());
                    }) && Hit.mImpactNormal.z > .3f) {
                Point.z = Hit.mImpactPoint.z;
            }
            return Point;
        };
        const FVector Side{-mDirection.y, mDirection.x, 0};
        const float LengthScale{std::min(1.f, Last * ChargeStep / .65f)};
        for (size_t I{1}; I <= Count; ++I) {
            const FVector Tip{FloorPoint(mChargePath[I * Last / Count])};
            // The tip and both wings can sit on different terrain triangles.
            const FVector Back{Tip - mDirection * (.65f * LengthScale)};
            const FVector LeftFoot{FloorPoint(Back + Side * ChargeRadius)};
            const FVector RightFoot{FloorPoint(Back - Side * ChargeRadius)};
            const FVector Forward{(Tip - (LeftFoot + RightFoot) * .5f).Normalized()};
            const FVector Normal{Forward.Cross(LeftFoot - RightFoot).Normalized()};
            const FVector Right{Normal.Cross(Forward)};
            FMatrix Basis{FMatrix::Identity()};
            Basis(0,0) = Forward.x; Basis(0,1) = Forward.y; Basis(0,2) = Forward.z;
            Basis(1,0) = Right.x;   Basis(1,1) = Right.y;   Basis(1,2) = Right.z;
            Basis(2,0) = Normal.x;  Basis(2,1) = Normal.y;  Basis(2,2) = Normal.z;

            auto* Marker{CoreUObject::Cast<Engine::AStaticMeshActor>(GetWorld()->SpawnActor(Engine::AStaticMeshActor::StaticClass()))};
            if (!Marker) continue;
            Marker->SetActorTransform({Tip + FVector{0, 0, .025f}, Basis.GetQuaternion(), {LengthScale, 1, 1}});
            auto* Mesh{Marker->GetStaticMeshComponent()};
            Mesh->SetCollisionEnabled(false);
            Mesh->SetRaycastEnabled(false);
            Mesh->SetCastShadow(false);
            Mesh->SetMeshPath("Meshes/DinoChargeChevron.masset");
            Mesh->SetMaterialPath("Materials/AttackRed.masset");
            mChargeMarkers.push_back(Marker);
        }
    }

    void ATDChromeDino::ClearChargeMarkers() {
        for (const auto& Ref : mChargeMarkers) {
            if (auto* Marker{Ref.Get()}; Marker && !Marker->IsPendingDestroy()) {
                Marker->SetVisible(false);
                Marker->Destroy();
            }
        }
        mChargeMarkers.clear();
    }

    void ATDChromeDino::EndPlay() {
        ClearChargeMarkers();
        for (const auto& slot : mImpactDust) {
            if (auto* dust = slot.Get()) dust->GetOwner()->Destroy();
        }
        mImpactDust.clear();
        ATDUnit::EndPlay();
    }

    void ATDChromeDino::EndCharge() {
        ClearChargeMarkers();
        if (mCrouch > 0.f) GetMesh()->MoveComponent({0, 0, mCrouch}, false);
        mCrouch = mWindup = mTravel = 0.f;
        mChargePath.clear();
        mChargeHits.clear();
    }

    void ATDChromeDino::OnQuestionStun() {
        // 예고 중이거나 달리던 돌진이 물음표에 끊기면 꺼지는 소리를 낸다. 화면 밖이어도 작게 들린다.
        if (mWindup > 0.f || mTravel > 0.f) PlayBattleCue(*this, L"Coach_CancelFizzle", ETDSoundKind::Warning);
        EndCharge();
    }

    bool ATDChromeDino::EnableRagdoll() {
        EndCharge();
        return ATDUnit::EnableRagdoll();
    }

    void ATDChromeDino::PlayImpactDust(const FVector& GroundPoint) {
        Engine::UParticleSystemComponent* dust{};
        for (const auto& slot : mImpactDust) {
            if (auto* effect = slot.Get(); effect && effect->HasCompleted()) {
                dust = effect;
                break;
            }
        }
        if (!dust) {
            auto* actor = CoreUObject::Cast<Engine::AParticleSystemActor>(
                GetWorld()->SpawnActor(Engine::AParticleSystemActor::StaticClass()));
            if (!actor) return;
            dust = actor->GetParticleSystemComponent();
            dust->SetRaycastEnabled(false);
            dust->SetTemplatePath("Particles/DinoImpactDust.masset");
            mImpactDust.push_back(dust);
        }
        FTransform transform;
        transform.mLocation = GroundPoint;
        transform.mRotation = mDirection.Rotation().Quaternion();
        dust->SetTransform(transform);
        dust->ActivateSystem(true);
    }

    void ATDChromeDino::HitAlongStep(const FVector& From, const FVector& To) {
        const auto* Mode{ATDGameMode::Get(this)};
        if (!Mode) return;
        const float Length{std::hypot(To.x - From.x, To.y - From.y)};
        for (auto* Health : Mode->GetCombatants()) {
            if (!Health || Health->IsDead() || Health->GetTeam() != ETeam::Ally) continue;
            auto* Victim{Health->GetOwner()};
            if (!Victim || Victim->IsPendingDestroy()) continue;
            const auto Ref{CoreUObject::MakeObjectRef(Victim)};
            if (std::find(mChargeHits.begin(), mChargeHits.end(), Ref) != mChargeHits.end()) continue;
            const FVector Center{Victim->GetActorLocation()};
            FVector Nearest{From + mDirection * std::clamp((Center - From).Dot(mDirection), 0.f, Length)};
            auto* Unit{CoreUObject::Cast<ATDUnit>(Victim)};
            float Radius{ChargeRadius};
            FVector Contact{Center};
            if (Unit) {
                Radius += Unit->GetCapsuleComponent()->GetScaledCapsuleRadius().GetBase();
                const float Half{Unit->GetCapsuleComponent()->GetScaledCapsuleHalfHeight().GetBase()};
                if (Center.z - Half > std::max(From.z, To.z) + 1.f || Center.z + Half < std::min(From.z, To.z)) continue;
            } else {
                FBox Box;
                if (!Victim->ComputeActorWorldBounds(Box)) continue;
                Contact.x = std::clamp(Nearest.x, Box.mMinimum.x, Box.mMaximum.x);
                Contact.y = std::clamp(Nearest.y, Box.mMinimum.y, Box.mMaximum.y);
            }
            if (std::hypot(Contact.x - Nearest.x, Contact.y - Nearest.y) > Radius) continue;
            mChargeHits.push_back(Ref);
            const float Along = Length > 0.f ? std::clamp((Contact - From).Dot(mDirection) / Length, 0.f, 1.f) : 0.f;
            PlayImpactDust({Contact.x, Contact.y, From.z + (To.z - From.z) * Along});
            Health->ReceiveDamage({GetAttackComponent()->GetDamage(), this, Contact});
            if (Unit && !Health->IsDead()) {
                FVector Side{-mDirection.y, mDirection.x, 0};
                if ((Center - Nearest).Dot(Side) < 0) Side = -Side;
                Unit->AddActorWorldOffset(Side * .85f, true);
            }
            PlayBattleCue(*this, L"Dino_Hit.wav");
        }
    }

    void ATDChromeDino::Tick(float dt) {
        if (mChargePath.empty() || GetState() == EUnitState::Dead || IsQuestionStunned()) {
            ATDUnit::Tick(dt);
            return;
        }
        Engine::ACharacter::Tick(dt);
        if (mWindup > 0.f) {
            const float Remaining{mWindup};
            mWindup = std::max(0.f, mWindup - dt);
            if (mWindup > 0.f) return;
            dt -= Remaining;
            ClearChargeMarkers();
            GetMesh()->MoveComponent({0, 0, mCrouch}, false);
            mCrouch = 0.f;
            PlayOneShot("Maps/AllStarShowcase/Rigged/ChromeDino/Animations/ChromeDino_Anim_ChromeDinoRig_CactusJump.masset");
            PlayBattleCue(*this, L"Dino_Jump.wav");
        }
        const float Last{static_cast<float>(mChargePath.size() - 1)};
        const float Next{std::min(Last, mTravel + dt * 10.f / ChargeStep)};
        const auto Point = [&](float Step) {
            const auto I{static_cast<size_t>(Step)};
            return mChargePath[I] + (mChargePath[std::min(I + 1, mChargePath.size() - 1)] - mChargePath[I]) * (Step - I);
        };
        const FVector From{Point(mTravel)}, To{Point(Next)};
        SetActorLocation(To + FVector{0,0,GetCapsuleComponent()->GetScaledCapsuleHalfHeight().GetBase()});
        HitAlongStep(From, To);
        mTravel = Next;
        if (Next >= Last) EndCharge();
    }

    void ATDCoach::BeginPlay() {
        ATDUnit::BeginPlay();
        if (IsSpawnTemplate()) return;
        FitAttackAnimationToCooldown();
        GetMesh()->SetAlwaysUpdatePose(true);
        mAuraEffect = AddEffect(*this, "CoachAura", "Particles/CoachAura.masset");
        if (auto* aura = mAuraEffect.Get()) {
            FVector feet = GetActorLocation();
            feet.z -= GetCapsuleComponent()->GetScaledCapsuleHalfHeight().GetBase();
            aura->SetAttachParent(GetRootComponent());
            aura->SetTransform({feet, FQuat{}, {1, 1, 1}});
            aura->ActivateSystem();
        }
        for (const auto& Part : GetComponents()) {
            if (auto* Command = CoreUObject::Cast<UCommandableComponent>(Part.get())) {
                Command->GetOnSelectionChanged().AddDynamic(this, &ATDCoach::ShowAuraRange);
                ShowAuraRange(Command->IsSelected());
                break;
            }
        }
    }

    void ATDCoach::ShowAuraRange(bool Selected) {
        if (Selected && !mAuraRange.Get() && GetState() != EUnitState::Dead) {
            mAuraRange = AddProp(*this, "CoachAuraRange", "Meshes/TowerRange.masset");
            if (auto* Ring = mAuraRange.Get()) {
                Ring->SetCastShadow(false);
                Ring->SetMaterialPath("Materials/SelectionRingGreen.masset");
                FVector Feet = GetActorLocation();
                Feet.z -= GetCapsuleComponent()->GetScaledCapsuleHalfHeight().GetBase();
                const float Diameter = 2 * Balance::CoachAuraRadius;
                Ring->SetTransform({Feet, FQuat{}, {Diameter, Diameter, 1}});
            }
        }
        if (auto* Ring = mAuraRange.Get()) Ring->SetHiddenInGame(!Selected || GetState() == EUnitState::Dead);
    }

    bool ATDCoach::CanAsk(const ATDUnit* target) const {
        if (!target || target->IsPendingDestroy() || target->GetWorld() != GetWorld() ||
            IsSpawnTemplate() || GetState() == EUnitState::Dead || IsQuestionStunned() || mQuestionCooldown > 0) return false;
        auto* health = Combat::FindHealth(target);
        return health && health->IsLivingEnemy() && !target->IsSpawnTemplate() &&
            (target->GetActorLocation() - GetActorLocation()).LengthSquared() <= QuestionRange * QuestionRange;
    }

    bool ATDCoach::TryAsk(ATDUnit* target) {
        if (!CanAsk(target)) return false;
        ATDUnit::HandleCommand({ECommandType::Stop, {}, {}});
        FaceTarget(*target);
        mQuestionTarget = target;
        mQuestionCooldown = 4.0f;
        PlayOneShot("Maps/AllStarShowcase/Rigged/Coach/Animations/Coach_Why.masset");
        return true;
    }

    void ATDCoach::HandleCommand(const FUnitCommand& command) {
        if (command.Type == ECommandType::Attack) {
            TryAsk(CoreUObject::Cast<ATDUnit>(command.Target.Get()));
            return;
        }
        mQuestionTarget = {};
        ATDUnit::HandleCommand(command);
    }

    void ATDCoach::Tick(float dt) {
        ATDUnit::Tick(dt);
        if (GetState() == EUnitState::Dead && mAuraRange.Get()) ShowAuraRange(false);
        mQuestionCooldown = std::max(0.0f, mQuestionCooldown - dt);
        if (GetState() == EUnitState::Dead || IsQuestionStunned()) {
            mQuestionTarget = {};
        }
    }

    void ATDCoach::HandleAnimNotify(const Core::FString& name) {
        if (name != "AskRelease") return;
        auto* target = mQuestionTarget.Get();
        mQuestionTarget = {};
        if (!target || target->IsPendingDestroy() || target->GetState() == EUnitState::Dead ||
            GetState() != EUnitState::Idle || IsQuestionStunned()) return;
        FTransform hand;
        auto* mesh = GetMesh();
        if (!mesh->GetBoneWorldTransform(mesh->GetBoneIndex("Bip01 R Hand"), hand)) return;
        auto* shot = CoreUObject::Cast<ATDCoachQuestion>(GetWorld()->SpawnActor(ATDCoachQuestion::StaticClass()));
        if (shot) {
            shot->Launch(hand.mLocation, *target, mNextMark);
            mNextMark = mNextMark == ECoachMark::Question ? ECoachMark::Exclamation : ECoachMark::Question;
            PlayBattleCue(*this, L"Coach_QuestionLaunch");
        }
    }

    bool ATDCoachQuestion::InitializeDefaultComponents() {
        return AddComponent(CoreUObject::NewObject<Engine::USceneComponent>());
    }

    void ATDCoachQuestion::Launch(const FVector& origin, ATDUnit& target, ECoachMark mark) {
        mMark = mark;
        mOrigin = origin;
        mTarget = &target;
        mDuration = std::clamp((target.GetActorLocation() - origin).Length() / 9.0f, .24f, .72f);
        SetActorLocation(origin);
        mWake = AddEffect(*this, "QuestionRibbon", "Particles/CoachQuestionWake.masset");
        mGlyph = AddEffect(*this, "FlyingQuestion", mark == ECoachMark::Question
            ? "Particles/CoachQuestionFlight.masset" : "Particles/CoachExclamationFlight.masset");
        for (auto* effect : {mWake.Get(), mGlyph.Get()}) {
            if (!effect) continue;
            effect->SetTransform({origin, FQuat{}, {1,1,1}});
            effect->ActivateSystem(true);
        }
    }

    void ATDCoachQuestion::Tick(float dt) {
        Engine::AActor::Tick(dt);
        if (mImpactRemaining > 0) {
            mImpactRemaining -= dt;
            if (mImpactRemaining <= 0) Destroy();
            return;
        }
        auto* target = mTarget.Get();
        if (!target || target->IsPendingDestroy() || target->GetState() == EUnitState::Dead) {
            Destroy();
            return;
        }
        mElapsed += dt;
        const float t = std::min(1.0f, mElapsed / mDuration);
        const FVector end = target->GetActorLocation() + FVector{0, 0, .32f};
        const float height = std::min(.72f, mDuration * 1.2f);
        SetActorLocation(mOrigin.Lerp(end, t) + FVector{0, 0, 4.0f * height * t * (1.0f - t)});
        if (t < 1.0f) return;

        target->ApplyQuestionStun(mMark);
        PlayBattleCue(*target, L"Coach_QuestionHit");
        if (auto* glyph = mGlyph.Get()) glyph->SetHiddenInGame(true);
        if (auto* wake = mWake.Get()) wake->DeactivateSystem();
        if (auto* impact = AddEffect(*this, "QuestionImpact", "Particles/CoachQuestionImpact.masset")) {
            // 접촉 링을 몸 표면 앞에 그려 획이나 메시가 반쪽을 가리지 않게 한다.
            const auto* camera = GetWorld()->GetPlayerCameraManager();
            const FVector front = camera ? (camera->GetCameraLocation() - end).Normalized() * .65f : FVector{};
            impact->SetTransform({end + front, FQuat{}, {1,1,1}});
            impact->ActivateSystem(true);
        }
        mTarget = {};
        mImpactRemaining = .35f;
    }

    void ATDTrainee::CopySpawnSettingsFrom(const ATDUnit& unitTemplate) {
        ATDUnit::CopySpawnSettingsFrom(unitTemplate);
        FRandomStream random;
        random.GenerateNewSeed();
        const int roll = random.RandRange(1, 100);
        const Core::FString prefix = TraineeLabs[roll <= 45 ? 0 : roll <= 80 ? 1 : 2].Mesh;
        GetMesh()->SetMeshPath(prefix + ".masset");
        GetMesh()->SetSkeletonPath(prefix + "_Skeleton.masset");
    }

    void ATDTrainee::BeginPlay() {
        ATDUnit::BeginPlay();
        if (IsSpawnTemplate()) return;
        FitAttackAnimationToCooldown();
        // 선배치 유닛과 생산 유닛 모두 확정된 메시에서 카드 정보를 가져온다.
        for (const auto& lab : TraineeLabs) {
            if (GetMesh()->GetMeshPath() != Core::FString(lab.Mesh) + ".masset") continue;
            mDeathVoice = lab.DeathVoice;
            for (const auto& part : GetComponents()) {
                if (auto* command = CoreUObject::Cast<UCommandableComponent>(part.get())) {
                    command->SetCardName(lab.CardName);
                    command->SetSelectionVoice(lab.SelectionVoice);
                    command->SetLabStripeColor(lab.StripeColor);
                    command->SetHudIconPath(lab.Portrait);
                    break;
                }
            }
            break;
        }
        mKeycaps = AddEffect(*this, "Keycaps", "Particles/KeyboardHit.masset");
        if (auto* attack = GetAttackComponent()) {
            attack->GetOnAttackFired().AddDynamic(this, &ATDTrainee::OnKeyboardHit);
        }
    }

    void ATDTrainee::HandleDeath(Engine::AActor* killer) {
        if (mDeathVoice) PlayBattleCue(*this, mDeathVoice, ETDSoundKind::Voice);
        ATDUnit::HandleDeath(killer);
    }

    // 교육생 말고는 대사가 없으니 사망음은 타격음처럼 화면 안에서만 낸다.
    void ATDCoach::HandleDeath(Engine::AActor* killer) {
        if (auto* aura = mAuraEffect.Get()) aura->ResetParticles();
        PlayBattleCue(*this, L"Coach_Death");
        ATDUnit::HandleDeath(killer);
    }
    void ATDGPT::HandleDeath(Engine::AActor* killer) {
        PlayBattleCue(*this, L"GPT_Death");
        ATDUnit::HandleDeath(killer);
    }
    void ATDGemini::HandleDeath(Engine::AActor* killer) {
        PlayBattleCue(*this, L"Gemini_Death");
        ATDUnit::HandleDeath(killer);
    }
    void ATDClaude::HandleDeath(Engine::AActor* killer) {
        PlayBattleCue(*this, L"Claude_Death");
        ATDUnit::HandleDeath(killer);
    }
    void ATDChromeDino::HandleDeath(Engine::AActor* killer) {
        PlayBattleCue(*this, L"Dino_Death");
        ATDUnit::HandleDeath(killer);
    }

    void ATDTrainee::OnKeyboardHit(Engine::AActor* target) {
        PlayBattleCue(*this, L"Trainee_KeyHit");
        PlayBattleCue(*this, L"Trainee_KeycapRattle");
        if (auto* effect = mKeycaps.Get()) {
            FTransform hit;
            const FVector towardTrainee = (GetActorLocation() - target->GetActorLocation()).Normalized();
            hit.mLocation = target->GetActorLocation() + towardTrainee * 0.48f + FVector{0, 0, 0.15f};
            effect->SetTransform(hit);
            effect->ActivateSystem(true);
        }
    }

    ATDClaude::ATDClaude() {
        SetCorpseLifeSpan(10.0f);
    }

    bool ATDClaude::InitializeDefaultComponents() {
        if (!ATDUnit::InitializeDefaultComponents()) return false;
        auto* mesh = GetMesh();
        mesh->SetMeshPath("Characters/Claude/Claude.masset");
        mesh->SetSkeletonPath("Characters/Claude/Claude_Skeleton.masset");
        return true;
    }

    void ATDClaude::BeginPlay() {
        ATDUnit::BeginPlay();
        if (IsSpawnTemplate()) return;
        auto* mesh = GetMesh();
        mStrokeBone = mesh->GetBoneIndex("Stroke");
        FTransform bind;
        if (mesh->GetBoneWorldTransform(mStrokeBone, bind)) {
            mStrokeBindRotation = bind.GetRelativeTransform(mesh->GetTransform()).mRotation;
        }
        mTrail = AddEffect(*this, "SpinTrail", "Particles/ClaudeTrail.masset");
        mFlash = AddEffect(*this, "ReleaseFlash", "Particles/ClaudeFlash.masset");
        if (auto* assets = GetWorld()->GetAssets()) {
            Core::FString error;
            mIdleClip = assets->LoadAnimSequence("Characters/Claude/Animations/Claude_Anim_ClaudeRig_Idle.masset", error);
            mCastClip = assets->LoadAnimSequence("Characters/Claude/Animations/Claude_Anim_ClaudeRig_StrokeCast.masset", error);
            mIdleRotor = FindTrack(mIdleClip.Get(), "Rotor");
            mCastRotor = FindTrack(mCastClip.Get(), "Rotor");
            mAimBlend = FindTrack(mCastClip.Get(), "AimBlend");
            if (auto* clip = mCastClip.Get()) {
                for (const auto& event : clip->GetNotifies()) {
                    if (event.mName == "StrokeRelease") mReleaseAt = static_cast<float>(event.mTime);
                    if (event.mName == "StrokeReturn") mReturnAt = static_cast<float>(event.mTime);
                }
            }
        }
        if (auto* attack = GetAttackComponent()) {
            attack->SetProjectileClass(ATDClaudeStroke::StaticClass());
        }
    }

    void ATDClaude::PlayAttackMotion(UAttackComponent& attack) {
        if (!mCastClip.Get() || mCastRotor == InvalidIndex || mAimBlend == InvalidIndex || mReleaseAt <= 0) {
            attack.Fire();
            return;
        }
        mShotTarget = attack.GetTarget();
        mWindup = mReleaseAt;
        mRayReturnDelay = 0;
        PlayBattleCue(*this, L"Claude_Charge");
        GetMesh()->SetSlotMaterialPath(1, ClaudeHotStroke);
        if (auto* trail = mTrail.Get()) trail->ActivateSystem(true);
    }

    void ATDClaude::OnQuestionStun() {
        if (mWindup <= 0) return;
        mWindup = 0;
        mShotTarget = {};
        if (auto* trail = mTrail.Get()) trail->DeactivateSystem();
        GetMesh()->SetSlotMaterialPath(1, "");
    }

    bool ATDClaude::EnableRagdoll() {
        mWindup = 0;
        if (auto* trail = mTrail.Get()) trail->DeactivateSystem();
        GetMesh()->SetSlotMaterialPath(1, "");
        GetMesh()->ResetPose();
        return ATDUnit::EnableRagdoll();
    }

    void ATDClaude::Tick(float dt) {
        ATDUnit::Tick(dt);
        if (IsSpawnTemplate() || GetState() == EUnitState::Dead || mStrokeBone == InvalidIndex) return;
        auto* logo = GetMesh();

        constexpr float pi = std::numbers::pi_v<float>;
        bool release = false;
        mRayReturnDelay = std::max(0.0f, mRayReturnDelay - dt);
        float turn = 0;
        float draw = 0;
        if (mWindup > 0) {
            if (IsQuestionStunned() || GetState() != EUnitState::Attack || !mShotTarget.Get() || GetValidTarget() != mShotTarget.Get()) {
                mWindup = 0;
            } else {
                const float before = mReleaseAt - mWindup;
                mWindup = std::max(0.0f, mWindup - dt);
                const float elapsed = mReleaseAt - mWindup;
                const auto& clip = *mCastClip.Get();
                turn = RotorTravel(clip, mCastRotor, before, elapsed);
                draw = std::clamp(clip.GetRootTrackTransform(mAimBlend, elapsed).mScale.x - 1.0f, 0.0f, 1.0f);
                release = mWindup <= 0;
            }
            if (mWindup <= 0) {
                if (auto* trail = mTrail.Get()) trail->DeactivateSystem();
                logo->SetSlotMaterialPath(1, "");
            }
        }

        if (!IsQuestionStunned() && mWindup == 0 && !release && mIdleRotor != InvalidIndex) {
            const auto& idle = *mIdleClip.Get();
            const float next = std::fmod(mIdleTime + dt, static_cast<float>(idle.GetPlayLength()));
            turn = RotorTravel(idle, mIdleRotor, mIdleTime, next);
            mIdleTime = next;
        }
        mAngle = std::fmod(mAngle + turn, 2 * pi);
        // 전방으로 향하면서 RTS 카메라에서도 획이 읽히도록 정면을 위로 30도 든다.
        const FQuat faceForward{FRotator{0, 90, 0}};
        const FQuat tilt{FVector{1, 0, 0}, -48.0f * pi / 180.0f};
        const FQuat spin{ClaudeFront, mAngle};
        FTransform pose;
        pose.mScale = {0.78f, 0.78f, 0.78f};
        pose.mRotation = GetActorTransform().mRotation * faceForward * tilt * spin;
        const FVector center = GetActorLocation() + FVector{0, 0, 0.22f};
        pose.mLocation = center - pose.TransformVector(ClaudePivot);
        logo->SetTransform(pose);
        FTransform rayPose = pose;
        rayPose.mLocation = pose.TransformPosition(ClaudeRayCenter);
        if (draw > 0) {
            // 회전이 멈춘 뒤 한 획만 로고 앞에 빼서, 날아갈 방향으로 먼저 겨눈다.
            const FVector toTarget = mShotTarget.Get()->GetActorLocation() - center;
            const FVector heading = toTarget.Normalized();
            const FVector ready = center + heading * std::min(0.86f, toTarget.Length() * 0.40f);
            rayPose.mLocation = rayPose.mLocation.Lerp(ready, draw);
            const FQuat localAxis = (ClaudeRayTip - ClaudeRayCenter).Rotation().Quaternion();
            rayPose.mRotation = pose.mRotation.Slerp(heading.Rotation().Quaternion() * localAxis.Inverse(), draw);
        }
        if (release) {
            GetAttackComponent()->FireFrom(rayPose.mLocation);
            PlayBattleCue(*this, L"Claude_Stroke");
            if (auto* flash = mFlash.Get()) {
                flash->SetTransform(rayPose);
                flash->ActivateSystem(true);
            }
            mRayReturnDelay = std::max(0.0f, mReturnAt - mReleaseAt);
        }
        const bool poseStroke = draw > 0 || mRayReturnDelay > 0;
        FTransform root;
        if ((poseStroke || mStrokePosed) && logo->GetBoneWorldTransform(0, root)) {
            FTransform stroke = rayPose;
            stroke.mRotation = rayPose.mRotation * mStrokeBindRotation;
            if (mRayReturnDelay > 0) stroke.mScale *= .001f;
            auto locals = logo->GetPose().GetLocalTransforms();
            locals[mStrokeBone] = stroke.GetRelativeTransform(root).ToMatrix();
            logo->SetAnimatedLocalPose(std::move(locals));
            mStrokePosed = poseStroke;
        }
        if (auto* trail = mTrail.Get()) {
            FTransform tip;
            tip.mLocation = rayPose.TransformPosition(ClaudeRayTip - ClaudeRayCenter);
            trail->SetTransform(tip);
        }
    }

    namespace {
        struct FGPTReplyLine {
            const char* Frames[5];
            const char* Impact;
        };
        constexpr FGPTReplyLine ReplyLines[] = {
            {{"Textures/GPT/Reply1.masset", "Textures/GPT/Reply2.masset", "Textures/GPT/Reply3.masset",
              "Textures/GPT/Reply4.masset", "Textures/GPT/Reply5.masset"}, "Particles/GPTReplyImpact.masset"},
            {{"Textures/GPT/LearnReply1.masset", "Textures/GPT/LearnReply2.masset", "Textures/GPT/LearnReply3.masset",
              "Textures/GPT/LearnReply4.masset", "Textures/GPT/LearnReply5.masset"}, "Particles/GPTLearnImpact.masset"}
        };

        Engine::UBillboardComponent* AddReplyBillboard(Engine::AActor& owner) {
            auto part = CoreUObject::NewObject<Engine::UBillboardComponent>();
            auto* sprite = part.get();
            sprite->SetName("ReplyBubble");
            sprite->SetRaycastEnabled(false);
            sprite->SetCollisionPreset(PhysicsRuntime::ECollisionPreset::NoCollision);
            sprite->SetSize({2.04f, .795f});
            sprite->SetHiddenInGame(true);
            return owner.AddComponent(std::move(part)) ? sprite : nullptr;
        }
    }

    void ATDGPT::BeginPlay() {
        ATDUnit::BeginPlay();
        if (IsSpawnTemplate()) return;
        mDraft = AddReplyBillboard(*this);
        if (auto* draft = mDraft.Get()) {
            draft->SetAttachParent(GetRootComponent());
            draft->SetTransform({GetActorLocation() + FVector{0, 0, 1.39f}, FQuat{}, {1,1,1}});
        }
        if (auto* attack = GetAttackComponent()) attack->SetProjectileClass(ATDGPTReply::StaticClass());
    }

    void ATDGPT::PlayAttackMotion(UAttackComponent& attack) {
        ClearReply();
        mReplyTarget = attack.GetTarget();
        ATDUnit::PlayAttackMotion(attack);
    }

    void ATDGPT::ClearReply() {
        if (auto* draft = mDraft.Get()) draft->SetHiddenInGame(true);
        mReplyTarget.Reset();
    }

    void ATDGPT::OnQuestionStun() { ClearReply(); }

    void ATDGPT::Tick(float dt) {
        ATDUnit::Tick(dt);
        if (mReplyTarget.IsValid() && (GetState() != EUnitState::Attack || GetValidTarget() != mReplyTarget.Get())) ClearReply();
        else if (!mReplyTarget.IsValid()) {
            if (auto* draft = mDraft.Get(); draft && !draft->IsHiddenInGame()) draft->SetHiddenInGame(true);
        }
    }

    void ATDGPT::HandleAnimNotify(const Core::FString& name) {
        auto* target = mReplyTarget.Get();
        if (!target || GetState() != EUnitState::Attack || IsQuestionStunned() || GetValidTarget() != target) return;
        auto* attack = GetAttackComponent();
        if (!attack || attack->GetTarget() != target) return;
        auto* draft = mDraft.Get();
        if (!draft) return;
        if (name == "AttackHit") {
            ClearReply();
            attack->FireFrom(draft->GetTransform().mLocation);
            mReplyIndex = (mReplyIndex + 1) % std::size(ReplyLines);
            PlayBattleCue(*this, L"GPT_Pop");
            return;
        }
        constexpr const char* keys[] = {"Type1", "Type2", "Type3", "Type4"};
        constexpr float pitches[] = {.86f, .98f, 1.12f, 1.28f};
        for (size_t i = 0; i < std::size(keys); ++i) {
            if (name != keys[i]) continue;
            draft->SetTexturePath(ReplyLines[mReplyIndex].Frames[i]);
            draft->SetHiddenInGame(false);
            PlayBattleCue(*this, L"GPT_Letter", ETDSoundKind::Combat, pitches[i]);
            break;
        }
    }

    bool ATDGPTReply::InitializeDefaultComponents() {
        return AddReplyBillboard(*this) != nullptr;
    }

    void ATDGPTReply::Launch(Engine::AActor* target, const FVector& aimPoint, const FDamageInfo& info, float splash, ETeam team) {
        ATDProjectile::Launch(target, aimPoint, info, splash, team);
        if (const auto* caster = CoreUObject::Cast<ATDGPT>(info.Instigator.Get())) mReplyIndex = caster->GetReplyIndex();
        auto* bubble = static_cast<Engine::UBillboardComponent*>(GetRootComponent());
        bubble->SetTexturePath(ReplyLines[mReplyIndex].Frames[4]);
        bubble->SetHiddenInGame(false);
    }

    void ATDGPTReply::FinishImpact(bool hit) {
        static_cast<Engine::UBillboardComponent*>(GetRootComponent())->SetHiddenInGame(true);
        if (hit) {
            PlayBattleCue(*this, L"GPT_Hit");
            if (auto* burst = AddEffect(*this, "ReplyLetters", ReplyLines[mReplyIndex].Impact)) {
                burst->SetTransform({GetActorLocation(), FQuat{}, {1,1,1}});
                burst->ActivateSystem(true);
                mImpactRemaining = .52f;
                return;
            }
        }
        Destroy();
    }

    void ATDGPTReply::Tick(float dt) {
        ATDProjectile::Tick(dt);
        if (mImpactRemaining > 0) {
            mImpactRemaining -= dt;
            if (mImpactRemaining <= 0) Destroy();
        }
    }

    void ATDGemini::BeginPlay() {
        ATDUnit::BeginPlay();
        if (IsSpawnTemplate()) return;
        if (auto* attack = GetAttackComponent()) attack->SetProjectileClass(ATDGeminiStar::StaticClass());
        mReleaseFlash = AddEffect(*this, "StarRelease", "Particles/GeminiRelease.masset");
    }

    bool ATDGemini::EnableRagdoll() {
        // 마지막 충전 자세에서 로고의 기울기는 보존하고, 발사하지 않은 장식만 접는다.
        auto* mesh = GetMesh();
        auto locals = mesh->GetPose().GetLocalTransforms();
        for (const char* name : {"ChargeA", "ChargeB"}) {
            const auto index = mesh->GetBoneIndex(name);
            if (index < locals.size()) locals[index] = FTransform{{}, FQuat{}, {.001f,.001f,.001f}}.ToMatrix();
        }
        mesh->SetAnimatedLocalPose(std::move(locals));
        return ATDUnit::EnableRagdoll();
    }

    void ATDGemini::HandleAnimNotify(const Core::FString& name) {
        const bool first = name == "AttackHit";
        if (IsQuestionStunned() || (!first && name != "StarEcho") || GetState() != EUnitState::Attack) return;
        auto* attack = GetAttackComponent();
        if (!attack || !attack->GetTarget() || attack->GetTarget() != GetValidTarget()) return;
        FTransform muzzle;
        auto* mesh = GetMesh();
        if (!mesh->GetBoneWorldTransform(mesh->GetBoneIndex(first ? "ChargeA" : "ChargeB"), muzzle)) return;
        attack->FireFrom(muzzle.mLocation);
        // 한 크리스탈 음으로 "딩"을 내고 "링"은 5도 위(×1.498)로 올린다. 공격마다 기준음만 살짝 바꾼다.
        if (first) {
            static FRandomStream random = [] { FRandomStream r; r.GenerateNewSeed(); return r; }();
            mBellPitch = random.FRandRange(.97f, 1.03f);
        }
        PlayBattleCue(*this, L"Gemini_Bell", ETDSoundKind::Combat, first ? mBellPitch : mBellPitch * 1.498f);
        if (auto* flash = mReleaseFlash.Get()) {
            flash->SetTransform(FTransform{muzzle.mLocation, FQuat{}, FVector{1,1,1}});
            flash->ActivateSystem(true);
        }
    }

    bool ATDGeminiStar::InitializeDefaultComponents() {
        if (!ATDProjectile::InitializeDefaultComponents()) return false;
        auto* mesh = GetMeshComponent();
        mesh->SetMeshPath("Meshes/GeminiStar.masset");
        mesh->SetMaterialPath("");
        mesh->SetTransform(FTransform{});
        return true;
    }

    void ATDGeminiStar::Launch(Engine::AActor* target, const FVector& aimPoint, const FDamageInfo& info, float splash, ETeam team) {
        ATDProjectile::Launch(target, aimPoint, info, splash, team);
        auto pose = GetActorTransform();
        pose.mRotation = (aimPoint - pose.mLocation).Rotation().Quaternion();
        SetActorTransform(pose);
        mWake = AddEffect(*this, "PrismTrail", "Particles/GeminiTrail.masset");
        mImpact = AddEffect(*this, "StarImpact", "Particles/GeminiImpact.masset");
        if (auto* trail = mWake.Get()) {
            pose.mLocation += pose.mRotation.RotateVector({-.15f,0,0});
            trail->SetTransform(pose);
            trail->SetAttachParent(GetRootComponent());
            trail->ActivateSystem(true);
        }
    }

    void ATDGeminiStar::FinishImpact(bool hit) {
        GetMeshComponent()->SetHiddenInGame(true);
        if (auto* trail = mWake.Get()) trail->DeactivateSystem();
        if (hit) {
            PlayBattleCue(*this, L"Gemini_Hit");
            if (auto* burst = mImpact.Get()) {
                burst->SetTransform(FTransform{GetActorLocation(), FQuat{}, FVector{1,1,1}});
                burst->ActivateSystem(true);
            }
        }
        mFadeRemaining = .55f;
    }

    void ATDGeminiStar::Tick(float dt) {
        ATDProjectile::Tick(dt);
        if (mFadeRemaining >= 0) {
            mFadeRemaining -= dt;
            if (mFadeRemaining <= 0) Destroy();
        }
    }

    void ATDClaudeStroke::FinishImpact(bool hit) {
        if (hit) PlayBattleCue(*this, L"Claude_Hit");
        ATDProjectile::FinishImpact(hit);
    }

    bool ATDClaudeStroke::InitializeDefaultComponents() {
        if (!ATDProjectile::InitializeDefaultComponents()) return false;
        auto* mesh = GetMeshComponent();
        mesh->SetMeshPath("Meshes/ClaudeStroke.masset");
        mesh->SetMaterialPath(""); // 기본 투사체의 재질을 해제해 획 메시의 발광 재질을 사용한다.
        mesh->SetTransform(FTransform{});
        return true;
    }

    void ATDClaudeStroke::Launch(Engine::AActor* target, const FVector& aimPoint, const FDamageInfo& info, float splash, ETeam team) {
        ATDProjectile::Launch(target, aimPoint, info, splash, team);
        FTransform pose = GetActorTransform();
        pose.mRotation = (aimPoint - pose.mLocation).Rotation().Quaternion();
        SetActorTransform(pose);
        if (auto* wake = AddEffect(*this, "StrokeWake", "Particles/ClaudeWake.masset")) {
            pose.mLocation += pose.mRotation.RotateVector({-0.30f, 0, 0});
            wake->SetTransform(pose);
            wake->SetAttachParent(GetRootComponent());
            wake->ActivateSystem(true);
        }
    }
}
