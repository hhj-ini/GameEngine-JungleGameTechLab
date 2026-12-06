/**
 * @file ATDUnit.cpp
 * @brief 유닛 베이스의 구현입니다. 이동(M1)과 추적·공격 전환(M2)을 채웠고, 자동 탐색·공격 실행은 C의 전투 함수를 기다립니다.
 * @ingroup TowerDefense
 */

#include "TowerDefense/Units/ATDUnit.h"
#include "TowerDefense/Units/FNavMeshMovementProvider.h"
#include "TowerDefense/Units/FFlyingMovementProvider.h"
#include "TowerDefense/Fog/AFogOfWar.h"
#include "TowerDefense/Units/UAvoidanceDebugComponent.h"
#include "TowerDefense/Units/UFormationDebugComponent.h"
#include "TowerDefense/Combat/CombatLibrary.h"
#include "TowerDefense/Combat/ATDTower.h"
#include "TowerDefense/Combat/UAttackComponent.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Economy/ATDBase.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Economy/TowerDefenseBalance.h"
#include "TowerDefense/Input/UCommandableComponent.h"
#include "TowerDefense/Input/ATDBattlefieldHUD.h"
#include "Asset/Animation/UAnimSequence.h"
#include "Asset/USkeleton.h"
#include "Asset/USkeletalMesh.h"
#include "Asset/FAssetManager.h"
#include "Core/FilePath.h"
#include "Core/Math/FBox.h"
#include "Core/Stats.h"
#include "CoreUObject/Reflection/Cast.h"
#include "CoreUObject/Reflection/FProperty.h"
#include "CoreUObject/Reflection/UClass.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Engine/Animation/UAnimSingleNodeInstance.h"
#include "Engine/Component/UBillboardTextComponent.h"
#include "Engine/Component/UBoneParticleComponent.h"
#include "Engine/Component/UMeshComponent.h"
#include "Engine/Component/USkeletalMeshComponent.h"
#include "Engine/Component/USpringArmComponent.h"
#include "Engine/Component/UCharacterMovementComponent.h"
#include "Engine/Component/UCapsuleComponent.h"
#include "Engine/Landscape/ALandscapeProxy.h"
#include "TowerDefense/Units/ATDAllStarUnits.h"
#include "Engine/Component/UDecalComponent.h"
#include "PhysicsRuntime/CollisionTypes.h"
#include "PhysicsRuntime/FBodyInstance.h"
#include "PhysicsRuntime/UBodySetup.h"
#include "PhysicsRuntime/UPhysicsAsset.h"
#include <limits>
#include "Engine/AStaticMeshActor.h"
#include "Engine/ASkeletalMeshActor.h"
#include "Engine/Component/UStaticMeshComponent.h"
#include "TowerDefense/Combat/ATDLobProjectile.h"
#include <random>
#include "Engine/ULevel.h"
#include "Engine/Audio/FSoundPlayer.h"
#include "Engine/AParticleSystemActor.h"
#include "Engine/Component/UParticleSystemComponent.h"
#include "Engine/Component/ULuaScriptComponent.h"
#include <unordered_map>
#include "Engine/Navigation/NavigationPath.h"
#include "Engine/Navigation/UNavigationSystem.h"
#include "Core/Log/Log.h"
#include "Engine/UWorld.h"

#include <algorithm>
#include <span>
#include <cmath>

#include "Engine/Component/USkeletalMeshComponent.h"

namespace TowerDefense {

    namespace {
        /**
         * @brief 살아 있는(BeginPlay를 마치고 EndPlay 전인) 비템플릿 유닛 목록입니다.
         * @details 밀어내기·비켜 주기·충돌 예측이 예전에는 유닛마다 레벨의 모든 액터를 훑으며 Cast했습니다(유닛 수 × 액터 수).
         *          이제 유닛끼리만 훑습니다. 월드가 여러 개(에디터·PIE)일 수 있어 쓰는 쪽이 같은 월드인지 거릅니다.
         */
        Core::TArray<ATDUnit*> gActiveUnits{};

        /**
         * @brief gActiveUnits가 바뀔 때마다 올리는 번호입니다. 이웃 격자가 이 값으로 다시 만들지 판단합니다.
         */
        Uint64 gActiveUnitsGeneration{};

        void RegisterActiveUnit(ATDUnit* Unit) {
            if (std::find(gActiveUnits.begin(), gActiveUnits.end(), Unit) == gActiveUnits.end()) {
                gActiveUnits.push_back(Unit);
                ++gActiveUnitsGeneration;
            }
        }

        void UnregisterActiveUnit(ATDUnit* Unit) {
            if (std::erase(gActiveUnits, Unit) > 0) {
                ++gActiveUnitsGeneration;
            }
        }

        /**
         * @brief 한 월드의 유닛을 바닥 평면 격자 칸에 나눠 담은 이웃 검색용 목록입니다.
         * @details 밀어내기·비켜 주기·충돌 예측은 원래 유닛마다 모든 유닛을 훑었습니다(유닛 500개면 프레임당 25만 쌍 × 3).
         *          월드 Tick마다 한 번 위치를 칸에 담고, 검색은 반경이 닿는 칸만 봅니다. 위치는 담은 뒤에도 이번 프레임 동안 움직이므로
         *          검색 반경에 이동 여유를 더하고, 실제 판정은 예전처럼 각 유닛의 지금 위치로 합니다. 후보는 gActiveUnits 순서로 돌려주어
         *          합산·동점 처리 순서도 예전과 같습니다.
         */
        struct FUnitGrid {
            const Engine::UWorld* mWorld{};
            Uint64 mTickCount{};
            Uint64 mGeneration{};
            bool mBuilt{};
            float mCellSize{2.0f};
            float mMinX{};
            float mMinY{};
            Int32 mWidth{};
            Int32 mHeight{};
            /** @brief 담을 때 본 가장 빠른 속력(m/s)입니다. 최고 걷기 속도와 실제 속도 중 큰 값입니다. */
            float mMaxSpeed{};
            /** @brief 담을 때 본 가장 큰 캡슐 반지름(m)입니다. */
            float mMaxRadius{};
            /** @brief 칸 c의 항목은 mItems[mCellStart[c] .. mCellStart[c + 1])입니다. */
            Core::TArray<Uint32> mCellStart{};
            /** @brief gActiveUnits 안의 위치입니다. 칸마다 오름차순입니다. */
            Core::TArray<Uint32> mItems{};
        };

        Core::TArray<FUnitGrid> gUnitGrids{};

        const FUnitGrid& GetUnitGrid(const Engine::UWorld& World) {
            FUnitGrid* Grid{};

            for (FUnitGrid& Candidate : gUnitGrids) {
                if (Candidate.mWorld == &World) {
                    Grid = &Candidate;
                    break;
                }
            }

            if (Grid == nullptr) {
                // 사라진 월드의 격자는 유닛이 모두 빠지면서 비므로, 빈 격자 자리를 재사용합니다.
                for (FUnitGrid& Candidate : gUnitGrids) {
                    if (Candidate.mItems.empty()) {
                        Grid = &Candidate;
                        break;
                    }
                }

                if (Grid == nullptr) {
                    Grid = &gUnitGrids.emplace_back();
                }

                Grid->mWorld = &World;
                Grid->mBuilt = false;
            }

            if (Grid->mBuilt && Grid->mTickCount == World.GetTickCount() && Grid->mGeneration == gActiveUnitsGeneration) {
                return *Grid;
            }

            Grid->mBuilt = true;
            Grid->mTickCount = World.GetTickCount();
            Grid->mGeneration = gActiveUnitsGeneration;
            Grid->mItems.clear();
            Grid->mCellStart.clear();
            Grid->mMaxSpeed = 0.0f;
            Grid->mMaxRadius = 0.0f;

            static Core::TArray<Uint32> Members{};
            static Core::TArray<FVector> Locations{};
            Members.clear();
            Locations.clear();

            float MinX{std::numeric_limits<float>::max()};
            float MinY{std::numeric_limits<float>::max()};
            float MaxX{std::numeric_limits<float>::lowest()};
            float MaxY{std::numeric_limits<float>::lowest()};

            for (Uint32 Index{}; Index < gActiveUnits.size(); ++Index) {
                const ATDUnit* Unit{gActiveUnits[Index]};

                if (Unit == nullptr || Unit->GetWorld() != &World) {
                    continue;
                }

                const FVector Location{Unit->GetActorLocation()};
                Members.push_back(Index);
                Locations.push_back(Location);
                MinX = std::min(MinX, Location.x);
                MinY = std::min(MinY, Location.y);
                MaxX = std::max(MaxX, Location.x);
                MaxY = std::max(MaxY, Location.y);

                if (const Engine::UCapsuleComponent* Capsule{Unit->GetCapsuleComponent()}) {
                    Grid->mMaxRadius = std::max(Grid->mMaxRadius, Capsule->GetScaledCapsuleRadius().GetBase());
                }

                if (const Engine::UCharacterMovementComponent* Movement{Unit->GetCharacterMovement()}) {
                    // 판정은 모두 바닥 평면(x, y)에서 하므로 수평 속력만 봅니다. 수직 속도는 막혀 선 채로 중력이 쌓여 수백 m/s가 되기도 합니다.
                    FVector Velocity{Movement->GetVelocity()};
                    Velocity.z = 0.0f;
                    Grid->mMaxSpeed = std::max({Grid->mMaxSpeed, Movement->GetMaxWalkSpeed(), Velocity.Length()});
                }
            }

            if (Members.empty()) {
                Grid->mWidth = 0;
                Grid->mHeight = 0;
                return *Grid;
            }

            // 숨겨 둔 스폰 템플릿처럼 멀리 떨어진 유닛이 있어도 칸 수가 커지지 않게, 한 변이 512칸을 넘으면 칸을 키웁니다.
            constexpr float BaseCellSize{2.0f};
            constexpr float MaxCellsPerSide{512.0f};
            const float Extent{std::max(MaxX - MinX, MaxY - MinY)};
            Grid->mCellSize = std::max(BaseCellSize, Extent / MaxCellsPerSide);
            Grid->mMinX = MinX;
            Grid->mMinY = MinY;
            Grid->mWidth = static_cast<Int32>((MaxX - MinX) / Grid->mCellSize) + 1;
            Grid->mHeight = static_cast<Int32>((MaxY - MinY) / Grid->mCellSize) + 1;

            const auto CellOf{[Grid](const FVector& Location) {
                const Int32 X{std::clamp(static_cast<Int32>((Location.x - Grid->mMinX) / Grid->mCellSize), 0, Grid->mWidth - 1)};
                const Int32 Y{std::clamp(static_cast<Int32>((Location.y - Grid->mMinY) / Grid->mCellSize), 0, Grid->mHeight - 1)};
                return static_cast<Uint32>(Y * Grid->mWidth + X);
            }};

            // 칸별 개수를 센 뒤 누적해 시작 위치를 정합니다. gActiveUnits 순서로 넣으므로 칸 안은 오름차순입니다.
            Grid->mCellStart.assign(static_cast<std::size_t>(Grid->mWidth) * Grid->mHeight + 1, 0u);

            for (const FVector& Location : Locations) {
                ++Grid->mCellStart[CellOf(Location) + 1];
            }

            for (std::size_t Cell{1}; Cell < Grid->mCellStart.size(); ++Cell) {
                Grid->mCellStart[Cell] += Grid->mCellStart[Cell - 1];
            }

            Grid->mItems.resize(Members.size());
            static Core::TArray<Uint32> Cursor{};
            Cursor.assign(Grid->mCellStart.begin(), Grid->mCellStart.end() - 1);

            for (std::size_t Member{}; Member < Members.size(); ++Member) {
                Grid->mItems[Cursor[CellOf(Locations[Member])]++] = Members[Member];
            }

            return *Grid;
        }

        /**
         * @brief Center에서 바닥 평면 Reach(m) 안에 있을 수 있는 같은 월드의 유닛을 gActiveUnits 순서로 돌려줍니다.
         * @param[in] DeltaTime 이번 프레임 시간입니다. 격자를 담은 뒤 나와 상대가 움직였을 거리만큼 반경을 넓힙니다.
         * @return 다음 호출 전까지만 유효한 후보 목록입니다. 거리 판정은 호출하는 쪽이 지금 위치로 다시 합니다.
         */
        const Core::TArray<ATDUnit*>& QueryNearbyUnits(const Engine::UWorld& World, const FVector& Center, float Reach, float DeltaTime) {
            static Core::TArray<Uint32> Indices{};
            static Core::TArray<ATDUnit*> Result{};
            Indices.clear();
            Result.clear();

            const FUnitGrid& Grid{GetUnitGrid(World)};

            if (Grid.mWidth == 0) {
                return Result;
            }

            // 담은 뒤 나와 상대가 각각 최대 속력으로 한 프레임 움직였을 수 있고, 넉백처럼 더 빨라질 수도 있어 여유를 둡니다.
            constexpr float SpeedSafety{1.5f};
            constexpr float ExtraMargin{0.25f};
            const float Radius{Reach + 2.0f * Grid.mMaxSpeed * SpeedSafety * std::max(DeltaTime, 0.0f) + ExtraMargin};
            const Int32 MinX{std::max(static_cast<Int32>(std::floor((Center.x - Radius - Grid.mMinX) / Grid.mCellSize)), 0)};
            const Int32 MinY{std::max(static_cast<Int32>(std::floor((Center.y - Radius - Grid.mMinY) / Grid.mCellSize)), 0)};
            const Int32 MaxX{std::min(static_cast<Int32>(std::floor((Center.x + Radius - Grid.mMinX) / Grid.mCellSize)), Grid.mWidth - 1)};
            const Int32 MaxY{std::min(static_cast<Int32>(std::floor((Center.y + Radius - Grid.mMinY) / Grid.mCellSize)), Grid.mHeight - 1)};

            for (Int32 Y{MinY}; Y <= MaxY; ++Y) {
                for (Int32 X{MinX}; X <= MaxX; ++X) {
                    const Uint32 Cell{static_cast<Uint32>(Y * Grid.mWidth + X)};
                    Indices.insert(Indices.end(), Grid.mItems.begin() + Grid.mCellStart[Cell], Grid.mItems.begin() + Grid.mCellStart[Cell + 1]);
                }
            }

            std::sort(Indices.begin(), Indices.end());
            Result.reserve(Indices.size());

            for (const Uint32 Index : Indices) {
                if (Index < gActiveUnits.size()) {
                    Result.push_back(gActiveUnits[Index]);
                }
            }

            return Result;
        }

        /**
         * @brief 이번 프레임의 유닛 Tick 시간입니다. 이웃 검색이 이동 여유를 계산할 때 씁니다.
         */
        float gUnitTickDeltaTime{};

        /**
         * @brief 충돌 예측이 내다보는 시간(초)입니다. 언리얼 DeltaTimeToPredict와 같은 0.5초입니다.
         */
        constexpr float CollisionHorizon{0.5f};

        /**
         * @brief 유닛이 만들어질 때마다 늘리는 번호입니다. 유닛마다 다른 throttle 번호를 줘 탐색·회피 계산 시각을 흩습니다.
         */
        Uint32 gUnitThrottleCounter{};

        /**
         * @brief 유닛 프레임 비용 측정 항목입니다. 에디터 뷰포트 통계의 "td" 그룹에 나옵니다.
         * @details 밀리초는 프레임 안에서 모든 유닛이 쓴 시간의 합입니다. NavProbe는 Separation·Yield 안에 포함된 값입니다.
         */
        Core::FStat gStatUnitTick{"td", "Unit tick CPU (inclusive)", Core::EStatUnit::Milliseconds};
        Core::FStat gStatAcquire{"td", "Unit acquire target CPU", Core::EStatUnit::Milliseconds};
        Core::FStat gStatAvoidance{"td", "Unit avoidance CPU", Core::EStatUnit::Milliseconds};
        Core::FStat gStatYield{"td", "Unit yield CPU", Core::EStatUnit::Milliseconds};
        Core::FStat gStatSeparation{"td", "Unit separation CPU", Core::EStatUnit::Milliseconds};
        Core::FStat gStatNavProbe{"td", "Unit nav probe CPU (in sep/yield)", Core::EStatUnit::Milliseconds};
        Core::FStat gStatActiveUnits{"td", "Active units", Core::EStatUnit::Count, Core::EStatMode::Gauge};

        /**
         * @brief ACharacter가 기본으로 붙이는 3인칭 카메라 팔(CameraBoom)을 끕니다. RTS 유닛은 이 카메라를 쓰지 않습니다.
         * @details 카메라 팔은 충돌 검사가 켜져 있으면 매 프레임 월드 전체에 광선을 쏴 카메라가 벽에 막히는지 봅니다.
         *          광선 하나가 바닥·본진 메시의 삼각형을 모두 검사해 2.7ms가량 쓰므로, 숨겨 둔 스폰 템플릿도 반드시 꺼야 합니다.
         *          (Test_Stress의 템플릿 13개가 프레임당 약 33ms를 썼습니다.) 위치 갱신 Tick도 필요 없어 함께 끕니다.
         */
        void DisableUnusedCameraBoom(Engine::AActor& Unit) {
            for (const auto& Component : Unit.GetComponents()) {
                if (auto* CameraBoom{CoreUObject::Cast<Engine::USpringArmComponent>(Component.get())}) {
                    CameraBoom->SetDoCollisionTest(false);
                    CameraBoom->GetPrimaryComponentTick().SetTickEnabled(false);
                }
            }
        }

        /**
         * @brief 이동 명령 그룹 번호입니다. 같은 게임 시각(같은 프레임)에 받은 이동 명령은 같은 번호를 받습니다.
         * @details 예: 아군 4명을 골라 우클릭 → Lua가 한 프레임에 4명에게 명령 → 4명 모두 그룹 7. 다음 우클릭 → 그룹 8.
         */
        Int32 gMoveGroupCounter{};
        float gLastMoveCommandTime{-1.0f};
        /**
         * @brief Chase 중 목표가 마지막 요청 지점에서 이만큼(m) 멀어지면 경로를 다시 잡습니다.
         */
        constexpr float RepathDistance{0.5f};

        /**
         * @brief Attack 중 사거리보다 이만큼(m) 더 멀어져야 다시 Chase로 바꿉니다. 경계에서 상태가 떨리는 것을 막습니다.
         */
        constexpr float LeaveRangeMargin{0.3f};

        /**
         * @brief AttackMove 중 이 반경(m) 안의 적을 발견하면 교전합니다. 서 있는 유닛도 같은 반경을 씁니다.
         * @details 6m였을 때는 가장 긴 사거리(마카우 6m)와 같아 옆을 지나가는 적을 그냥 지나쳤습니다. 12m면 화면 폭의 약 1/5입니다.
         *          언리얼 AI 시야(UAISenseConfig_Sight)도 "발견 반경"과 그보다 큰 "놓침 반경" 두 개를 씁니다.
         */
        constexpr float AcquireRadius{15.0f};

        /**
         * @brief AttackMove 중 쫓던 목표가 이만큼(m) 멀어지면 포기하고 원래 목적지로 다시 걷습니다. 예: 발견 15m → 19m 넘게 도망가면 포기.
         */
        constexpr float ChaseGiveUpRadius{19.0f};

        /**
         * @brief 상태 글자를 머리(캡슐 위끝)보다 이만큼(m) 위에 띄웁니다.
         */
        constexpr float StateTextGap{0.6f};

        /**
         * @brief 공격 애니에서 피해가 들어가는 순간을 알리는 노티파이 이름입니다. 언리얼의 AnimNotify 이름과 같은 역할입니다.
         */
        constexpr const char* AttackHitNotify{"AttackHit"};

        /**
         * @brief 스킬 애니에서 피해가 들어가는 순간을 알리는 노티파이 이름입니다.
         */
        constexpr const char* SkillHitNotify{"SkillHit"};

        /**
         * @brief 컴포넌트 클래스가 직접 선언한 편집 가능 값(예: Health의 MaxHP·Team)만 Source에서 Destination으로 복사합니다.
         * @details 부모 클래스(UActorComponent)의 이름·ID·틱 설정은 복사하지 않습니다. C의 컴포넌트에 setter가 없어도 리플렉션으로 값을 옮길 수 있습니다.
         */
        void CopyOwnProperties(CoreUObject::UObject& Destination, const CoreUObject::UObject& Source) {
            const CoreUObject::UClass* Class{Source.GetClass()};

            for (const CoreUObject::FProperty* Property : Class->GetProperties()) {
                if (!Property->HasFlag(Core::EPropertyFlags::Edit)) {
                    continue;
                }

                bool Inherited{};
                for (const CoreUObject::UClass* Super{Class->GetSuperClass()}; Super != nullptr && !Inherited; Super = Super->GetSuperClass()) {
                    Inherited = Super->FindProperty(Property->GetName()) != nullptr;
                }

                if (!Inherited) {
                    Property->CopyValue(&Destination, &Source);
                }
            }
        }

        const char* GetStateName(TowerDefense::EUnitState State) {
            switch (State) {
                case TowerDefense::EUnitState::Idle: return "Idle";
                case TowerDefense::EUnitState::Move: return "Move";
                case TowerDefense::EUnitState::Chase: return "Chase";
                case TowerDefense::EUnitState::Attack: return "Attack";
                case TowerDefense::EUnitState::Dead: return "Dead";
            }
            return "?";
        }

        /**
         * @brief 바닥 위치가 실제 NavMesh 내부(수평 오차 0.15m 이내)인지 검사합니다.
         */
        bool IsPointStrictlyOnNavMesh(const Engine::UNavigationSystem* Navigation, const FVector& FloorPoint, FVector& OutNavGround) {
            if (Navigation == nullptr || !Navigation->IsNavigationBuilt()) {
                OutNavGround = FloorPoint;
                return true;
            }

            // ProjectPointToNavigation(1.0f)은 건물 내부 1m까지도 true를 돌려주므로,
            // 실제 NavMesh 가장자리로부터 수평 오차가 0.15m 이내일 때만 진짜 NavMesh 위로 인정합니다.
            constexpr float MaxHorizontalOffset{0.15f};
            if (!Navigation->ProjectPointToNavigation(FloorPoint, 0.25f, 3.0f, OutNavGround)) {
                return false;
            }

            FVector Offset{OutNavGround - FloorPoint};
            Offset.z = 0.0f;
            return Offset.LengthSquared() <= MaxHorizontalOffset * MaxHorizontalOffset;
        }

        /**
         * @brief 지점이 본진·타워의 바닥 점유 영역 안쪽인지 검사합니다.
         */
        bool IsPointBlockedByBuilding(const TowerDefense::ATDGameMode* GameMode, const FVector& Point, float UnitRadius) {
            if (GameMode == nullptr) {
                return false;
            }

            for (const TowerDefense::UHealthComponent* Other : GameMode->GetCombatants()) {
                if (Other == nullptr || Other->IsDead()) {
                    continue;
                }

                const Engine::AActor* Owner{Other->GetOwner()};
                if (Owner == nullptr) {
                    continue;
                }

                if (const auto* Base{CoreUObject::Cast<TowerDefense::ATDBase>(Owner)}) {
                    const FVector BaseLoc{Base->GetActorLocation()};
                    const float BlockRadius{Other->GetHitRadius() + UnitRadius};
                    const float DX{Point.x - BaseLoc.x};
                    const float DY{Point.y - BaseLoc.y};
                    if (DX * DX + DY * DY <= BlockRadius * BlockRadius) {
                        return true;
                    }
                } else if (const auto* Tower{CoreUObject::Cast<TowerDefense::ATDTower>(Owner)}) {
                    const FBox Box{Tower->GetObstacleBounds()};
                    if (Point.x >= Box.mMinimum.x - UnitRadius && Point.x <= Box.mMaximum.x + UnitRadius &&
                        Point.y >= Box.mMinimum.y - UnitRadius && Point.y <= Box.mMaximum.y + UnitRadius) {
                        return true;
                    }
                }
            }

            return false;
        }

        /**
         * @brief 다른 유닛과 지형은 무시하고 건물·절벽 박스·바위 등 정적 장애물을 대상으로 캡슐 스윕을 수행합니다.
         */
        bool SweepUnitObstacles(const Engine::AActor& Unit, const Engine::UCapsuleComponent* Capsule, const FVector& Delta, const FVector& StartOffset, PhysicsRuntime::FBodySweepHit& OutHit) {
            if (Capsule == nullptr || Delta.LengthSquared() <= 1.0e-8f) {
                return false;
            }

            const PhysicsRuntime::FIgnoreBodyPredicate IgnoreUnitsAndLandscape{[&Unit](const PhysicsRuntime::FBodyInstance& Body) {
                const Engine::UPrimitiveComponent* Component{Body.GetOwnerComponent()};
                const Engine::AActor* Owner{Component != nullptr ? Component->GetOwner() : nullptr};
                return Owner == nullptr || Owner == &Unit ||
                       CoreUObject::Cast<TowerDefense::ATDUnit>(Owner) != nullptr ||
                       CoreUObject::Cast<Engine::ALandscapeProxy>(Owner) != nullptr;
            }};

            return Capsule->GetBodyInstance().Sweep(Delta, OutHit, IgnoreUnitsAndLandscape, StartOffset);
        }

        /**
         * @brief 상태별 글자 색(RGBA)입니다. 멀리서도 상태가 한눈에 구분되게 합니다.
         */
        FVector4 GetStateColor(TowerDefense::EUnitState State) {
            switch (State) {
                case TowerDefense::EUnitState::Idle: return {0.8f, 0.8f, 0.8f, 1.0f};   // 회색
                case TowerDefense::EUnitState::Move: return {0.3f, 1.0f, 0.3f, 1.0f};   // 초록
                case TowerDefense::EUnitState::Chase: return {1.0f, 0.9f, 0.2f, 1.0f};  // 노랑
                case TowerDefense::EUnitState::Attack: return {1.0f, 0.3f, 0.2f, 1.0f}; // 빨강
                case TowerDefense::EUnitState::Dead: return {0.4f, 0.4f, 0.4f, 1.0f};   // 어두운 회색
            }
            return {1.0f, 1.0f, 1.0f, 1.0f};
        }

        /**
         * @brief 목표 액터의 발밑 지점입니다. 액터 위치는 캡슐 중심(바닥 위 0.95m)이라,
         *        NavMesh가 위아래 0.45m까지만 찾아 주는 경로 요청에는 발 높이를 넘겨야 합니다.
         */
        /**
         * @brief 목표의 수평 반지름(m)입니다. 캐릭터면 캡슐 반지름, 아니면 스켈레탈 메시를 뺀 프리미티브들의 월드 경계 중 가장 큰 수평 반폭입니다.
         * @details 언리얼 이동 요청의 도착 판정이 목표의 충돌 반지름을 포함하는 것(bReachTestIncludesGoalRadius)을 단순화했습니다.
         *          예: 3m 상자 본진이면 1.5, 캡슐 유닛이면 0.35.
         */
        float GetTargetRadius(const Engine::AActor& Target) {
            if (const auto* Character{CoreUObject::Cast<Engine::ACharacter>(&Target)}) {
                if (const Engine::UCapsuleComponent* Capsule{Character->GetCapsuleComponent()}) {
                    return Capsule->GetScaledCapsuleRadius().GetBase();
                }
            }

            float Radius{};
            for (const auto& Component : Target.GetComponents()) {
                const auto* Primitive{CoreUObject::Cast<Engine::UPrimitiveComponent>(Component.get())};

                if (Primitive == nullptr || CoreUObject::Cast<Engine::USkeletalMeshComponent>(Primitive) != nullptr) {
                    continue;
                }

                const FBox Bounds{Primitive->GetWorldBounds()};
                const FVector Center{Target.GetActorLocation()};
                Radius = std::max({Radius, std::abs(Bounds.mMaximum.x - Center.x), std::abs(Bounds.mMinimum.x - Center.x),
                    std::abs(Bounds.mMaximum.y - Center.y), std::abs(Bounds.mMinimum.y - Center.y)});
            }
            return Radius;
        }

        /**
         * @brief 상대 기준으로 내가 움직일 때, 두 원(반지름 합 Radius)이 처음 닿는 시각(초)입니다. Horizon초 안에 안 닿으면 −1입니다.
         * @details 상대 위치 P(나 → 상대), 상대 속도 V(내 속도 − 상대 속도)일 때 t초 뒤 거리는 |P − V·t|입니다.
         *          |P − V·t| = Radius를 t에 대해 풀면 (V·V)t² − 2(P·V)t + (P·P − R²) = 0. 작은 근이 처음 닿는 시각입니다.
         *          예: 나 (0,0) 3m/s로 +X, 상대 (3,0) 3m/s로 −X, 반지름 합 0.7
         *              → P (3,0), V (6,0) → 36t² − 36t + 8.51 = 0 → t ≈ 0.38초 → 0.5초 안이라 "부딪힘".
         */
        float TimeToCollision(const FVector& RelativePosition, const FVector& RelativeVelocity, float Radius, float Horizon) {
            const float PP{RelativePosition.x * RelativePosition.x + RelativePosition.y * RelativePosition.y};
            const float RR{Radius * Radius};

            // 이미 겹쳐 있으면 지금(0초) 부딪힌 것으로 봅니다. 이 경우는 밀어내기가 맡습니다.
            if (PP < RR) {
                return 0.0f;
            }

            const float VV{RelativeVelocity.x * RelativeVelocity.x + RelativeVelocity.y * RelativeVelocity.y};
            const float PV{RelativePosition.x * RelativeVelocity.x + RelativePosition.y * RelativeVelocity.y};

            // 서로 거의 같은 속도(상대 속도 0)이거나 멀어지는 중(P·V ≤ 0)이면 부딪히지 않습니다.
            if (VV < 0.0001f || PV <= 0.0f) {
                return -1.0f;
            }

            const float Discriminant{PV * PV - VV * (PP - RR)};

            // 판별식 < 0: 가장 가까이 지나가도 반지름 합보다 멀다 = 스쳐 지나감.
            if (Discriminant < 0.0f) {
                return -1.0f;
            }

            const float Time{(PV - std::sqrt(Discriminant)) / VV};
            return Time <= Horizon ? Time : -1.0f;
        }

        /**
         * @brief 목표 쪽으로 걸어갈 발밑 지점입니다. 목표 중심이 아니라 "나를 향한 목표 가장자리 바로 바깥"입니다.
         * @details 목표 중심은 장애물이 NavMesh에 낸 구멍 안이라 길이 안 나옵니다. 예: 본진(반폭 1.5) 중심 (10,7), 내가 (0,7)이면
         *          (10,7) + (−1,0) × (1.5 + 내 반지름 0.35 + 0.1) = (8.05, 7).
         *          높이는 내 발 높이입니다. NavMesh가 위아래 0.45m까지만 찾아 주기 때문입니다.
         */
        FVector GetFeetPoint(const Engine::AActor& Target, const Engine::ACharacter& Self) {
            const FVector Center{Target.GetActorLocation()};
            FVector ToSelf{Self.GetActorLocation() - Center};
            ToSelf.z = 0.0f;

            const Engine::UCapsuleComponent* Capsule{Self.GetCapsuleComponent()};
            const float SelfRadius{Capsule != nullptr ? Capsule->GetScaledCapsuleRadius().GetBase() : 0.0f};
            const float Length{ToSelf.Length()};

            FVector Point{Center};
            if (Length > 0.0001f) {
                Point += ToSelf * ((GetTargetRadius(Target) + SelfRadius + 0.1f) / Length);
            }

            Point.z = Self.GetActorLocation().z - (Capsule != nullptr ? Capsule->GetScaledCapsuleHalfHeight().GetBase() : 0.0f);
            return Point;
        }
    }

    TowerDefense::ATDUnit::ATDUnit()
        : mMovementProvider{&TowerDefense::FNavMeshMovementProvider::Get()}, mThrottleSlot{gUnitThrottleCounter++} {
    }

    TowerDefense::ATDUnit::~ATDUnit() {
        // EndPlay 없이 지워지는 경우(월드 정리 등)에도 목록에 남은 주소가 매달리지 않게 합니다.
        UnregisterActiveUnit(this);
    }

    bool TowerDefense::ATDUnit::InitializeDefaultComponents() {
        if (!Engine::ACharacter::InitializeDefaultComponents()) {
            return false;
        }

        // 유닛은 캡슐이 광선을 받습니다. 메시를 레이캐스트 대상에서 빼면 캐릭터별 변형 사본이 만들어지지 않습니다.
        GetMesh()->SetRaycastTarget(false);
        GetCapsuleComponent()->SetDrawOnlyIfSelected(true);

        return true;
    }

    void TowerDefense::ATDUnit::BeginPlay() {
        Engine::ACharacter::BeginPlay();

        // 언리얼의 셰이프 컴포넌트는 게임 중 숨김이 기본(bHiddenInGame = true)입니다. 우리 엔진은 기본이 보임이라 캡슐 선이 그려지므로 숨깁니다.
        // 맵에 저장된 값보다 우선하도록 생성 시점이 아니라 BeginPlay에서 정합니다. 에디터 화면에는 그대로 보입니다.
        if (Engine::UCapsuleComponent* Capsule{GetCapsuleComponent()}) {
            Capsule->SetHiddenInGame(true);
        }

        // 던지는 공격이면 공격 컴포넌트가 바로 맞히지 않고 포물선 발사체를 쏘게 합니다. 예: 포도 → 포도알.
        if (!mProjectileMesh.empty() && !mIsSpawnTemplate) {
            if (auto* Attack{GetAttackComponent()}) Attack->SetProjectileClass(ATDLobProjectile::StaticClass());
        }

        // 본진에서 막 생산된 유닛만 등장 소리를 냅니다(맵에 처음부터 있던 유닛은 조용히 시작).
        if (mSpawnedFromTemplate && !mIsSpawnTemplate) {
            PlayUnitSound(mSpawnSound, Engine::ESoundKind::Voice);
            SpawnEffectAt(mSpawnEffect, GetFootLocation(), 1.0f);
        }

        // 템플릿은 스포너가 값만 본뜨는 원본입니다. 숨기고, 전투 대상 목록에서 빼고, 아무 행동도 하지 않습니다.
        if (mIsSpawnTemplate) {
            SetVisible(false);
            DisableUnusedCameraBoom(*this);

            for (const auto& Component : GetComponents()) {
                // 숨긴 원본의 오라가 맵 구석에서 계속 타지 않게 파티클도 끕니다.
                if (auto* Particle{CoreUObject::Cast<Engine::UParticleSystemComponent>(Component.get())}) Particle->DeactivateSystem();
                auto* Health{CoreUObject::Cast<TowerDefense::UHealthComponent>(Component.get())};
                TowerDefense::ATDGameMode* GameMode{TowerDefense::ATDGameMode::Get(this)};

                if (Health != nullptr && GameMode != nullptr) {
                    GameMode->UnregisterCombatant(Health);
                }
            }
            return;
        }

        RegisterActiveUnit(this);

        // 지면 장판 데칼이 유닛 몸체에 덮이지 않도록 바닥·지형에만 투영되게 합니다.
        for (const auto& Component : GetComponents()) {
            if (auto* Mesh{CoreUObject::Cast<Engine::UMeshComponent>(Component.get())}; Mesh != nullptr && Mesh->GetReceivesDecals()) {
                Mesh->SetReceivesDecals(false);
            }
        }

        RefreshComponents();
        ApplyMeshYawOffset();

        // 뼈를 따라가는 혀·삼지창·말은 애니 포즈가 정해진 뒤 옮겨야 한 프레임 늦지 않습니다.
        bool HasLateTick{};
        for (const auto& Component : GetComponents()) {
            HasLateTick = HasLateTick || CoreUObject::Cast<TowerDefense::UTDUnitLateTickComponent>(Component.get()) != nullptr;
        }
        if (!HasLateTick) {
            AddComponent(CoreUObject::NewObject<TowerDefense::UTDUnitLateTickComponent>());
        }

        // 유닛은 지형과 부딪히지 않고 NavMesh 위를 걷습니다. 길찾기 지도(NavMesh)와 실제 걷기가 같은 땅을 보므로,
        // 지도는 "0.3m 턱을 넘을 수 있다"는데 몸은 벽으로 막혀 경사로 옆에서 끼던 문제가 없어집니다(RTS 방식).
        // 공중 유닛은 NavMesh에 붙이지 않습니다(NavWalking은 매 프레임 발을 NavMesh로 내립니다). 이동 방식이 위치를 직접 옮기므로 이동 모드는 끕니다.
        if (Engine::UCharacterMovementComponent* Movement{GetCharacterMovement()}) {
            Movement->SetMovementMode(mIsAirUnit ? Engine::EMovementMode::None : Engine::EMovementMode::NavWalking);
        }
        if (mIsAirUnit) {
            mMovementProvider = &TowerDefense::FFlyingMovementProvider::Get();
        }
        CreateStateText(); // 머리 위 상태 글자는 기본으로 숨겨 두고 H 키로 켭니다.
        CreateBlobShadow();

        // 메시가 애니 노티파이(예: "AttackHit")를 보내면 HandleAnimNotify가 받습니다.
        GetOnAnimNotify().AddDynamic(this, &TowerDefense::ATDUnit::HandleAnimNotify);

        // 명령 받는 귀(UCommandableComponent)가 붙어 있으면(아군) 명령이 올 때 HandleCommand가 불리게 합니다.
        for (const auto& Component : GetComponents()) {
            if (auto* Commandable{CoreUObject::Cast<TowerDefense::UCommandableComponent>(Component.get())}) {
                Commandable->GetOnCommand().AddDynamic(this, &TowerDefense::ATDUnit::HandleCommand);
                break;
            }
        }

        // 테스트용: 클릭 입력 대신 mDebugMoveGoal로 이동·AttackMove 명령을 스스로 보냅니다.
        // 재시도가 켜진 테스트 유닛은 첫 출발을 분산합니다. 이후에는 실제로 막혔을 때만 재시도합니다.
        if (mDebugMoveOnBeginPlay) {
            if (mDebugAttackMove && mDebugAttackMoveInterval > 0.0f) {
                const float Spread{std::max(0.1f, mDebugAttackMoveInterval - 0.1f)};
                mDebugMoveDelay = 0.1f + std::fmod(static_cast<float>(gActiveUnits.size()) * 0.05f, Spread);
            } else {
                StartDebugMove();
            }
        }

        // 테스트용: 이름이 같은 액터를 찾아 Attack 명령을 스스로 보냅니다.
        if (!mDebugAttackTargetName.empty() && GetWorld() != nullptr && GetWorld()->GetPersistentLevel() != nullptr) {
            for (const auto& Actor : GetWorld()->GetPersistentLevel()->GetActors()) {
                if (Actor != nullptr && Actor->GetName() == mDebugAttackTargetName) {
                    TowerDefense::FUnitCommand Command{};
                    Command.Type = TowerDefense::ECommandType::Attack;
                    Command.Target = Actor.get();
                    HandleCommand(Command);
                    break;
                }
            }
        }

    }

    void TowerDefense::ATDUnit::CreateBlobShadow() {
        constexpr const char* BlobShadowName{"BlobShadow"};
        bool HasBlobShadow{};

        // 붙은 메시(본체, 무기 등)는 그림자를 드리우지 않고, 발밑 데칼이 몸에 찍히지 않게 데칼도 받지 않습니다.
        for (const auto& Component : GetComponents()) {
            if (auto* Primitive{CoreUObject::Cast<Engine::UPrimitiveComponent>(Component.get())}) {
                Primitive->SetCastShadow(false);
                Primitive->SetReceivesDecals(false);
            }

            HasBlobShadow = HasBlobShadow || (CoreUObject::Cast<Engine::UDecalComponent>(Component.get()) != nullptr && Component->GetName() == BlobShadowName);
        }

        const Engine::UCapsuleComponent* Capsule{GetCapsuleComponent()};

        if (HasBlobShadow || Capsule == nullptr) {
            return;
        }

        const float Radius{Capsule->GetScaledCapsuleRadius().GetBase() * 1.7f};
        const float HalfHeight{Capsule->GetScaledCapsuleHalfHeight().GetBase()};

        auto Decal{CoreUObject::NewObject<Engine::UDecalComponent>()};
        Decal->SetName(BlobShadowName);
        Decal->SetTexturePath("Textures/Effects/BlobShadow.png");
        // 데칼은 로컬 X축으로 투영합니다. 깊이는 경사진 땅에서도 발밑에 닿을 만큼만 둡니다.
        Decal->SetExtent({std::max(0.5f, HalfHeight * 0.5f), Radius, Radius});
        Decal->SetOpacity(0.75f);
        Engine::UDecalComponent* Added{Decal.get()};

        if (!AddComponent(std::move(Decal))) {
            return;
        }

        // 루트(캡슐)를 따라 움직입니다. 원형이라 유닛이 돌아도 모양은 같습니다.
        Added->SetTransform(FTransform{GetActorLocation() - FVector{0.0f, 0.0f, HalfHeight}, FQuat{FRotator{-90.0f, 0.0f, 0.0f}}, FVector{1.0f, 1.0f, 1.0f}});
    }

    float ATDUnit::GetBasicAttackRate() const {
        return mInCoachAura ? Balance::CoachAuraAttackRate : 1.0f;
    }

    void ATDUnit::FitAttackAnimationToCooldown() {
        const auto* Attack = mAttack.Get();
        if (!Attack || Attack->GetCooldown() <= 0.f) return;
        if (const auto* Clip = LoadAnimation(mAttackAnimation)) {
            // 공유 동작의 끝을 기다리느라 다음 공격이 늦어지지 않도록 유닛별 재생 속도를 구한다.
            // 공격 시작부를 건너뛰는 유닛(SkipAttackStart)은 남은 길이만 맞춘다.
            const float Length{std::max(static_cast<float>(Clip->GetPlayLength()) - std::max(mAttackStartTime, 0.f), 0.1f)};
            mMinimumAttackClipRate = Length / Attack->GetCooldown();
        }
    }

    void ATDUnit::UpdateAttackClipRate() {
        auto* Mesh{GetMesh()};
        if (auto* Player{CoreUObject::Cast<Engine::UAnimSingleNodeInstance>(Mesh->GetAnimInstance())}) {
            const float Rate = std::max(Mesh->GetPlayRate(), mMinimumAttackClipRate);
            Player->SetPlayRate(Rate * GetBasicAttackRate());
        }
    }

    void ATDUnit::UpdateCoachAura(float DeltaTime) {
        const auto* Health{mHealth.Get()};
        if (!Health || !mAttack.Get()) return;
        const auto* Mode{Health->GetTeam() == ETeam::Ally && !Health->IsDead() ? ATDGameMode::Get(this) : nullptr};
        const bool Inside{Mode && Mode->HasCoachAuraAt(GetActorLocation(), Health)};
        mCoachEntryTime = std::max(0.0f, mCoachEntryTime - DeltaTime);
        if (Inside == mInCoachAura) return;
        mInCoachAura = Inside;
        mCoachEntryTime = Inside ? 0.65f : 0.0f;
        if (mOneShotPlaying && mCurrentAnimation == mAttackAnimation) UpdateAttackClipRate();
    }

    void ATDUnit::ApplyQuestionStun(ECoachMark mark) {
        if (IsSpawnTemplate() || GetState() == EUnitState::Dead) return;
        mStunMark = mark;
        mQuestionStunRemaining = Balance::CoachQuestionStunSeconds;
        mCastingSkill = false;
        if (mMovementProvider) mMovementProvider->Stop(*this);
        ConsumeMovementInputVector();
        if (auto* movement = GetCharacterMovement()) movement->StopMovementImmediately();
        mOneShotPlaying = false;
        PlayAnimationAsset(mIdleAnimation, true);

        OnQuestionStun();
    }

    void TowerDefense::ATDUnit::Tick(float DeltaTime) {
        Engine::ACharacter::Tick(DeltaTime);

        if (mIsSpawnTemplate) {
            return;
        }

        const Core::FScopedStatTimer TickTimer{gStatUnitTick};
        gStatActiveUnits.Set(static_cast<double>(gActiveUnits.size()));
        gUnitTickDeltaTime = DeltaTime;

        mSkillCooldownRemaining = std::max(mSkillCooldownRemaining - DeltaTime, 0.0f);
        UpdateAttackShake(DeltaTime);
        UpdateLashArm(DeltaTime);
        // 무기 조각은 일반 틱에서 만듭니다. 프레임 끝(PostUpdateWork)에 만든 액터는 화면에 그려지지 않았습니다. 위치는 LateTick이 맞춥니다.
        if (!mTridentBuilt && !mTridentBone.empty()) {
            UpdateTrident(0.0f);
        }

        // 돌진: 정한 속도로 남은 시간만큼 곧게 밀고 나갑니다. 높이는 그대로 둡니다. 예: 5m를 0.4초 → 초당 12.5m.
        if (mChargeRemaining > 0.0f && mState != EUnitState::Dead) {
            const float Step{std::min(DeltaTime, mChargeRemaining)};
            mChargeRemaining -= Step;
            const FVector Current{GetActorLocation()};
            FVector ChargeDelta{mChargeVelocity * Step};
            ChargeDelta.z = 0.0f;

            const Engine::UCapsuleComponent* Capsule{GetCapsuleComponent()};
            PhysicsRuntime::FBodySweepHit Hit{};
            if (SweepUnitObstacles(*this, Capsule, ChargeDelta, FVector{0.0f, 0.0f, 0.15f}, Hit)) {
                const float Len{ChargeDelta.Length()};
                const float SafeDist{Hit.mStartPenetrating ? 0.0f : std::max(0.0f, Hit.mDistance.GetBase() - 0.03f)};
                ChargeDelta = ChargeDelta * (SafeDist / Len);
                mChargeRemaining = 0.0f;
            }

            const FVector Candidate{Current + ChargeDelta};
            const Engine::UWorld* World{GetWorld()};
            const auto* Navigation{World != nullptr ? World->GetSubsystem<Engine::UNavigationSystem>() : nullptr};
            const TowerDefense::ATDGameMode* GameMode{TowerDefense::ATDGameMode::Get(this)};
            const float Radius{Capsule != nullptr ? Capsule->GetScaledCapsuleRadius().GetBase() : 0.35f};
            const float HalfHeight{Capsule != nullptr ? Capsule->GetScaledCapsuleHalfHeight().GetBase() : 0.0f};
            FVector NavGround{};
            if (!IsPointBlockedByBuilding(GameMode, Candidate, Radius) &&
                IsPointStrictlyOnNavMesh(Navigation, FVector{Candidate.x, Candidate.y, Candidate.z - HalfHeight}, NavGround)) {
                SetActorLocation(Candidate);
            } else {
                mChargeRemaining = 0.0f;
            }
        }
        UpdateFlightAltitude(DeltaTime);
        UpdateSkillEffects(DeltaTime);
        UpdateCoachAura(DeltaTime);
        // 맞아서 떠 있는 동안은 걷기·공격을 하지 않습니다. 착지하면 하던 이동을 다시 요청합니다.
        if (UpdateKnockback(DeltaTime)) return;
        if (IsQuestionStunned()) {
            mQuestionStunRemaining -= DeltaTime;
            if (IsQuestionStunned()) return;
            if (mMovementProvider && (mState == EUnitState::Move || mState == EUnitState::Chase)) {
                mMovementProvider->RequestMove(*this, mState == EUnitState::Move ? mMoveGoal : mChaseGoal);
            }
            PlayStateAnimation();
        }

        // 한 번 재생 애니(공격·피격)가 끝났으면 지금 상태의 반복 애니로 돌아갑니다.
        if (mOneShotPlaying) {
            const Engine::USkeletalMeshComponent* Mesh{GetMesh()};
            const auto* SingleNode{Mesh != nullptr ? CoreUObject::Cast<Engine::UAnimSingleNodeInstance>(Mesh->GetAnimInstance()) : nullptr};

            if (SingleNode == nullptr || !SingleNode->IsPlaying()) {
                mOneShotPlaying = false;
                mCastingSkill = false;
                PlayStateAnimation();
            }
        }

        UpdateTravelSamples(DeltaTime);

        if (mDebugMoveDelay > 0.0f && mState == EUnitState::Idle && !mOneShotPlaying && (mDebugMoveDelay -= DeltaTime) <= 0.0f) {
            StartDebugMove();
        }

        switch (mState) {
            case TowerDefense::EUnitState::Move:
                // AttackMove 중이면 걷기 전에 주변 적부터 봅니다. 찾으면 Chase로 바뀌었으니 이번 프레임 걸음은 건너뜁니다.
                if (mAttackMoving && TryAcquireTargetThrottled(DeltaTime)) {
                    break;
                }

                if (mMovementProvider != nullptr) {
                    // 한 프레임 걸음을 넣고, 도착했거나 막혔으면 멈춰 섭니다.
                    const Engine::EPathFollowingStatus Status{mMovementProvider->Advance(*this, DeltaTime)};

                    if (Status != Engine::EPathFollowingStatus::Moving) {
                        // 이동 방식의 "막힘"은 "1초 동안 목표에 가까워지지 않음"입니다. 피하느라 옆으로 돌아가는 중에도 그렇게 됩니다.
                        // 그래서 최근 1초 동안 실제로 움직였으면 막힌 게 아니라 돌아가는 중으로 보고, 같은 목적지로 다시 출발합니다.
                        const float Travel{GetRecentTravel()};

                        if (Status == Engine::EPathFollowingStatus::Blocked && Travel >= MinDetourTravel && mMoveRetries < MaxMoveRetries &&
                            mMovementProvider->RequestMove(*this, mMoveGoal)) {
                            ++mMoveRetries;
                            UE_LOG(LogTemp, Verbose, "[Unit] {}: no progress for 1s but moved {:.2f}m (detour), keep going ({}/{})", GetName(), Travel, mMoveRetries,
                                MaxMoveRetries);
                        } else {
                            if (Status == Engine::EPathFollowingStatus::Blocked) {
                                UE_LOG(LogTemp, Verbose, "[Unit] {}: blocked, moved only {:.2f}m in 1s (retries {}/{}), stop", GetName(), Travel, mMoveRetries,
                                    MaxMoveRetries);
                            }

                            // 목적지에 닿았으면 AttackMove도 끝입니다. 막혀서 선 거면 켜 둔 채로 Idle에서 다시 출발해 봅니다.
                            if (Status == Engine::EPathFollowingStatus::Arrived) {
                                mAttackMoving = false;
                            }

                            SetState(TowerDefense::EUnitState::Idle);
                        }
                    }
                }
                break;

            case TowerDefense::EUnitState::Chase:
                UpdateChase(DeltaTime);
                break;

            case TowerDefense::EUnitState::Attack:
                UpdateAttack(DeltaTime);
                break;

            case TowerDefense::EUnitState::Idle:
                // 서 있는 유닛도 AcquireRadius(12m) 안에 적이 들어오면 스스로 쫓아가 싸웁니다. 찾으면 Chase로 바뀝니다. 탐색은 0.25초마다 한 번입니다.
                if (TryAcquireTargetThrottled(DeltaTime)) {
                    break;
                }

                if (mAttackMoving && mMarchRetryInterval > 0.0f && !mOneShotPlaying && (mMarchRetryRemaining -= DeltaTime) <= 0.0f) {
                    ResumeAttackMoveOrIdle();
                }
                break;

            case TowerDefense::EUnitState::Dead:
                // 시체 정리: 언리얼 SetLifeSpan처럼 시간이 다 되면 지웁니다. 예: 수명 5초 → 쓰러지고 5초 뒤 사라짐.
                // Tick 도중 Destroy해도 월드가 이번 순회가 끝난 뒤에 지웁니다(UWorld::FlushPendingActors).
                mTimeSinceDeath += DeltaTime;

                if (mCorpseLifeSpan > 0.0f && mTimeSinceDeath >= mCorpseLifeSpan) {
                    UE_LOG(LogTemp, Verbose, "[Ragdoll] {}: corpse removed after {:.1f}s", GetName(), mTimeSinceDeath);
                    Destroy();
                    return;
                }
                break;
        }

        // 걷는 방향이 정해진 뒤, 그 방향으로 0.5초 안에 부딪히면 옆으로 꺾고(RVO), 마지막으로 밀어내기를 더합니다.
        // 회피 디버그 선은 매 프레임 지우고, 이번 프레임에 피할 때만 ApplyAvoidance가 다시 넣습니다.
        if (TowerDefense::UAvoidanceDebugComponent* AvoidanceDebug{mAvoidanceDebug.Get()}) {
            AvoidanceDebug->ClearAvoiding();
        }

        // 공중 유닛은 지상 유닛과 겹쳐도 비켜 주거나 밀지 않습니다.
        if (mIsAirUnit) {
            return;
        }

        // 회피·비켜 주기·밀어내기는 유닛마다 2프레임에 1번만 계산합니다(짝수 번호는 짝수 프레임, 홀수 번호는 홀수 프레임).
        // 공격 중(Attack)과 죽은 유닛은 아래 상태 조건에서 이미 빠집니다. 걷다 멈춘 방향은 1프레임 그대로 가도 눈에 띄지 않습니다.
        ++mThrottleFrame;
        const bool Evaluate{((mThrottleFrame + mThrottleSlot) & 1u) == 0u};
        mSeparationRestTimer -= DeltaTime;

        if (mState == TowerDefense::EUnitState::Move || mState == TowerDefense::EUnitState::Chase) {
            const Core::FScopedStatTimer Timer{gStatAvoidance};
            ApplyAvoidance(DeltaTime, Evaluate);
        }

        // 서 있는 유닛은 자기 쪽으로 걸어오는 같은 편에게 길을 비켜 줍니다.
        if (mState == TowerDefense::EUnitState::Idle && Evaluate) {
            const Core::FScopedStatTimer Timer{gStatYield};
            ApplyYield(2.0f);
        }

        // 가까운 이웃이 없다고 확인되면 SeparationRestTime 동안 검사를 건너뜁니다.
        if (Evaluate && mSeparationRestTimer <= 0.0f &&
            (mState == TowerDefense::EUnitState::Move || mState == TowerDefense::EUnitState::Chase || mState == TowerDefense::EUnitState::Idle)) {
            const Core::FScopedStatTimer Timer{gStatSeparation};

            if (!ApplySeparation()) {
                mSeparationRestTimer = SeparationRestTime;
            }
        }
    }

    bool TowerDefense::ATDUnit::ApplySeparation() {
        // 유지하고 싶은 중심 사이 거리(m)와 밀기 세기입니다. 캡슐 반지름 0.35 × 2 = 0.7m에 여유 0.3m.
        // 2프레임에 1번만 부르므로 세기를 1.5의 2배로 줘 평균 밀기 세기를 같게 합니다.
        constexpr float Spacing{1.0f};
        constexpr float Weight{3.0f};

        const Engine::UWorld* World{GetWorld()};

        if (World == nullptr || World->GetPersistentLevel() == nullptr) {
            return true;
        }

        const FVector Self{GetActorLocation()};
        FVector Push{};
        bool Crowded{};

        // Spacing 안의 상대만 밉니다.
        for (const TowerDefense::ATDUnit* Other : QueryNearbyUnits(*World, Self, Spacing, gUnitTickDeltaTime)) {
            if (Other == nullptr || Other == this || Other->GetWorld() != World || Other->mIsSpawnTemplate || Other->mIsAirUnit || Other->IsPendingDestroy() ||
                Other->mState == TowerDefense::EUnitState::Dead) {
                continue;
            }

            FVector Away{Self - Other->GetActorLocation()};
            Away.z = 0.0f;
            const float Gap{Away.Length()};

            if (Gap >= Spacing) {
                continue;
            }

            Crowded = true;

            // 정확히 같은 자리면 방향이 없으므로, 주소 크기로 한쪽은 +X, 다른 쪽은 −X로 정해 갈라섭니다.
            if (Gap < 0.001f) {
                Push += FVector{this < Other ? 1.0f : -1.0f, 0.0f, 0.0f};
                continue;
            }

            // 방향(길이 1) × 겹친 비율. 예: 0.6m → (1 − 0.6) / 1 = 0.4. 가까울수록 세게 밉니다.
            Push += Away / Gap * ((Spacing - Gap) / Spacing);
        }

        if (Push.LengthSquared() > 0.0001f) {
            // 박스 쪽(NavMesh 밖)으로 미는 것이면 밀지 않습니다. 길은 박스에서 0.35m, 몸 반지름은 0.3m라 여유가 5cm뿐입니다.
            if (IsNavigableToward(Push)) {
                AddMovementInput(Push, Weight);
            }
        }

        return Crowded;
    }

    void TowerDefense::ATDUnit::UpdateTravelSamples(float DeltaTime) {
        // 0.5초마다 위치를 하나 찍고 최근 3개만 둡니다. 가장 오래된 것이 1~1.5초 전 위치입니다. (언리얼은 0.5초 × 10개)
        constexpr float SampleInterval{0.5f};

        mTravelSampleTimer -= DeltaTime;

        if (mTravelSampleTimer > 0.0f) {
            return;
        }

        mTravelSampleTimer = SampleInterval;
        mTravelSamples[0] = mTravelSamples[1];
        mTravelSamples[1] = mTravelSamples[2];
        mTravelSamples[2] = GetActorLocation();

        if (mTravelSampleCount < 3) {
            ++mTravelSampleCount;
        }
    }

    float TowerDefense::ATDUnit::GetRecentTravel() const {
        if (mTravelSampleCount < 3) {
            return 0.0f;
        }

        // 예: 1초 전 (0,0), 지금 (0.3, 0.8) → 0.85m 움직임. 피하느라 옆으로 돌면 이 값이 큽니다. 정말 끼었으면 0.1m도 안 됩니다.
        FVector Moved{GetActorLocation() - mTravelSamples[0]};
        Moved.z = 0.0f;
        return Moved.Length();
    }

    bool TowerDefense::ATDUnit::IsNavigableToward(const FVector& Direction) const {
        const Core::FScopedStatTimer Timer{gStatNavProbe};

        // 몸 반지름(0.3m)보다 조금 앞을 봅니다. 그 점이 NavMesh 위면 그쪽으로 밀려도 벽·박스에 닿지 않습니다.
        constexpr float ProbeDistance{0.4f};
        constexpr float MaxProjectionOffset{0.1f};

        const Engine::UWorld* World{GetWorld()};
        const auto* Navigation{World != nullptr ? World->GetSubsystem<Engine::UNavigationSystem>() : nullptr};
        const Engine::UCapsuleComponent* Capsule{GetCapsuleComponent()};

        if (Navigation == nullptr || Capsule == nullptr) {
            return true;
        }

        FVector Flat{Direction};
        Flat.z = 0.0f;
        const float Length{Flat.Length()};

        if (Length < 0.0001f) {
            return true;
        }

        // 발 위치에서 그 방향으로 0.4m. 예: 발 (2, 5, 0), 방향 (0, 1) → (2, 5.4, 0).
        FVector Probe{GetActorLocation() + Flat / Length * ProbeDistance};
        Probe.z -= Capsule->GetScaledCapsuleHalfHeight().GetBase();

        // 엔진에 "점이 NavMesh 위인가" 함수가 없어서, 흐름장 격자와 같은 방법으로 제자리 경로를 요청해 붙는 위치를 봅니다.
        // 점이 박스 안이면 NavMesh 가장자리로 붙으므로 붙은 위치가 0.1m보다 멀어집니다.
        const Engine::FNavigationPath Path{Navigation->FindPath(Probe, Probe)};

        if (Path.mStatus != Engine::ENavigationPathStatus::Complete || Path.mPoints.empty()) {
            return false;
        }

        FVector Offset{Path.mPoints[0] - Probe};
        Offset.z = 0.0f;
        return Offset.Length() <= MaxProjectionOffset;
    }

    bool TowerDefense::ATDUnit::IsSameMoveGroup(const TowerDefense::ATDUnit& Other) const {
        // 상대가 먼저 도착해 서 있어도(Idle) 같은 명령을 받은 동료면 같은 그룹입니다. 진형 자리는 1.2m 간격이라 서로 길을 막지 않습니다.
        return mMoveGroup != 0 && Other.mMoveGroup == mMoveGroup;
    }

    void TowerDefense::ATDUnit::ApplyYield(float Weight) {
        // 0.5초 앞을 보는 것은 RVO와 같습니다. 걸어오는 유닛 기준으로 "나와 부딪히는지"를 봅니다.
        constexpr float Horizon{0.5f};
        constexpr float MinMovingSpeed{0.5f}; // 이보다 느리면 서 있는 것으로 봅니다(m/s).

        const Engine::UWorld* World{GetWorld()};
        const Engine::UCapsuleComponent* Capsule{GetCapsuleComponent()};
        const TowerDefense::UHealthComponent* MyHealth{mHealth.Get()};

        if (World == nullptr || World->GetPersistentLevel() == nullptr || Capsule == nullptr || MyHealth == nullptr) {
            return;
        }

        const FVector Self{GetActorLocation()};
        const float SelfRadius{Capsule->GetScaledCapsuleRadius().GetBase()};
        FVector Step{};
        const TowerDefense::ATDUnit* YieldTo{};

        // Horizon 안에 나와 부딪히려면 상대는 (반지름 합 + 상대 속력 × Horizon) 안에 있어야 합니다. 반지름은 격자에서 본 가장 큰 값을 씁니다.
        const FUnitGrid& Grid{GetUnitGrid(*World)};
        const float YieldReach{SelfRadius + Grid.mMaxRadius + Grid.mMaxSpeed * 1.5f * Horizon};

        for (const TowerDefense::ATDUnit* Other : QueryNearbyUnits(*World, Self, YieldReach, gUnitTickDeltaTime)) {
            if (Other == nullptr || Other == this || Other->GetWorld() != World || Other->mIsSpawnTemplate || Other->mIsAirUnit || Other->IsPendingDestroy() ||
                Other->mState == TowerDefense::EUnitState::Dead) {
                continue;
            }

            // 같은 명령을 받은 동료에게는 비켜 주지 않습니다. 걸어오는 쪽도 나를 피하지 않고, 밀어내기로만 간격을 맞춥니다.
            if (IsSameMoveGroup(*Other)) {
                continue;
            }

            // 같은 편에게만 비켜 줍니다. 적이 걸어온다고 자리를 내주지는 않습니다.
            const TowerDefense::UHealthComponent* OtherHealth{Other->mHealth.Get()};

            if (OtherHealth == nullptr || OtherHealth->GetTeam() != MyHealth->GetTeam()) {
                continue;
            }

            const Engine::UCharacterMovementComponent* OtherMovement{Other->GetCharacterMovement()};
            FVector OtherVelocity{OtherMovement != nullptr ? OtherMovement->GetVelocity() : FVector{}};
            OtherVelocity.z = 0.0f;
            const float OtherSpeed{OtherVelocity.Length()};

            if (OtherSpeed < MinMovingSpeed) {
                continue;
            }

            const Engine::UCapsuleComponent* OtherCapsule{Other->GetCapsuleComponent()};
            const float Radius{SelfRadius + (OtherCapsule != nullptr ? OtherCapsule->GetScaledCapsuleRadius().GetBase() : SelfRadius)};

            // 상대가 걸어오는 쪽에서 본 내 위치. 예: 상대 (0,0)이 (6,0)m/s로 오고 나는 (2, 0.3) → 0.33초 뒤 부딪힘.
            FVector ToMe{Self - Other->GetActorLocation()};
            ToMe.z = 0.0f;

            if (TimeToCollision(ToMe, OtherVelocity, Radius, Horizon) < 0.0f) {
                continue;
            }

            // 상대의 진행 방향에 수직인 쪽으로 비킵니다. 내가 진행선 왼쪽에 있으면 더 왼쪽으로, 오른쪽이면 더 오른쪽으로.
            // 예: 진행 방향 (1,0), 나 (2, 0.3) → 진행선에서 옆으로 (0, 0.3) → 비킬 방향 (0, 1).
            const FVector Forward{OtherVelocity / OtherSpeed};
            const float Along{ToMe.x * Forward.x + ToMe.y * Forward.y};
            FVector Side{ToMe - Forward * Along};

            // 정확히 진행선 위면 옆이 정해지지 않으므로 주소 크기로 왼쪽/오른쪽을 정합니다(밀어내기와 같은 방식).
            if (Side.LengthSquared() < 0.0001f) {
                Side = this < Other ? FVector{-Forward.y, Forward.x, 0.0f} : FVector{Forward.y, -Forward.x, 0.0f};
            }

            Step += Side / Side.Length();
            YieldTo = Other;
        }

        if (YieldTo != mYieldTo) {
            if (YieldTo != nullptr) {
                UE_LOG(LogTemp, Verbose, "[Yield] {}: stepping aside for {}", GetName(), YieldTo->GetName());
            } else {
                UE_LOG(LogTemp, Verbose, "[Yield] {}: path clear, standing still", GetName());
            }

            mYieldTo = YieldTo;
        }

        if (Step.LengthSquared() > 0.0001f) {
            // 비킬 쪽이 박스(NavMesh 밖)면 비키지 않습니다. 걸어오는 쪽이 RVO로 돌아갑니다.
            if (IsNavigableToward(Step)) {
                AddMovementInput(Step, Weight);
            }
        }
    }

    const Core::TArray<TowerDefense::ATDUnit::FCollisionNeighbor>& TowerDefense::ATDUnit::CollectCollisionNeighbors(float Speed) const {
        static Core::TArray<FCollisionNeighbor> Neighbors{};
        Neighbors.clear();

        const Engine::UWorld* World{GetWorld()};
        const Engine::UCapsuleComponent* Capsule{GetCapsuleComponent()};

        if (World == nullptr || World->GetPersistentLevel() == nullptr || Capsule == nullptr) {
            return Neighbors;
        }

        const FVector Self{GetActorLocation()};
        const float SelfRadius{Capsule->GetScaledCapsuleRadius().GetBase()};

        // CollisionHorizon 안에 부딪히려면 상대는 (반지름 합 + 상대 속도 × CollisionHorizon) 안에 있어야 합니다. 상대 속력은 (내 속력 + 가장 빠른 속력)을 넘지 않습니다.
        const FUnitGrid& Grid{GetUnitGrid(*World)};
        const float CollisionReach{SelfRadius + Grid.mMaxRadius + (Speed + Grid.mMaxSpeed * 1.5f) * CollisionHorizon};

        for (const TowerDefense::ATDUnit* Other : QueryNearbyUnits(*World, Self, CollisionReach, gUnitTickDeltaTime)) {
            if (Other == nullptr || Other == this || Other->GetWorld() != World || Other->mIsSpawnTemplate || Other->mIsAirUnit || Other->IsPendingDestroy() ||
                Other->mState == TowerDefense::EUnitState::Dead) {
                continue;
            }

            // 같은 명령을 받은 동료는 피하지 않습니다(먼저 도착해 서 있어도). 너무 붙는 것은 밀어내기(1m 간격)가 맡습니다.
            // 언리얼의 AvoidanceGroup/GroupsToIgnore와 같은 생각입니다.
            if (IsSameMoveGroup(*Other)) {
                continue;
            }

            const Engine::UCharacterMovementComponent* OtherMovement{Other->GetCharacterMovement()};
            const Engine::UCapsuleComponent* OtherCapsule{Other->GetCapsuleComponent()};
            Neighbors.push_back({Other, Other->GetActorLocation() - Self, OtherMovement != nullptr ? OtherMovement->GetVelocity() : FVector{},
                SelfRadius + (OtherCapsule != nullptr ? OtherCapsule->GetScaledCapsuleRadius().GetBase() : SelfRadius)});
        }

        return Neighbors;
    }

    float TowerDefense::ATDUnit::FindSoonestCollision(const Core::TArray<FCollisionNeighbor>& Neighbors, const FVector& Velocity, const TowerDefense::ATDUnit*& OutOther) {
        OutOther = nullptr;
        float Soonest{-1.0f};

        for (const FCollisionNeighbor& Neighbor : Neighbors) {
            const float Time{TimeToCollision(Neighbor.mOffset, Velocity - Neighbor.mVelocity, Neighbor.mRadius, CollisionHorizon)};

            // 0초(이미 겹침)는 밀어내기 몫이라 빼고, 가장 빨리 부딪힐 상대를 고릅니다.
            if (Time > 0.0f && (Soonest < 0.0f || Time < Soonest)) {
                Soonest = Time;
                OutOther = Neighbor.mUnit;
            }
        }

        return Soonest;
    }

    void TowerDefense::ATDUnit::ApplyAvoidance(float DeltaTime, bool Evaluate) {
        // 3단계: 한 번 꺾으면 그 방향을 0.2초 붙잡습니다. 언리얼 LockTimeAfterAvoid와 같은 값입니다.
        constexpr float LockTime{0.2f};

        // 5단계: 같은 상대를 피하는 동안 처음 고른 쪽(왼쪽 +, 오른쪽 −)을 이 시간만큼 기억합니다. 그 상대와 또 부딪힐 것 같으면 다시 채웁니다.
        constexpr float SideMemoryTime{1.0f};

        mAvoidLockTimer -= DeltaTime;
        mAvoidSideTimer -= DeltaTime;
        const Engine::UCharacterMovementComponent* Movement{GetCharacterMovement()};

        if (Movement == nullptr) {
            return;
        }

        // 이번 프레임에 걸으려는 속도 = 입력 방향(길이 최대 1) × 최고 속도. 예: 입력 (1,0), 6m/s → (6,0).
        FVector Input{GetPendingMovementInputVector()};
        Input.z = 0.0f;
        const float InputLength{Input.Length()};

        if (InputLength < 0.01f) {
            return;
        }

        const float Scale{std::min(InputLength, 1.0f)};
        const FVector Direction{Input / InputLength};
        const float Speed{Scale * Movement->GetMaxWalkSpeed()};

        // 고정 중이면 후보 검사를 건너뛰고 지난번에 고른 방향 그대로 갑니다. 예: +85°를 고른 뒤 0.2초 동안은 −85°로 뒤집지 않습니다.
        if (mAvoidLockTimer > 0.0f) {
            ConsumeMovementInputVector();
            AddMovementInput(mAvoidLockDirection, Scale);

            if (TowerDefense::UAvoidanceDebugComponent* AvoidanceDebug{mAvoidanceDebug.Get()}) {
                AvoidanceDebug->SetAvoiding(Direction, mAvoidLockDirection, mAvoidLockHitLocation, true);
            }
            return;
        }

        // 새로 부딪힘을 검사하는 것은 유닛마다 2프레임에 1번입니다. 쉬는 프레임은 원래 방향으로 갑니다.
        if (!Evaluate) {
            return;
        }

        const TowerDefense::ATDUnit* Hit{};
        // 아래 방향 후보는 속력이 모두 같고 검사하는 동안 아무도 움직이지 않으므로, 이웃은 한 번만 모읍니다.
        const Core::TArray<FCollisionNeighbor>& Neighbors{CollectCollisionNeighbors(Speed)};
        const float HitTime{FindSoonestCollision(Neighbors, Direction * Speed, Hit)};

        // 0.5초 안에 부딪힐 상대가 없으면 원래 방향 그대로 갑니다.
        if (HitTime < 0.0f) {
            if (mAvoidTurn != 0.0f) {
                UE_LOG(LogTemp, Verbose, "[RVO] {}: path clear, back to original direction", GetName());
                mAvoidTurn = 0.0f;
            }

            mPredictedHit = nullptr;
            return;
        }

        // 후보: 원래 방향에서 오른쪽(−)·왼쪽(+)으로 23°, 40°, 55°, 85°. 언리얼과 같은 각도입니다.
        constexpr float Angles[]{23.0f, -23.0f, 40.0f, -40.0f, 55.0f, -55.0f, 85.0f, -85.0f};
        constexpr float DegreesToRadians{3.14159265f / 180.0f};

        float BestTurn{};
        float BestScore{-1.0e9f};
        bool FoundClear{};
        float LatestTurn{};
        float LatestTime{HitTime};

        // 같은 상대를 1초 안에 또 피하는 중이면 지난번과 같은 쪽 후보만 봅니다.
        // 예: ATDUnit_2를 −23°(오른쪽)로 피했으면 다음에도 −23·−40·−55·−85°만. 좌우를 번갈아 고르며 허둥대는 것을 막습니다.
        // 그쪽에 안 부딪히는 후보가 하나도 없을 때만 반대쪽도 봅니다.
        const bool RememberSide{Hit == mAvoidSideOpponent && mAvoidSideTimer > 0.0f && mAvoidSide != 0.0f};

        auto SearchCandidates = [&](float OnlySide) {
            for (const float Turn : Angles) {
                if (OnlySide != 0.0f && Turn * OnlySide < 0.0f) {
                    continue;
                }

                // 수평으로 Turn만큼 돌린 방향. 예: (1,0)을 +40° → (0.77, 0.64).
                const float Cos{std::cos(Turn * DegreesToRadians)};
                const float Sin{std::sin(Turn * DegreesToRadians)};
                const FVector Candidate{Direction.x * Cos - Direction.y * Sin, Direction.x * Sin + Direction.y * Cos, 0.0f};

                const TowerDefense::ATDUnit* CandidateHit{};
                const float CandidateTime{FindSoonestCollision(Neighbors, Candidate * Speed, CandidateHit)};

                if (CandidateTime < 0.0f) {
                    // 안 부딪히는 후보 중 원래 방향으로 가장 많이 가는 것. 점수 = 후보 · 원래 방향 = cos(각도). 예: 23° → 0.92, 85° → 0.09.
                    const float Score{Candidate.x * Direction.x + Candidate.y * Direction.y};

                    if (Score > BestScore) {
                        BestScore = Score;
                        BestTurn = Turn;
                        FoundClear = true;
                    }
                } else if (CandidateTime > LatestTime) {
                    LatestTime = CandidateTime;
                    LatestTurn = Turn;
                }
            }
        };

        SearchCandidates(RememberSide ? mAvoidSide : 0.0f);

        if (RememberSide && !FoundClear) {
            SearchCandidates(0.0f);
        }

        const float Turn{FoundClear ? BestTurn : LatestTurn};

        if (Hit != mPredictedHit || Turn != mAvoidTurn) {
            UE_LOG(LogTemp, Verbose, "[RVO] {}: would hit {} in {:.2f}s -> turn {:+.0f}deg{}", GetName(), Hit != nullptr ? Hit->GetName() : "?", HitTime, Turn,
                FoundClear ? "" : " (no clear way, latest hit)");
            mPredictedHit = Hit;
            mAvoidTurn = Turn;
        }

        if (Turn == 0.0f) {
            return;
        }

        // 고른 쪽을 기억합니다. 예: −40°면 오른쪽(−1). 같은 상대와 또 부딪힐 것 같으면 1초를 다시 채웁니다.
        mAvoidSideOpponent = Hit;
        mAvoidSide = Turn > 0.0f ? 1.0f : -1.0f;
        mAvoidSideTimer = SideMemoryTime;

        // 이번 프레임 입력을 비우고 고른 방향으로 다시 넣습니다. 세기(Scale)는 원래와 같습니다.
        const float Cos{std::cos(Turn * DegreesToRadians)};
        const float Sin{std::sin(Turn * DegreesToRadians)};
        const FVector Chosen{Direction.x * Cos - Direction.y * Sin, Direction.x * Sin + Direction.y * Cos, 0.0f};
        ConsumeMovementInputVector();
        AddMovementInput(Chosen, Scale);

        mAvoidLockDirection = Chosen;
        mAvoidLockTimer = LockTime;
        mAvoidLockHitLocation = Hit != nullptr ? Hit->GetActorLocation() : GetActorLocation();

        if (TowerDefense::UAvoidanceDebugComponent* AvoidanceDebug{mAvoidanceDebug.Get()}) {
            AvoidanceDebug->SetAvoiding(Direction, Chosen, mAvoidLockHitLocation, Hit != nullptr);
        }
    }

    void TowerDefense::ATDUnit::EndPlay() {
        // 웨이브 러너가 먼저 끝나도 공유 NavMesh의 미처리 요청과 부분 경로는 지웁니다.
        TowerDefense::FNavMeshMovementProvider::Get().Stop(*this);
        UnregisterActiveUnit(this);
        UpdateMoveLoopSound(false);

        for (const auto& Component : GetComponents()) {
            if (auto* Commandable{CoreUObject::Cast<TowerDefense::UCommandableComponent>(Component.get())}) {
                Commandable->GetOnCommand().RemoveAll(this);
            }
        }

        GetOnAnimNotify().RemoveAll(this);
        UpdateSkillEffects(0.0f, true);
        for (const auto& Part : mTridentParts) {
            if (auto* Actor{Part.Get()}; Actor && !Actor->IsPendingDestroy()) Actor->Destroy();
        }
        mTridentParts.clear();
        if (auto* Mount{mMount.Get()}; Mount && !Mount->IsPendingDestroy()) Mount->Destroy();
        mMount = {};

        if (TowerDefense::UHealthComponent* Health{mHealth.Get()}) {
            Health->GetOnDamaged().RemoveAll(this);
            Health->GetOnDeath().RemoveAll(this);
        }

        Engine::ACharacter::EndPlay();
    }

    void TowerDefense::ATDUnit::HandleCommand(const TowerDefense::FUnitCommand& Command) {
        if (mState == TowerDefense::EUnitState::Dead) {
            return;
        }

        if (IsQuestionStunned()) return;

        // 새 명령은 이전 AttackMove를 끝냅니다. AttackMove 자신만 아래에서 다시 켭니다.
        mDebugMoveDelay = 0.0f;
        mAttackMoving = false;

        switch (Command.Type) {
            case TowerDefense::ECommandType::AttackMove:
                mAttackMoving = true;
                mMarchRetryInterval = Command.MarchRetryInterval;
                [[fallthrough]];  // 걷기 시작은 Move와 같습니다. 적 발견은 Tick의 Move 상태에서 합니다.

            case TowerDefense::ECommandType::Move:
                mTarget = {};
                mMoveGoal = Command.Location;
                mMoveRetries = 0;

                // 같은 프레임에 받은 이동 명령끼리 같은 그룹입니다. 같은 그룹끼리는 걷는 동안 RVO로 서로 피하지 않습니다.
                if (const Engine::UWorld* World{GetWorld()}) {
                    if (World->GetTimeSeconds() != gLastMoveCommandTime) {
                        gLastMoveCommandTime = World->GetTimeSeconds();
                        ++gMoveGroupCounter;
                    }

                    mMoveGroup = gMoveGroupCounter;
                }

                // 길이 없으면(NavMesh 밖, 막힌 곳) 움직이지 않고 그 자리에 섭니다.
                if (mMovementProvider != nullptr && mMovementProvider->RequestMove(*this, mMoveGoal)) {
                    SetState(TowerDefense::EUnitState::Move);
                } else {
                    SetState(TowerDefense::EUnitState::Idle);
                }
                break;

            case TowerDefense::ECommandType::Stop:
                if (mMovementProvider != nullptr) {
                    mMovementProvider->Stop(*this);
                }

                mTarget = {};
                SetState(TowerDefense::EUnitState::Idle);
                break;

            case TowerDefense::ECommandType::Attack: {
                Engine::AActor* Target{Command.Target.Get()};

                // 공격 능력이 없거나, 대상이 없거나, 자기 자신이면 무시합니다.
                if (mAttack.Get() == nullptr || Target == nullptr || Target == this) {
                    break;
                }

                // 목표 위치로 첫 경로를 요청합니다. 사거리 판정은 다음 Tick부터 UpdateChase가 합니다.
                mTarget = Command.Target;
                SetState(TowerDefense::EUnitState::Chase);
                mChaseGoal = GetFeetPoint(*Target, *this);
                if (mMovementProvider == nullptr || !mMovementProvider->RequestMove(*this, mChaseGoal)) {
                    mTarget = {};
                    SetState(TowerDefense::EUnitState::Idle);
                }
                break;
            }
        }
    }

    void TowerDefense::ATDUnit::StartDebugMove() {
        HandleCommand({mDebugAttackMove ? ECommandType::AttackMove : ECommandType::Move, mDebugMoveGoal, {}, mDebugAttackMoveInterval});
    }

    TowerDefense::EUnitState TowerDefense::ATDUnit::GetState() const {
        return mState;
    }

    void TowerDefense::ATDUnit::SetMovementProvider(TowerDefense::IMovementProvider* Provider) {
        // 공중 유닛은 웨이브나 연출이 NavMesh·흐름장 방식을 지정해도 항상 날아서 움직입니다.
        auto* Next{mIsAirUnit ? &TowerDefense::FFlyingMovementProvider::Get() : Provider};
        if (mMovementProvider != nullptr && mMovementProvider != Next) {
            mMovementProvider->Stop(*this);
        }
        mMovementProvider = Next;
    }

    void TowerDefense::ATDUnit::UpdateFlightAltitude(float DeltaTime) {
        if (!mIsAirUnit || mState == TowerDefense::EUnitState::Dead || DeltaTime <= 0.0f) {
            return;
        }

        const TowerDefense::ATDGameMode* GameMode{TowerDefense::ATDGameMode::Get(this)};
        const TowerDefense::AFogOfWar* Fog{GameMode != nullptr ? GameMode->GetFogOfWar() : nullptr};
        const FVector Location{GetActorLocation()};
        float Ground{};

        if (Fog == nullptr || !Fog->GetGroundHeight(Location.x, Location.y, Ground)) {
            return;
        }

        // 액터 위치는 캡슐 중심이라 발 높이에 반 높이를 더합니다. 예: 지면 7.8 + 떠 있는 높이 3.0 + 반 높이 0.9 = 11.7.
        const Engine::UCapsuleComponent* Capsule{GetCapsuleComponent()};
        const float HalfHeight{Capsule != nullptr ? Capsule->GetScaledCapsuleHalfHeight().GetBase() : 0.0f};
        const float Step{std::clamp(Ground + mFlightHeight + HalfHeight - Location.z, -mFlightClimbSpeed * DeltaTime, mFlightClimbSpeed * DeltaTime)};

        if (std::abs(Step) > 0.0001f) {
            SetActorLocation(Location + FVector{0.0f, 0.0f, Step});
        }
    }

    Engine::UPathFollowingComponent* TowerDefense::ATDUnit::GetPathFollowing() const {
        return mPathFollowing.Get();
    }

    void TowerDefense::ATDUnit::RefreshComponents() {
        // ACharacter가 기본으로 붙이는 3인칭 카메라 팔(CameraBoom)은 매 프레임 월드 전체에 광선을 쏴 카메라가 벽에 막히는지 봅니다.
        // RTS 유닛은 이 카메라를 쓰지 않는데, 유닛 11명이면 프레임당 광선 11번이 바닥·본진 메시의 삼각형을 모두 검사해 최대 15ms를 썼습니다.
        DisableUnusedCameraBoom(*this);

        // 맵에 배치된 유닛은 저장된 컴포넌트만 갖고, 스폰된 유닛은 나중에 붙은 컴포넌트가 있습니다. 둘 다 여기서 다시 찾습니다.
        for (const auto& Component : GetComponents()) {
            if (auto* PathFollowing{CoreUObject::Cast<Engine::UPathFollowingComponent>(Component.get())}) {
                mPathFollowing = PathFollowing;
            }

            if (auto* Attack{CoreUObject::Cast<TowerDefense::UAttackComponent>(Component.get())}) {
                mAttack = Attack;
            }

            if (auto* Health{CoreUObject::Cast<TowerDefense::UHealthComponent>(Component.get())}) {
                mHealth = Health;
            }
        }

        // 경로 컴포넌트가 없으면 붙입니다. NavMesh 이동은 이 컴포넌트가 경로를 들고 있어야 합니다.
        if (mPathFollowing.Get() == nullptr) {
            auto PathFollowing{CoreUObject::NewObject<Engine::UPathFollowingComponent>()};
            PathFollowing->SetName("PathFollowing");
            Engine::UPathFollowingComponent* Added{PathFollowing.get()};

            if (AddComponent(std::move(PathFollowing))) {
                mPathFollowing = Added;
            }
        }

        // M6 디버그: 진형 자리 배정의 교환 전·후 선을 그리는 컴포넌트를 붙입니다. Lua가 자리를 넣기 전까지는 아무것도 그리지 않습니다.
        bool HasFormationDebug{};

        for (const auto& Component : GetComponents()) {
            HasFormationDebug = HasFormationDebug || CoreUObject::Cast<TowerDefense::UFormationDebugComponent>(Component.get()) != nullptr;
        }

        if (!HasFormationDebug) {
            auto FormationDebug{CoreUObject::NewObject<TowerDefense::UFormationDebugComponent>()};
            FormationDebug->SetName("FormationDebug");
            AddComponent(std::move(FormationDebug));
        }

        // RVO 4단계 디버그: 피하는 동안 원래 방향(검정)·꺾은 방향(파랑)·부딪힐 뻔한 상대(자홍)를 그리는 컴포넌트를 붙입니다.
        mAvoidanceDebug = nullptr;

        for (const auto& Component : GetComponents()) {
            if (auto* Existing{CoreUObject::Cast<TowerDefense::UAvoidanceDebugComponent>(Component.get())}) {
                mAvoidanceDebug = Existing;
            }
        }

        if (mAvoidanceDebug.Get() == nullptr) {
            auto AvoidanceDebug{CoreUObject::NewObject<TowerDefense::UAvoidanceDebugComponent>()};
            AvoidanceDebug->SetName("AvoidanceDebug");
            TowerDefense::UAvoidanceDebugComponent* Added{AvoidanceDebug.get()};

            if (AddComponent(std::move(AvoidanceDebug))) {
                mAvoidanceDebug = Added;
            }
        }

        // 체력: 맞으면 피격 애니, 0이 되면 Dead. 두 번 불려도 중복 구독하지 않게 먼저 뺍니다. 알림을 보내는 쪽(ReceiveDamage)은 C가 구현합니다.
        if (TowerDefense::UHealthComponent* Health{mHealth.Get()}) {
            Health->GetOnDamaged().RemoveAll(this);
            Health->GetOnDeath().RemoveAll(this);
            Health->GetOnDamaged().AddDynamic(this, &TowerDefense::ATDUnit::HandleDamaged);
            Health->GetOnDeath().AddDynamic(this, &TowerDefense::ATDUnit::HandleDeath);
        }

        // 애니: 공격 애니에 피해 타이밍(AttackHit)을 보장하고, 지금 상태 애니를 처음부터 다시 틉니다. (메시가 바뀌었을 수 있음)
        EnsureAttackHitNotify();
        mCurrentAnimation.clear();
        PlayStateAnimation();
    }

    void TowerDefense::ATDUnit::CopySpawnSettingsFrom(const TowerDefense::ATDUnit& Template) {
        // 메시: 같은 모델과 뼈대를 씁니다.
        Engine::USkeletalMeshComponent* Mesh{GetMesh()};
        const Engine::USkeletalMeshComponent* TemplateMesh{Template.GetMesh()};

        if (Mesh != nullptr && TemplateMesh != nullptr) {
            Mesh->SetMeshPath(TemplateMesh->GetMeshPath());
            Mesh->SetSkeletonPath(TemplateMesh->GetSkeletonPath());
            Mesh->SetPhysicsAssetOverride(TemplateMesh->GetPhysicsAssetOverride());

            // 템플릿의 발 위치 보정을 캡슐 중심 기준으로 복사합니다.
            FTransform Transform{Mesh->GetTransform()};
            Transform.mLocation.z = GetActorLocation().z + (TemplateMesh->GetTransform().mLocation.z - Template.GetActorLocation().z);
            Transform.mScale = TemplateMesh->GetTransform().mScale;
            Mesh->SetTransform(Transform);
        }

        // 몸 크기·방향·속도: 큰 병종(포도 폭 1.4m)은 캡슐도 굵고, 모델마다 얼굴 방향과 걷는 속도가 다릅니다.
        mMeshYawOffset = Template.mMeshYawOffset;

        if (Engine::UCapsuleComponent* Capsule{GetCapsuleComponent()}; Capsule != nullptr && Template.GetCapsuleComponent() != nullptr) {
            Capsule->SetCapsuleSize(Template.GetCapsuleComponent()->GetCapsuleRadius(), Template.GetCapsuleComponent()->GetCapsuleHalfHeight());
        }

        if (Engine::UCharacterMovementComponent* Movement{GetCharacterMovement()}; Movement != nullptr && Template.GetCharacterMovement() != nullptr) {
            Movement->SetMaxWalkSpeed(Template.GetCharacterMovement()->GetMaxWalkSpeed());
        }

        // 유닛 자신의 설정: 애니 경로, 공격 타이밍, 디버그 표시. (템플릿 표시는 복사하지 않습니다)
        mIdleAnimation = Template.mIdleAnimation;
        mMoveAnimation = Template.mMoveAnimation;
        mCombatIdleAnimation = Template.mCombatIdleAnimation;
        mAttackAnimation = Template.mAttackAnimation;
        mHitAnimation = Template.mHitAnimation;
        mDeathAnimation = Template.mDeathAnimation;
        mAttackHitRatio = Template.mAttackHitRatio;
        mAttackStartTime = Template.mAttackStartTime;
        mChargeDistance = Template.mChargeDistance;
        mRagdollAngularDamping = Template.mRagdollAngularDamping;
        mRagdollDampBones = Template.mRagdollDampBones;
        mChargeTime = Template.mChargeTime;
        mMeshYawOffset = Template.mMeshYawOffset;
        mDeathPushSpeed = Template.mDeathPushSpeed;
        mMass = Template.mMass;
        mKnockbackPerDamage = Template.mKnockbackPerDamage;
        mUseRagdoll = Template.mUseRagdoll;
        mSkillAnimation = Template.mSkillAnimation;
        mSkillCooldown = Template.mSkillCooldown;
        mSkillRange = Template.mSkillRange;
        mSkillDamage = Template.mSkillDamage;
        mSkillRadius = Template.mSkillRadius;
        mSkillHitRatio = Template.mSkillHitRatio;
        mAttackSound = Template.mAttackSound;
        mSkillCastSound = Template.mSkillCastSound;
        mSkillImpactSound = Template.mSkillImpactSound;
        mSkillEffect = Template.mSkillEffect;
        mSkillEffectHeight = Template.mSkillEffectHeight;
        mSkillEffectDuration = Template.mSkillEffectDuration;
        mDeathSound = Template.mDeathSound;
        mSpawnSound = Template.mSpawnSound;
        mSelectSound = Template.mSelectSound;
        mSpawnEffect = Template.mSpawnEffect;
        mHitEffect = Template.mHitEffect;
        mDeathEffect = Template.mDeathEffect;
        mAttackEffect = Template.mAttackEffect;
        mAttackEffectHeight = Template.mAttackEffectHeight;
        mAttackSelfEffect = Template.mAttackSelfEffect;
        mAttackShake = Template.mAttackShake;
        mProjectileMesh = Template.mProjectileMesh;
        mProjectileMaterial = Template.mProjectileMaterial;
        mProjectileScale = Template.mProjectileScale;
        mProjectileArc = Template.mProjectileArc;
        mLashMaterial = Template.mLashMaterial;
        mLashWidth = Template.mLashWidth;
        mLashHeight = Template.mLashHeight;
        mLashTime = Template.mLashTime;
        mLashMouthBone = Template.mLashMouthBone;
        mLashMouthForward = Template.mLashMouthForward;
        mLashMouthUp = Template.mLashMouthUp;
        mLashHandBones = Template.mLashHandBones;
        mTridentBone = Template.mTridentBone;
        mTridentMaterial = Template.mTridentMaterial;
        mTridentOffset = Template.mTridentOffset;
        mTridentScale = Template.mTridentScale;
        mTridentStabReach = Template.mTridentStabReach;
        mTridentStabTilt = Template.mTridentStabTilt;
        mWeaponShape = Template.mWeaponShape;
        mWeaponAccentMaterial = Template.mWeaponAccentMaterial;
        mWeaponSwing = Template.mWeaponSwing;
        mMountMesh = Template.mMountMesh;
        mMountIdleAnimation = Template.mMountIdleAnimation;
        mMountRunAnimation = Template.mMountRunAnimation;
        mMountScale = Template.mMountScale;
        mMountYawOffset = Template.mMountYawOffset;
        mMountSeatBone = Template.mMountSeatBone;
        mMountRiderBone = Template.mMountRiderBone;
        mMountSeatUp = Template.mMountSeatUp;
        mMoveSound = Template.mMoveSound;
        mMoveLoopSound = Template.mMoveLoopSound;
        mSoundVolume = Template.mSoundVolume;
        mSpawnedFromTemplate = true;
        mCorpseLifeSpan = Template.mCorpseLifeSpan;
        mDebugShowState = Template.mDebugShowState;

        // 공중 유닛 설정: BeginPlay가 이동 방식과 이동 모드를 정할 때 읽으므로 지연 스폰의 BeginPlay 전에 복사합니다.
        mIsAirUnit = Template.mIsAirUnit;
        mFlightHeight = Template.mFlightHeight;
        mFlightClimbSpeed = Template.mFlightClimbSpeed;

        // 정적 메시 몸체(Sol·Sonnet)와 그 위에 붙은 입자는 템플릿 자리 기준의 월드 변환으로 저장돼 있습니다.
        // 그래서 복제본을 잠시 템플릿 자리에 세우고 컴포넌트를 붙인 뒤, 원래 자리로 옮깁니다. 붙은 컴포넌트는 엔진의 부모 따라가기로 함께 옮겨집니다.
        const FTransform WantedTransform{GetActorTransform()};
        const bool MovedToTemplate{SetActorTransform(Template.GetActorTransform())};

        // 템플릿 컴포넌트 → 복제본 컴포넌트입니다. 부모를 찾을 때 씁니다(부모가 먼저 목록에 있어야 합니다).
        std::unordered_map<const Engine::USceneComponent*, Engine::USceneComponent*> Clones{};
        const auto ResolveParent{[&](const Engine::USceneComponent* SourceParent) -> Engine::USceneComponent* {
            if (const auto Found{Clones.find(SourceParent)}; Found != Clones.end()) {
                return Found->second;
            }

            if (SourceParent != nullptr && SourceParent == Template.GetCapsuleComponent()) {
                return GetCapsuleComponent();
            }

            return Mesh;
        }};

        // 체력·공격: 템플릿 것과 같은 값을 채운 새 컴포넌트를 붙입니다. 지연 스폰이면 BeginPlay는 FinishSpawning 때 함께 돕니다.
        for (const auto& Component : Template.GetComponents()) {
            // 정적 메시 몸체: 메시·재질·그림자·충돌 설정을 그대로 옮기고 템플릿과 같은 부모에 붙입니다.
            if (const auto* Body{CoreUObject::Cast<Engine::UStaticMeshComponent>(Component.get())}) {
                auto Copy{CoreUObject::NewObject<Engine::UStaticMeshComponent>()};
                Copy->SetName(Body->GetName());

                for (const char* Name : {"Mesh", "Material", "SlotMaterials", "CastShadow", "CastFarShadow", "ReceiveShadow", "ReceivesDecals", "HiddenInGame",
                         "RaycastEnabled", "GenerateOverlapEvents", "BodyInstance", "CollisionEnabled"}) {
                    if (const CoreUObject::FProperty* Property{Body->GetClass()->FindProperty(Name)}) {
                        Property->CopyValue(Copy.get(), Body);
                    }
                }

                Copy->SetTransform(Body->GetTransform());
                auto* Added{Copy.get()};

                if (AddComponent(std::move(Copy))) {
                    if (Engine::USceneComponent* Parent{ResolveParent(Body->GetAttachParent())}; Parent != nullptr) {
                        Added->SetAttachParent(Parent);
                    }

                    Clones[Body] = Added;
                }
                continue;
            }

            // 본과 노티파이 설정을 복사하고, 부모 클래스의 에셋 경로와 자동 재생·크기 설정도 등록 전에 채웁니다.
            if (const auto* Particle{CoreUObject::Cast<Engine::UBoneParticleComponent>(Component.get())}) {
                auto Copy{CoreUObject::NewObject<Engine::UBoneParticleComponent>()};
                CopyOwnProperties(*Copy, *Particle);
                Copy->SetTemplatePath(Particle->GetTemplatePath());
                Copy->SetAutoActivate(Particle->IsAutoActivate());
                Copy->SetName(Particle->GetName());
                Copy->SetTransform(Particle->GetTransform());
                auto* Added{Copy.get()};
                if (AddComponent(std::move(Copy))) {
                    // 템플릿에서 정적 메시 몸체에 붙어 있었으면 복제한 몸체에, 아니면 스켈레탈 메시에 붙입니다.
                    if (Engine::USceneComponent* Parent{ResolveParent(Particle->GetAttachParent())}; Parent != nullptr) {
                        Added->SetAttachParent(Parent);
                    }
                }
                continue;
            }

            // 본이 없는 일반 입자(예: Sonnet 배기구)입니다. 위치는 템플릿 월드 변환 그대로 두고 템플릿과 같은 부모에 붙입니다.
            if (const auto* Particle{CoreUObject::Cast<Engine::UParticleSystemComponent>(Component.get())}) {
                auto Copy{CoreUObject::NewObject<Engine::UParticleSystemComponent>()};
                Copy->SetTemplatePath(Particle->GetTemplatePath());
                Copy->SetAutoActivate(Particle->IsAutoActivate());
                Copy->SetName(Particle->GetName());
                Copy->SetTransform(Particle->GetTransform());
                auto* Added{Copy.get()};
                if (AddComponent(std::move(Copy))) {
                    if (Engine::USceneComponent* Parent{ResolveParent(Particle->GetAttachParent())}; Parent != nullptr) {
                        Added->SetAttachParent(Parent);
                    }

                    Clones[Particle] = Added;
                }
                continue;
            }

            // 효과음 스크립트(UnitSounds.lua)입니다. 어떤 소리를 낼지는 스크립트가 고릅니다.
            if (const auto* Script{CoreUObject::Cast<Engine::ULuaScriptComponent>(Component.get())}) {
                auto Copy{CoreUObject::NewObject<Engine::ULuaScriptComponent>()};
                Copy->SetName(Script->GetName());
                Copy->SetScriptPath(Script->GetScriptPath());
                AddComponent(std::move(Copy));
                continue;
            }

            if (const auto* Health{CoreUObject::Cast<TowerDefense::UHealthComponent>(Component.get())}; Health != nullptr && mHealth.Get() == nullptr) {
                auto Copy{CoreUObject::NewObject<TowerDefense::UHealthComponent>()};
                CopyOwnProperties(*Copy, *Health);
                Copy->SetName(Health->GetName());
                AddComponent(std::move(Copy));
            }

            if (const auto* Attack{CoreUObject::Cast<TowerDefense::UAttackComponent>(Component.get())}; Attack != nullptr && mAttack.Get() == nullptr) {
                auto Copy{CoreUObject::NewObject<TowerDefense::UAttackComponent>()};
                CopyOwnProperties(*Copy, *Attack);
                Copy->SetName(Attack->GetName());
                AddComponent(std::move(Copy));
            }

            // 명령 받기: 아군 템플릿에만 있습니다. 이게 있어야 클릭 선택(SelectRadius)과 이동 명령을 받습니다. 적 템플릿에는 없어 적은 그대로입니다.
            if (const auto* Commandable{CoreUObject::Cast<TowerDefense::UCommandableComponent>(Component.get())}) {
                bool HasCommandable{};

                for (const auto& Own : GetComponents()) {
                    HasCommandable = HasCommandable || CoreUObject::Cast<TowerDefense::UCommandableComponent>(Own.get()) != nullptr;
                }

                if (!HasCommandable) {
                    auto Copy{CoreUObject::NewObject<TowerDefense::UCommandableComponent>()};
                    CopyOwnProperties(*Copy, *Commandable);
                    Copy->SetName(Commandable->GetName());
                    AddComponent(std::move(Copy));
                }
            }
        }

        // 붙인 컴포넌트가 제자리를 잡았으니 원래 자리로 돌아갑니다.
        if (MovedToTemplate) {
            SetActorTransform(WantedTransform);
        }

        // 지연 스폰(FinishSpawning 전)이면 BeginPlay가 RefreshComponents를 부르므로 여기서 할 일이 없습니다.
        // 이미 시작한 유닛에 복사한 경우만 컴포넌트를 다시 찾습니다.
        if (HasBegunPlay()) {
            RefreshComponents();
        }
    }

    bool TowerDefense::ATDUnit::IsSpawnTemplate() const {
        return mIsSpawnTemplate;
    }

    void TowerDefense::ATDUnit::SetState(TowerDefense::EUnitState State) {
        if (State == EUnitState::Idle && mAttackMoving && mMarchRetryInterval > 0.0f) {
            // 같은 웨이브가 한꺼번에 막혀도 재요청은 서로 다른 프레임에 보냅니다.
            const float Spread{mMarchRetryInterval >= 3.0f ? 0.5f * std::fmod(static_cast<float>(mThrottleSlot) * 0.618034f, 1.0f) : 0.0f};
            mMarchRetryRemaining = mMarchRetryInterval + Spread;
        }
        if (mState == State) {
            return;
        }

        // 화면 없이도 상태 흐름을 확인할 수 있게 로그에 한 줄 남깁니다.
        UE_LOG(LogTemp, Verbose, "[Unit] {}: {} -> {}", GetName(), GetStateName(mState), GetStateName(State));

        mState = State;
        UpdateStateText();
        UpdateMoveLoopSound(State == TowerDefense::EUnitState::Move || State == TowerDefense::EUnitState::Chase);

        // 다시 걷기 시작하거나 죽으면 휘두르던 공격·피격 애니를 끊고 바로 바꿉니다.
        if (State == TowerDefense::EUnitState::Move || State == TowerDefense::EUnitState::Chase || State == TowerDefense::EUnitState::Dead) {
            mOneShotPlaying = false;
        }

        PlayStateAnimation();
    }

    void TowerDefense::ATDUnit::PlayStateAnimation() {
        // 공격·피격 애니가 도는 중이면 끝날 때까지 둡니다. 끝나면 Tick이 다시 부릅니다.
        if (mOneShotPlaying) {
            return;
        }

        const Core::FString* Path{};
        bool Looping{true};

        switch (mState) {
            case TowerDefense::EUnitState::Idle: Path = &mIdleAnimation; break;
            case TowerDefense::EUnitState::Move:
            case TowerDefense::EUnitState::Chase: Path = &mMoveAnimation; break;
            case TowerDefense::EUnitState::Attack: Path = &mCombatIdleAnimation; break;
            case TowerDefense::EUnitState::Dead: Path = &mDeathAnimation; Looping = false; break;
        }

        // 같은 반복 애니를 이미 틀고 있으면 처음부터 다시 틀지 않습니다. (Move → Chase처럼 애니가 같은 전환)
        if (Path == nullptr || *Path == mCurrentAnimation) {
            return;
        }

        PlayAnimationAsset(*Path, Looping);
    }

    bool TowerDefense::ATDUnit::PlayAnimationAsset(const Core::FString& Path, bool Looping) {
        Engine::USkeletalMeshComponent* Mesh{GetMesh()};
        const Asset::UAnimSequence* Sequence{LoadAnimation(Path)};

        if (Mesh == nullptr || Sequence == nullptr) {
            return false;
        }

        Mesh->PlayAnimation(Sequence, Looping);
        mCurrentAnimation = Path;
        return true;
    }

    void TowerDefense::ATDUnit::PlayOneShot(const Core::FString& Path) {
        mOneShotPlaying = PlayAnimationAsset(Path, false);
    }

    bool TowerDefense::ATDUnit::PlayPreviewAction(const Core::FString& Action) {
        if (mState == TowerDefense::EUnitState::Dead) {
            return false;
        }

        // 한 번 애니는 PlayOneShot으로 틀어 끝나면 Tick이 서기로 돌려놓습니다. 피해는 Attack 상태에서만 들어가서(HandleAnimNotify) 헛스윙입니다.
        if (Action == "Attack") {
            // 소리·이펙트·혀·발사체는 진짜 공격처럼 애니의 AttackHit 순간에 냅니다(PlayPreviewAttackHit). 애니가 없으면 바로.
            PlayOneShot(mAttackAnimation);
            SkipAttackStart();
            BeginCharge();
            BeginAttackFlourish();
            BeginTridentStab();
            ArmLash(GetActorLocation() + GetActorTransform().mRotation.ForwardVector() * 2.5f);
            mPreviewAttackPending = mOneShotPlaying;
            if (!mPreviewAttackPending) PlayPreviewAttackHit();
        } else if (Action == "Hit") {
            PlayOneShot(mHitAnimation);
        } else if (Action == "Death" && mUseRagdoll) {
            // 래그돌 유닛의 죽음은 애니가 아니라 래그돌이므로, 미리보기도 Kill과 같이 진짜로 죽여 쓰러지는 모습을 보여 줍니다.
            return PlayPreviewAction("Kill");
        } else if (Action == "Death") {
            PlayOneShot(mDeathAnimation);
            PlayUnitSound(mDeathSound, Engine::ESoundKind::Death);
        } else if (Action == "Walk") {
            // 반복 애니는 끝나지 않으니 mOneShotPlaying을 켜 두어 Tick이 서기로 덮지 않게 합니다. Idle로 풉니다.
            mOneShotPlaying = PlayAnimationAsset(mMoveAnimation, true);
            PlayUnitSound(mMoveSound, Engine::ESoundKind::Voice);
            UpdateMoveLoopSound(true);
        } else if (Action == "Spawn") {
            PlayUnitSound(mSpawnSound, Engine::ESoundKind::Voice);
            SpawnEffectAt(mSpawnEffect, GetFootLocation(), 1.0f);
        } else if (Action == "Idle") {
            UpdateMoveLoopSound(false);
            mOneShotPlaying = false;
            mCurrentAnimation = {};
            PlayStateAnimation();
        } else if (Action == "Kill") {
            TowerDefense::UHealthComponent* Health{mHealth.Get()};

            if (Health == nullptr) {
                return false;
            }

            TowerDefense::FDamageInfo Info{};
            Info.Amount = 1000000.0f;
            Health->ReceiveDamage(Info);
        } else {
            return false;
        }

        UE_LOG(LogTemp, Verbose, "[UnitTest] {}: preview {}", GetName(), Action);
        return true;
    }

    Asset::UAnimSequence* TowerDefense::ATDUnit::LoadAnimation(const Core::FString& Path) const {
        Asset::FAssetManager* Assets{GetWorld() != nullptr ? GetWorld()->GetAssets() : nullptr};

        if (Assets == nullptr || Path.empty()) {
            return nullptr;
        }

        // 에셋 관리자가 한 번 읽은 애니는 캐시해 두므로, 매번 불러도 파일을 다시 읽지 않습니다.
        Core::FString Error{};
        Asset::UAnimSequence* Sequence{Assets->LoadAnimSequence(Core::FilePath::FromUtf8(Path), Error)};

        if (Sequence == nullptr) {
            UE_LOG(LogTemp, Warning, "[Unit] {}: cannot load animation '{}': {}", GetName(), Path, Error);
        }

        return Sequence;
    }

    void TowerDefense::ATDUnit::EnsureAttackHitNotify() {
        // 스킬 애니에도 같은 방식으로 "SkillHit"을 넣습니다. 예: 길이 1.2초, 비율 0.5 → 0.6초에 번개가 떨어짐.
        if (Asset::UAnimSequence* Skill{mSkillAnimation.empty() ? nullptr : LoadAnimation(mSkillAnimation)}) {
            Core::TArray<Asset::FAnimNotifyEvent> SkillNotifies{Skill->GetNotifies()};
            const bool HasSkillHit{std::any_of(SkillNotifies.begin(), SkillNotifies.end(), [](const Asset::FAnimNotifyEvent& Notify) { return Notify.mName == SkillHitNotify; })};

            if (!HasSkillHit) {
                SkillNotifies.push_back({SkillHitNotify, Skill->GetPlayLength() * std::clamp(mSkillHitRatio, 0.0f, 1.0f)});
                Core::FString SkillError{};

                if (!Skill->SetNotifies(std::move(SkillNotifies), SkillError)) {
                    UE_LOG(LogTemp, Warning, "[Unit] {}: cannot add SkillHit notify: {}", GetName(), SkillError);
                }
            }
        }

        Asset::UAnimSequence* Sequence{LoadAnimation(mAttackAnimation)};

        if (Sequence == nullptr) {
            return;
        }

        Core::TArray<Asset::FAnimNotifyEvent> Notifies{Sequence->GetNotifies()};

        for (const Asset::FAnimNotifyEvent& Notify : Notifies) {
            if (Notify.mName == AttackHitNotify) {
                return;
            }
        }

        // 예: 길이 1.53초 애니, 비율 0.4 → 0.61초에 AttackHit. 에셋은 공유되므로 같은 애니를 쓰는 유닛 모두에 한 번만 들어갑니다.
        const float Ratio{std::clamp(mAttackHitRatio, 0.0f, 1.0f)};
        Notifies.push_back({AttackHitNotify, Sequence->GetPlayLength() * Ratio});

        Core::FString Error{};
        if (!Sequence->SetNotifies(std::move(Notifies), Error)) {
            UE_LOG(LogTemp, Warning, "[Unit] {}: cannot add AttackHit notify: {}", GetName(), Error);
        }
    }

    void TowerDefense::ATDUnit::PlayPreviewAttackHit() {
        if (mLashHandBones.empty()) PlayUnitSound(mAttackSound, Engine::ESoundKind::Combat);
        const FVector Forward{GetActorTransform().mRotation.ForwardVector()};

        // 던지는 유닛(포도)은 앞 4m 땅으로 발사체를 던집니다. 피해 0, 맞힐 편 없음(Neutral)이라 아무도 다치지 않습니다.
        if (!mProjectileMesh.empty()) {
            Engine::UWorld* World{GetWorld()};
            auto* Projectile{World != nullptr ? CoreUObject::Cast<TowerDefense::ATDLobProjectile>(World->SpawnActor(TowerDefense::ATDLobProjectile::StaticClass())) : nullptr};
            if (Projectile != nullptr) {
                TowerDefense::FDamageInfo Info{};
                Info.Amount = 0.0f;
                Info.Instigator = this;
                Projectile->SetActorLocation(GetActorLocation());
                Projectile->Launch(nullptr, GetFootLocation() + Forward * 4.0f, Info, 0.0f, TowerDefense::ETeam::Neutral);
            }
            return;
        }

        // 목표가 없는 헛스윙이라 내 앞 1.2m, 몸 높이에 공격 이펙트를 띄웁니다. 손 타이밍을 쓰지 않는 혀는 여기서 쏩니다.
        SpawnEffectAt(mAttackEffect, GetActorLocation() + Forward * 1.2f, 1.5f);
        if (mLashHandBones.empty()) BeginLash(GetActorLocation() + Forward * 2.5f);
    }

    void TowerDefense::ATDUnit::HandleAnimNotify(const Core::FString& Name) {
        if (Name == AttackHitNotify && mPreviewAttackPending) {
            mPreviewAttackPending = false;
            PlayPreviewAttackHit();
            return;
        }

        if (IsQuestionStunned() || mState != TowerDefense::EUnitState::Attack) {
            return;
        }

        if (Name == SkillHitNotify && mCastingSkill) {
            ApplySkill();
            return;
        }

        // 칼이 닿는 프레임에서만 피해를 넣습니다. 그 사이에 상태가 바뀌었으면(목표가 도망감) 헛스윙입니다.
        if (Name != AttackHitNotify || mCastingSkill) {
            return;
        }

        if (TowerDefense::UAttackComponent* Attack{mAttack.Get()}) {
            UE_LOG(LogTemp, Verbose, "[Unit] {}: AttackHit -> Fire", GetName());
            // 손 타이밍 혀(페페)는 소리를 혀가 나가는 순간(UpdateLashArm)에 냅니다.
            if (mLashHandBones.empty()) PlayUnitSound(mAttackSound, Engine::ESoundKind::Combat);

            // 캐릭터 공격 이펙트는 맞는 쪽 몸 가운데에 띄웁니다. 피해를 넣기 전에 띄워야 목표가 이번 공격에 죽어도 위치를 압니다.
            // 던지는 유닛(포도)은 날아간 발사체가 떨어진 자리에서 띄웁니다(ATDLobProjectile).
            if (const Engine::AActor* Target{mProjectileMesh.empty() ? GetValidTarget() : nullptr}) {
                SpawnEffectAt(mAttackEffect, Target->GetActorLocation() + FVector{0.0f, 0.0f, mAttackEffectHeight}, 1.5f);
                // 손 타이밍을 쓰는 혀(페페)는 이미 대기 중이니 목표 위치만 갱신하고, 쏘는 건 UpdateLashArm이 합니다.
                if (mLashArmed) mLashArmTarget = Target->GetActorLocation();
                else if (mLashHandBones.empty()) BeginLash(Target->GetActorLocation());
            }
            Attack->Fire();
        }
    }

    bool TowerDefense::ATDUnit::IsSkillReady() const {
        return !mSkillAnimation.empty() && mSkillCooldownRemaining <= 0.0f;
    }

    void TowerDefense::ATDUnit::ApplySkill() {
        Engine::AActor* Target{GetValidTarget()};
        const TowerDefense::UHealthComponent* TargetHealth{TowerDefense::Combat::FindHealth(Target)};

        // 시전 도중 목표가 죽었으면 헛방입니다(쿨다운은 이미 돌기 시작함).
        if (TargetHealth == nullptr || TargetHealth->IsDead()) {
            return;
        }

        TowerDefense::FDamageInfo Info{};
        Info.Amount = mSkillDamage;
        Info.Instigator = this;
        Info.HitLocation = Target->GetActorLocation();

        // 예: 반경 2.5m → 목표 주변에 모인 적 3마리가 모두 25씩 맞습니다.
        if (mSkillRadius > 0.0f) {
            TowerDefense::Combat::ApplyRadialDamage(this, Info.HitLocation, mSkillRadius, TargetHealth->GetTeam(), Info);
        } else {
            TowerDefense::Combat::ApplyDamage(Target, Info);
        }

        PlayUnitSound(mSkillImpactSound, Engine::ESoundKind::Combat);
        SpawnSkillEffect(Info.HitLocation);
        UE_LOG(LogTemp, Verbose, "[Unit] {}: SkillHit -> {:.0f} damage in {:.1f}m around {}", GetName(), mSkillDamage, mSkillRadius, Target->GetName());
    }

    void TowerDefense::ATDUnit::PlayUnitSound(const Core::FString& Path, Engine::ESoundKind Kind) const {
        if (Path.empty()) return;
        // 전장 HUD가 있으면 팀 사운드 뱅크(겹침·화면 밖 처리)로 보냅니다. 종류는 뱅크의 종류로 바꿉니다.
        if (Path.starts_with("Audio/") && GetWorld()) {
            if (auto* Hud{CoreUObject::Cast<ATDBattlefieldHUD>(GetWorld()->GetHUD())}) {
                const ETDSoundKind BankKind{Kind == Engine::ESoundKind::Voice ? ETDSoundKind::Voice
                    : Kind == Engine::ESoundKind::Reply ? ETDSoundKind::SelectionVoice
                    : Kind == Engine::ESoundKind::Alert || Kind == Engine::ESoundKind::Warning ? ETDSoundKind::Warning
                    : Kind == Engine::ESoundKind::Death ? ETDSoundKind::Death
                    : Kind == Engine::ESoundKind::UI ? ETDSoundKind::UI : ETDSoundKind::Combat};
                Hud->PlayUnitSound(Core::FilePath::FromUtf8(Path).wstring().c_str(), GetActorLocation(), BankKind, 0.f, 1.f, std::clamp(mSoundVolume, 0.f, 2.f));
                return;
            }
        }
        // HUD가 없는 맵(캐릭터 테스트 등): 전투·죽음은 화면에서 먼 곳일수록 작게(40m 넘으면 안 냄), 대답은 그대로 냅니다.
        Engine::FSoundPlayer::PlaySoundAtLocation(GetWorld(), Path, GetActorLocation(), mSoundVolume, Kind);
    }

    void TowerDefense::ATDUnit::UpdateMoveLoopSound(bool Walking) {
        // 걷기 시작: 반복 재생을 켜고 번호를 기억합니다. 걷기 끝(공격·멈춤·죽음): 그 번호로 끊습니다.
        // 같은 소리는 동시에 3개까지라서, 고양이 5마리가 걸어도 3마리 소리만 납니다.
        if (Walking && mMoveLoopSoundId == 0 && !mMoveLoopSound.empty()) {
            // 반복 소리는 시작할 때 거리로 한 번만 볼륨을 정합니다(걷는 동안은 바꾸지 않는 단순화).
            // 화면에서 너무 멀면(배율 0) 시작하지 않습니다. 걷기 반복은 동시에 하나뿐이라, 안 들리는 고양이가 자리를 차지하면 안 됩니다.
            const float Gain{Engine::FSoundPlayer::GetDistanceGain(GetWorld(), GetActorLocation())};
            mMoveLoopSoundId = Gain > 0.0f ? Engine::FSoundPlayer::PlayLoopingSound2D(GetWorld(), mMoveLoopSound, mSoundVolume * Gain) : 0;
        } else if (!Walking && mMoveLoopSoundId != 0) {
            Engine::FSoundPlayer::StopSound(mMoveLoopSoundId);
            mMoveLoopSoundId = 0;
        }
    }

    void TowerDefense::ATDUnit::SpawnSkillEffect(const FVector& TargetLocation) {
        Engine::UWorld* World{GetWorld()};

        if (mSkillEffect.empty() || World == nullptr) {
            return;
        }

        // 예: 목표가 (10, 4, 0)이면 (10, 4, 8)에 띄우고, 빔은 아래로 8m 뻗어 목표에 닿습니다.
        SpawnEffectAt(mSkillEffect, TargetLocation + FVector{0.0f, 0.0f, mSkillEffectHeight}, mSkillEffectDuration);
    }

    void TowerDefense::ATDUnit::SpawnEffectAt(const Core::FString& Path, const FVector& Location, float Duration) {
        Engine::UWorld* World{GetWorld()};

        if (Path.empty() || World == nullptr || mIsSpawnTemplate) {
            return;
        }

        // 언리얼 UGameplayStatics::SpawnEmitterAtLocation과 같은 일입니다. 템플릿을 정한 뒤 BeginPlay가 돌게 지연 스폰합니다.
        auto* Effect{CoreUObject::Cast<Engine::AParticleSystemActor>(World->SpawnActorDeferred(Engine::AParticleSystemActor::StaticClass()))};
        Engine::UParticleSystemComponent* Particles{Effect != nullptr ? Effect->GetParticleSystemComponent() : nullptr};

        if (Particles == nullptr) {
            return;
        }

        Effect->SetActorLocation(Location);
        Particles->SetTemplatePath(Path);
        Effect->FinishSpawning();

        // 정해 둔 시간이 지나면 Tick의 UpdateSkillEffects가 지웁니다.
        mSkillEffects.push_back({CoreUObject::MakeObjectRef<Engine::AActor>(Effect), Duration});
    }

    FVector TowerDefense::ATDUnit::GetFootLocation() const {
        const auto* Capsule{GetCapsuleComponent()};
        const float HalfHeight{Capsule != nullptr ? static_cast<float>(Capsule->GetScaledCapsuleHalfHeight().GetBase()) : 0.0f};

        return GetActorLocation() - FVector{0.0f, 0.0f, HalfHeight};
    }

    void TowerDefense::ATDUnit::UpdateSkillEffects(float DeltaTime, bool Clear) {
        // 언리얼은 bAutoDestroy면 시스템이 끝날 때 스스로 지웁니다. 우리는 단순하게 정해 둔 시간이 지나면 지웁니다.
        std::erase_if(mSkillEffects, [&](FSkillEffect& Item) {
            Item.Remaining -= DeltaTime;

            if (!Clear && Item.Remaining > 0.0f) {
                return false;
            }

            if (Engine::AActor* Actor{Item.Actor.Get()}; Actor != nullptr && !Actor->IsPendingDestroy()) {
                Actor->Destroy();
            }
            return true;
        });
    }

    void TowerDefense::ATDUnit::HandleDamaged(const TowerDefense::FDamageInfo& Info) {
        ApplyKnockback(Info);

        if (mRetaliateWhenAttacked && mState == TowerDefense::EUnitState::Idle) {
            Engine::AActor* Attacker{Info.Instigator.Get()};
            const auto* AttackerHealth{TowerDefense::Combat::FindHealth(Attacker)};
            const auto* Health{mHealth.Get()};
            if (Health != nullptr && !Health->IsDead() && AttackerHealth != nullptr && !AttackerHealth->IsDead() &&
                AttackerHealth->GetTeam() != TowerDefense::ETeam::Neutral && AttackerHealth->GetTeam() != Health->GetTeam()) {
                HandleCommand({TowerDefense::ECommandType::Attack, {}, Info.Instigator});
                if (mState == TowerDefense::EUnitState::Chase) {
                    return;
                }
            }
        }

        // 맞을 때마다(공격 중이어도) 몸 가운데에서 섬광·불꽃을 튀깁니다. 죽은 뒤 맞는 것은 무시합니다.
        if (mState != TowerDefense::EUnitState::Dead) {
            SpawnEffectAt(mHitEffect, GetActorLocation(), 0.5f);
        }

        // 공격 동작 중에는 끊지 않습니다. 맞을 때마다 공격이 끊기면 계속 맞는 쪽이 한 번도 못 때립니다.
        if (mState == TowerDefense::EUnitState::Dead || mOneShotPlaying || IsQuestionStunned()) {
            return;
        }

        PlayOneShot(mHitAnimation);
    }

    void TowerDefense::ATDUnit::HandleDeath(Engine::AActor* Killer) {
        mQuestionStunRemaining = 0;
        mKnockAirborne = false;
        if (mMovementProvider != nullptr) {
            mMovementProvider->Stop(*this);
        }

        mTarget = {};
        SetState(TowerDefense::EUnitState::Dead);
        PlayUnitSound(mDeathSound, Engine::ESoundKind::Death);
        SpawnEffectAt(mDeathEffect, GetFootLocation(), 1.5f);

        // M8: 죽는 순간 래그돌로 넘기고, 공격자 반대쪽으로 밉니다. 시뮬레이션하는 뼈는 물리 포즈가 애니 포즈를 덮으므로 죽음 애니는 보이지 않습니다.
        if (EnableRagdoll() && Killer != nullptr) {
            PushRagdoll(*Killer);
        }
    }

    void TowerDefense::ATDUnit::PushRagdoll(const Engine::AActor& Killer) {
        Engine::USkeletalMeshComponent* Mesh{GetMesh()};
        const PhysicsRuntime::UPhysicsAsset* PhysicsAsset{Mesh != nullptr ? Mesh->GetPhysicsAsset() : nullptr};

        if (PhysicsAsset == nullptr) {
            return;
        }

        // 1) 미는 방향 = 공격자 → 나 (수평). 언리얼 ShotDirection과 같습니다. 예: 공격자 (0,0), 나 (1.5,0) → (1,0,0).
        FVector Direction{GetActorLocation() - Killer.GetActorLocation()};
        Direction.z = 0.0f;

        if (Direction.LengthSquared() < 0.0001f) {
            return;
        }

        Direction = Direction / Direction.Length();

        // 2) 몸의 모든 바디에 같은 속도를 줍니다(무게 무시). 살짝 위로(0.3) 띄워야 바닥 마찰에 바로 붙지 않고 뒤로 넘어갑니다.
        //    예: 방향 (1,0,0), 속도 2 → (1.92, 0, 0.58)m/s. 30kg 몸통도 0.16kg 귀도 같은 속도라 몸이 한 덩어리로 쓰러집니다.
        FVector Velocity{Direction + FVector{0.0f, 0.0f, 0.3f}};
        Velocity = Velocity / Velocity.Length() * mDeathPushSpeed;
        Int32 Pushed{};

        for (const auto& BodySetup : PhysicsAsset->mSkeletalBodySetups) {
            if (BodySetup != nullptr && Mesh->AddImpulseToBody(BodySetup->GetBoneName(), Velocity, true)) {
                ++Pushed;
            }
        }

        UE_LOG(LogTemp, Verbose, "[Ragdoll] {}: push ({:.2f},{:.2f}) at {:.1f}m/s, {} bodies", GetName(), Direction.x, Direction.y, mDeathPushSpeed, Pushed);
    }

    FVector TowerDefense::ATDUnit::GetKnockbackDirection(const Engine::AActor& Target) const {
        FVector Direction{Target.GetActorLocation() - GetActorLocation()};
        Direction.z = 0.0f;
        if (Direction.LengthSquared() < 0.0001f) {
            Direction = GetActorTransform().mRotation.ForwardVector();
            Direction.z = 0.0f;
        }
        Direction = Direction.Normalized();

        // 휘두르는 무기는 바깥(손 쪽)에서 반대편으로 쓸고 지나갑니다. 맞은 적은 "나 → 적"에 "쓰는 쪽"을 더한 방향으로 날아갑니다.
        // 예: 적이 정면 (1,0), 손이 왼쪽 (0,1) → 쓰는 쪽 (0,-1) → (1,-0.8)을 정규화 = 앞오른쪽 39도.
        if (mWeaponSwing > 0.0f && mSwingOutward.LengthSquared() > 0.0001f) {
            Direction = (Direction - mSwingOutward * 0.8f).Normalized();
        }
        return Direction;
    }

    float TowerDefense::ATDUnit::GetMass() const {
        if (mMass > 0.0f) return mMass;
        // 약한 적(로고 3종·공룡)은 몸 캡슐이 큰 적과 같아 크기로는 구분이 안 됩니다. 종류로 보고 피카츄·치이카와만큼 가볍게 둡니다.
        if (CoreUObject::Cast<TowerDefense::ATDClaude>(const_cast<TowerDefense::ATDUnit*>(this)) != nullptr ||
            CoreUObject::Cast<TowerDefense::ATDGemini>(const_cast<TowerDefense::ATDUnit*>(this)) != nullptr ||
            CoreUObject::Cast<TowerDefense::ATDGPT>(const_cast<TowerDefense::ATDUnit*>(this)) != nullptr ||
            CoreUObject::Cast<TowerDefense::ATDChromeDino>(const_cast<TowerDefense::ATDUnit*>(this)) != nullptr) {
            return 6.5f;
        }
        // 단순화: 몸 크기를 반높이 하나로 봅니다. 세제곱(부피)으로는 작은 애와 큰 애 차이가 2.5배뿐이라, 6제곱으로 차이를 크게 벌립니다(반높이 1m = 70kg).
        // 예: 치이카와 0.66 → 6kg, 피카츄 0.68 → 7kg, 적 0.9 → 37kg, 사람 0.98 → 62kg, 히토리 1.06 → 99kg.
        const Engine::UCapsuleComponent* Capsule{GetCapsuleComponent()};
        const float HalfHeight{Capsule != nullptr ? Capsule->GetScaledCapsuleHalfHeight().GetBase() : 1.0f};
        const float Size3{HalfHeight * HalfHeight * HalfHeight};
        return std::max(70.0f * Size3 * Size3, 1.0f);
    }

    void TowerDefense::ATDUnit::ApplyKnockback(const TowerDefense::FDamageInfo& Info) {
        constexpr float MinLaunchSpeed{3.0f}; // 이보다 느리면 띄우지 않습니다. 예: 37kg 적이 피해 60 × 1.5를 맞으면 2.4m/s라 버팁니다.
        constexpr float MaxLaunchSpeed{8.0f}; // 예: 6.5kg 약한 적이 히토리(35 × 6)에 맞아도 8m/s, 약 15m까지만 날아갑니다.

        Engine::AActor* Attacker{Info.Instigator.Get()};
        const TowerDefense::UHealthComponent* Health{mHealth.Get()};
        if (Attacker == nullptr || Attacker == this || Health == nullptr || Health->IsDead() || mState == TowerDefense::EUnitState::Dead || mIsSpawnTemplate) {
            return;
        }

        // 충격량 = 피해 × 공격자 배율. 속도 = 충격량 ÷ 내 질량. 예: 피해 21 × 1.5 → 6kg 치이카와 5.4m/s(약 8m 날아감), 히토리 35 × 6 → 37kg 적 5.7m/s.
        // 유닛이 아닌 공격자(타워·발사체 주인 없음)는 배율 1입니다.
        const auto* AttackerUnit{CoreUObject::Cast<TowerDefense::ATDUnit>(Attacker)};
        const float PerDamage{AttackerUnit != nullptr ? AttackerUnit->mKnockbackPerDamage : 1.0f};
        const float Mass{GetMass()};
        float Speed{Info.Amount * PerDamage / Mass};
        if (Speed < MinLaunchSpeed) {
            return;
        }
        Speed = std::min(Speed, MaxLaunchSpeed);

        FVector Direction{};
        if (AttackerUnit != nullptr) {
            Direction = AttackerUnit->GetKnockbackDirection(*this);
        } else {
            Direction = GetActorLocation() - Attacker->GetActorLocation();
            Direction.z = 0.0f;
            Direction = Direction.LengthSquared() > 0.0001f ? Direction.Normalized() : FVector{1.0f, 0.0f, 0.0f};
        }

        // 위로 크게 띄웁니다. 예: 수평 5.4m/s → 위 3 + 4.3 = 7.3m/s → 1.5초 떠서 약 8m 날아갑니다.
        mKnockVelocity = Direction * Speed + FVector{0.0f, 0.0f, 3.0f + Speed * 0.8f};
        if (!mKnockAirborne) {
            const FVector StartLocation{GetActorLocation()};
            mKnockFloorZ = StartLocation.z;
            mKnockLastValid = StartLocation;

            // 건물 벽 바로 옆에서 뜬 경우 mKnockLastValid가 건물 안쪽 가장자리로 잡히지 않게 NavMesh 밖이면 가까운 안전 지점으로 보정합니다.
            const Engine::UWorld* World{GetWorld()};
            const auto* Navigation{World != nullptr ? World->GetSubsystem<Engine::UNavigationSystem>() : nullptr};
            const TowerDefense::ATDGameMode* GameMode{TowerDefense::ATDGameMode::Get(this)};
            const Engine::UCapsuleComponent* Capsule{GetCapsuleComponent()};
            const float HalfHeight{Capsule != nullptr ? Capsule->GetScaledCapsuleHalfHeight().GetBase() : 0.0f};
            const float UnitRadius{Capsule != nullptr ? Capsule->GetScaledCapsuleRadius().GetBase() : 0.35f};
            FVector NavGround{};
            if (!IsPointStrictlyOnNavMesh(Navigation, StartLocation - FVector{0.0f, 0.0f, HalfHeight}, NavGround) ||
                IsPointBlockedByBuilding(GameMode, StartLocation, UnitRadius)) {
                if (Navigation != nullptr && Navigation->ProjectPointToNavigation(StartLocation - FVector{0.0f, 0.0f, HalfHeight}, 2.0f, 3.0f, NavGround) &&
                    !IsPointBlockedByBuilding(GameMode, NavGround, UnitRadius)) {
                    mKnockLastValid = NavGround + FVector{0.0f, 0.0f, HalfHeight};
                }
            }

            mKnockBaseRotation = GetActorTransform().mRotation;
            mKnockSpinAngle = 0.0f;
        }
        // 날아가는 방향으로 앞구르기하도록, 위 × 방향 축으로 돌립니다.
        mKnockSpinAxis = FVector{0.0f, 0.0f, 1.0f}.Cross(Direction);
        mKnockAirborne = true;

        // 이동 컴포넌트가 몸을 NavMesh 높이로 다시 붙이지 않게 잠시 끕니다.
        if (Engine::UCharacterMovementComponent* Movement{GetCharacterMovement()}) {
            Movement->StopMovementImmediately();
            Movement->SetMovementMode(Engine::EMovementMode::None);
        }
        UE_LOG(LogTemp, Log, "[Knockback] {}: mass {:.0f}kg, hit {:.0f} x {:.1f} -> {:.1f}m/s dir ({:.2f},{:.2f})", GetName(), Mass, Info.Amount, PerDamage, Speed,
            Direction.x, Direction.y);
    }

    bool TowerDefense::ATDUnit::UpdateKnockback(float DeltaTime) {
        if (!mKnockAirborne) {
            return false;
        }

        const float GravityZ{GetWorld() != nullptr ? GetWorld()->GetGravityZ() : -9.8f};
        mKnockVelocity.z += GravityZ * DeltaTime;

        const FVector Current{GetActorLocation()};
        FVector StepDelta{mKnockVelocity * DeltaTime};
        FVector Next{Current + StepDelta};

        const Engine::UWorld* World{GetWorld()};
        const auto* Navigation{World != nullptr ? World->GetSubsystem<Engine::UNavigationSystem>() : nullptr};
        const TowerDefense::ATDGameMode* GameMode{TowerDefense::ATDGameMode::Get(this)};
        const Engine::UCapsuleComponent* Capsule{GetCapsuleComponent()};
        const float HalfHeight{Capsule != nullptr ? Capsule->GetScaledCapsuleHalfHeight().GetBase() : 0.0f};
        const float UnitRadius{Capsule != nullptr ? Capsule->GetScaledCapsuleRadius().GetBase() : 0.35f};

        // 1) 물리 스윕으로 건물(ATDBase/ATDTower)·절벽 박스·바위·벽과 충돌 처리합니다(다른 유닛·지형 제외).
        FVector HorizontalDelta{StepDelta.x, StepDelta.y, 0.0f};
        if (HorizontalDelta.LengthSquared() > 1.0e-8f) {
            PhysicsRuntime::FBodySweepHit Hit{};
            // 지면 미세 단차에 걸리지 않도록 0.15m 위에서 수평 스윕합니다.
            if (SweepUnitObstacles(*this, Capsule, HorizontalDelta, FVector{0.0f, 0.0f, 0.15f}, Hit)) {
                const float HorizontalLen{HorizontalDelta.Length()};
                const float SafeDist{Hit.mStartPenetrating ? 0.0f : std::max(0.0f, Hit.mDistance.GetBase() - 0.03f)};
                const FVector SafeStep{HorizontalDelta * (SafeDist / HorizontalLen)};
                Next.x = Current.x + SafeStep.x;
                Next.y = Current.y + SafeStep.y;

                FVector WallNormal{Hit.mImpactNormal.x, Hit.mImpactNormal.y, 0.0f};
                if (WallNormal.LengthSquared() > 0.0001f) {
                    WallNormal = WallNormal.Normalized();
                    const float IntoWall{mKnockVelocity.x * WallNormal.x + mKnockVelocity.y * WallNormal.y};
                    if (IntoWall < 0.0f) {
                        mKnockVelocity.x -= IntoWall * WallNormal.x;
                        mKnockVelocity.y -= IntoWall * WallNormal.y;
                    }
                    mKnockVelocity.x *= 0.5f;
                    mKnockVelocity.y *= 0.5f;
                } else {
                    mKnockVelocity.x = 0.0f;
                    mKnockVelocity.y = 0.0f;
                }
            }
        }

        // 2) 건물 풋프린트와 엄격한 NavMesh 내부(수평 오차 <= 0.15m) 확인:
        //    뚫고 들어갈 수 있는 빈 공간이나 NavMesh 구멍(건물·절벽) 안이라면 수평 이동을 막고, 안전할 때만 mKnockLastValid를 갱신합니다.
        FVector NavGround{};
        const bool CandidateSafe{
            !IsPointBlockedByBuilding(GameMode, Next, UnitRadius) &&
            IsPointStrictlyOnNavMesh(Navigation, FVector{Next.x, Next.y, mKnockFloorZ - HalfHeight}, NavGround)
        };

        if (CandidateSafe) {
            mKnockLastValid = FVector{Next.x, Next.y, mKnockFloorZ};
        } else {
            Next.x = Current.x;
            Next.y = Current.y;
            mKnockVelocity.x = 0.0f;
            mKnockVelocity.y = 0.0f;
        }

        // 뜬 높이로 다시 내려오면 착지합니다(단순화: 땅 높이는 뜬 자리 높이로 봅니다).
        if (mKnockVelocity.z < 0.0f && Next.z <= mKnockFloorZ) {
            Next.z = mKnockFloorZ;
            mKnockAirborne = false;
        }

        // 공중에서는 초당 1.5바퀴 구릅니다. 착지하면 원래 회전으로 돌아옵니다.
        FTransform Transform{GetActorTransform()};
        Transform.mLocation = Next;
        if (mKnockAirborne) {
            mKnockSpinAngle += 3.0f * 3.14159265f * DeltaTime;
            Transform.mRotation = mKnockSpinAxis.LengthSquared() > 0.0001f ? FQuat{mKnockSpinAxis.Normalized(), mKnockSpinAngle} * mKnockBaseRotation : mKnockBaseRotation;
            SetActorTransform(Transform);
            return true;
        }
        Transform.mRotation = mKnockBaseRotation;
        SetActorTransform(Transform);

        // 착지 위치가 건물 밖이고 NavMesh 위라면 그 높이에 맞춰 내려놓고, 아니면 가까운 안전 NavMesh 또는 mKnockLastValid로 되돌립니다.
        if (Navigation != nullptr && Capsule != nullptr) {
            const FVector LandingFloor{Next.x, Next.y, Next.z - HalfHeight};
            FVector Ground{};
            if (!IsPointBlockedByBuilding(GameMode, Next, UnitRadius) && IsPointStrictlyOnNavMesh(Navigation, LandingFloor, Ground)) {
                SetActorLocation(Ground + FVector{0.0f, 0.0f, HalfHeight});
            } else if (Navigation->ProjectPointToNavigation(LandingFloor, 2.5f, 3.0f, Ground) &&
                       !IsPointBlockedByBuilding(GameMode, Ground, UnitRadius + 0.05f)) {
                SetActorLocation(Ground + FVector{0.0f, 0.0f, HalfHeight});
            } else {
                UE_LOG(LogTemp, Log, "[Knockback] {}: blocked at landing, back to last valid spot", GetName());
                SetActorLocation(mKnockLastValid);
            }
        } else if (IsPointBlockedByBuilding(GameMode, Next, UnitRadius)) {
            SetActorLocation(mKnockLastValid);
        }

        if (Engine::UCharacterMovementComponent* Movement{GetCharacterMovement()}) {
            Movement->SetMovementMode(Engine::EMovementMode::NavWalking);
        }
        if (mMovementProvider && (mState == EUnitState::Move || mState == EUnitState::Chase)) {
            mMovementProvider->RequestMove(*this, mState == EUnitState::Move ? mMoveGoal : mChaseGoal);
        }
        return false;
    }

    bool TowerDefense::ATDUnit::EnableRagdoll() {
        Engine::USkeletalMeshComponent* Mesh{GetMesh()};

        if (Mesh == nullptr) {
            return false;
        }

        // 1) 캡슐은 서 있을 때 몸 대신 부딪히는 기둥입니다. 남겨 두면 쓰러지는 뼈 바디가 기둥에 걸리고, 다른 유닛도 빈 자리에 막힙니다.
        if (Engine::UCapsuleComponent* Capsule{GetCapsuleComponent()}) {
            Capsule->SetCollisionEnabled(PhysicsRuntime::ECollisionEnabled::NoCollision);
        }

        // 2) 이동 컴포넌트가 캡슐을 계속 바닥에 붙이거나 밀지 않게 멈추고 끕니다.
        if (Engine::UCharacterMovementComponent* Movement{GetCharacterMovement()}) {
            Movement->StopMovementImmediately();
            Movement->SetMovementMode(Engine::EMovementMode::None);
        }

        // 래그돌을 끈 유닛은 캡슐·이동만 끄고 여기서 멈춥니다. Dead 상태가 죽음 애니메이션을 재생합니다.
        if (!mUseRagdoll) {
            UE_LOG(LogTemp, Verbose, "[Ragdoll] {}: off, death animation only", GetName());
            return false;
        }

        // 3) 서 있을 때 메시는 NoCollision입니다(부딪힘은 캡슐 몫). 뼈 바디는 만들 때 이 설정을 복사하므로 그대로면 바닥을 뚫고 떨어집니다.
        //    언리얼도 래그돌을 켤 때 메시 충돌을 "Ragdoll" 프로필(QueryAndPhysics)로 바꿉니다. 우리 엔진엔 그 프로필이 없어 BlockAll을 쓰고,
        //    바디가 새 설정을 복사하도록 물리 상태를 다시 만듭니다. 예: 골반 z가 0.5 → -37m로 떨어지던 것이 바닥(0)에서 멈춥니다.
        Mesh->SetCollisionPreset(PhysicsRuntime::ECollisionPreset::BlockAll);

        // 가벼운 바디(꼬리·귀)가 펄럭이지 않게 회전 감쇠를 줍니다. 바디는 다시 만들 때 이 값을 복사합니다.
        // 같은 메시를 쓰는 유닛은 생성된 물리 에셋을 함께 쓰므로 같은 값이 들어갑니다. 예: 피카츄 꼬리 뼈 6/s.
        if (mRagdollAngularDamping > 0.0f) {
            if (PhysicsRuntime::UPhysicsAsset* Shared{const_cast<PhysicsRuntime::UPhysicsAsset*>(Mesh->GetPhysicsAsset())}) {
                for (const auto& Body : Shared->mSkeletalBodySetups) {
                    if (Body == nullptr) continue;
                    const Core::FString& Bone{Body->GetBoneName()};
                    bool Match{mRagdollDampBones.empty()};
                    for (size_t Start{}; !Match && Start <= mRagdollDampBones.size();) {
                        const size_t Comma{std::min(mRagdollDampBones.find(',', Start), mRagdollDampBones.size())};
                        const Core::FString Key{mRagdollDampBones.substr(Start, Comma - Start)};
                        Match = !Key.empty() && Bone.find(Key) != Core::FString::npos;
                        Start = Comma + 1;
                    }
                    if (Match) Body->SetAngularDamping(Core::FFrequency::FromBase(mRagdollAngularDamping));
                }
            }
        }
        Mesh->RecreatePhysicsState();

        // 4) 뼈별 바디를 키네마틱(애니를 따라감) → 시뮬레이션(중력·충돌을 따름)으로 바꿉니다. 바꾸는 순간 지금 애니 포즈에서 시작합니다.
        Mesh->SetAllBodiesSimulatePhysics(true);
        const auto* Asset = Mesh->GetPhysicsAsset();
        const bool Simulating = Asset && std::any_of(Asset->mSkeletalBodySetups.begin(), Asset->mSkeletalBodySetups.end(),
            [Mesh](const auto& Body) { return Body && Mesh->IsBodySimulatingPhysics(Body->GetBoneName()); });
        if (Simulating) {
            // 물리 바디가 없는 손가락과 장비도 사망 순간의 로컬 포즈를 유지한다.
            if (auto* Animation = CoreUObject::Cast<Engine::UAnimSingleNodeInstance>(Mesh->GetAnimInstance())) {
                Animation->Stop();
            }
            mOneShotPlaying = false;
        }
        UE_LOG(LogTemp, Verbose, "[Ragdoll] {}: {}", GetName(), Simulating ? "on" : "no physics bodies, death animation only");
        return Simulating;
    }

    void TowerDefense::ATDUnit::FaceTarget(const Engine::AActor& Target) {
        FVector Direction{Target.GetActorLocation() - GetActorLocation()};
        Direction.z = 0.0f;

        if (Direction.LengthSquared() < 0.0001f) {
            return;
        }

        // 수평 방향의 Yaw만 씁니다. 예: 목표가 +Y쪽이면 Yaw 90도.
        FTransform Transform{GetActorTransform()};
        Transform.mRotation = FQuat{FRotator{0.0f, Direction.Rotation().yaw, 0.0f}};
        SetActorTransform(Transform);
    }

    void TowerDefense::ATDUnit::ApplyMeshYawOffset() {
        Engine::USkeletalMeshComponent* Mesh{GetMesh()};

        if (Mesh == nullptr) {
            return;
        }

        // 예: 캡슐 Yaw −175.6°, 보정 90° → 메시 Yaw −85.6°. 이후 캡슐이 돌면 자식인 메시도 이 차이를 유지한 채 따라 돕니다.
        FTransform Transform{Mesh->GetTransform()};
        Transform.mRotation = FQuat{FRotator{0.0f, GetActorTransform().mRotation.Rotator().yaw + mMeshYawOffset, 0.0f}};
        Mesh->SetTransform(Transform);
    }

    void TowerDefense::ATDUnit::CreateStateText() {
        auto Text{CoreUObject::NewObject<Engine::UBillboardTextComponent>()};
        Text->SetName("StateText");

        // 디버그 표시라 기본은 숨깁니다. H 키(BattlefieldOrders.lua)로 켜고 끕니다.
        Text->SetHiddenInGame(!mDebugShowState);

        // 글자는 충돌이 필요 없습니다. 기본값(충돌 있음)이면 유닛 이동이 글자에 막힐 수 있습니다.
        Text->SetCollisionEnabled(PhysicsRuntime::ECollisionEnabled::NoCollision);

        // 벽 뒤에 있어도 보이게 깊이 비교를 끕니다.
        Text->SetDepthTest(false);
        Text->SetTextSize(1.0f);

        // 컴포넌트 위치는 월드 좌표입니다. 액터 위치(캡슐 중심)에서 캡슐 반 높이 + 여유만큼 위에 둡니다.
        // 부모를 지정하지 않으면 루트(캡슐)가 움직일 때 같이 따라갑니다.
        const Engine::UCapsuleComponent* Capsule{GetCapsuleComponent()};
        const float HalfHeight{Capsule != nullptr ? Capsule->GetScaledCapsuleHalfHeight().GetBase() : 0.0f};
        const FVector Location{GetActorLocation() + FVector{0.0f, 0.0f, HalfHeight + StateTextGap}};
        Text->SetTransform(FTransform{Location, FQuat{}, FVector{1.0f, 1.0f, 1.0f}});

        Engine::UBillboardTextComponent* Added{Text.get()};

        if (AddComponent(std::move(Text))) {
            mStateText = Added;
            UpdateStateText();
        }
    }

    void TowerDefense::ATDUnit::UpdateStateText() {
        Engine::UBillboardTextComponent* Text{mStateText.Get()};

        if (Text == nullptr) {
            return;
        }

        Text->SetText(GetStateName(mState));
        Text->SetTextColor(GetStateColor(mState));
    }

    void TowerDefense::ATDUnit::UpdateChase(float DeltaTime) {
        Engine::AActor* Target{GetValidTarget()};

        if (Target == nullptr || mMovementProvider == nullptr) {
            if (mMovementProvider != nullptr) {
                mMovementProvider->Stop(*this);
            }

            ResumeAttackMoveOrIdle();
            return;
        }

        // AttackMove 중이면 너무 멀리 도망간 목표는 포기하고 원래 목적지로 다시 걷습니다. 직접 내린 Attack 명령은 끝까지 쫓습니다.
        if (mAttackMoving && GetDistanceTo(*Target) > ChaseGiveUpRadius) {
            UE_LOG(LogTemp, Verbose, "[Unit] {}: target {} is over {:.0f}m away, give up and resume march", GetName(), Target->GetName(), ChaseGiveUpRadius);
            mMovementProvider->Stop(*this);
            ResumeAttackMoveOrIdle();
            return;
        }

        // 사거리 안에 들어오면 이동을 멈추고 공격 상태로 바꿉니다. 이동 기능의 "도착"을 기다리지 않습니다.
        if (GetDistanceTo(*Target) <= GetAttackRange()) {
            mMovementProvider->Stop(*this);
            SetState(TowerDefense::EUnitState::Attack);
            return;
        }

        const Engine::EPathFollowingStatus Status{mMovementProvider->Advance(*this, DeltaTime)};

        if (mAttackMoving && (Status == Engine::EPathFollowingStatus::Blocked || Status == Engine::EPathFollowingStatus::PartialArrival)) {
            mAcquireTimer = std::max(AcquireInterval, mMarchRetryInterval);
            ResumeAttackMoveOrIdle();
            return;
        }

        // 경로는 요청한 순간의 "점"(목표 가장자리)으로 가는 길입니다. 지금 다시 구한 가장자리 점이 그 점에서 멀어졌거나 길이 끝났으면 다시 요청합니다.
        FVector Moved{GetFeetPoint(*Target, *this) - mChaseGoal};
        Moved.z = 0.0f;

        if (Moved.Length() > RepathDistance || Status != Engine::EPathFollowingStatus::Moving) {
            mChaseGoal = GetFeetPoint(*Target, *this);

            if (!mMovementProvider->RequestMove(*this, mChaseGoal)) {
                if (mAttackMoving) mAcquireTimer = std::max(AcquireInterval, mMarchRetryInterval);
                ResumeAttackMoveOrIdle();
            }
        }
    }

    void TowerDefense::ATDUnit::UpdateAttack(float DeltaTime) {
        (void)DeltaTime;
        Engine::AActor* Target{GetValidTarget()};

        if (Target == nullptr) {
            // 목표를 잃어도 진행 중인 공격·시전을 끝내고 다음 목표를 찾습니다.
            if (mOneShotPlaying) {
                return;
            }

            mTarget = {};

            if (!TryAcquireTarget()) {
                ResumeAttackMoveOrIdle();
            }
            return;
        }

        // 목표가 사거리에서 확실히 벗어나면 다시 쫓아갑니다. 휘두르거나 시전하는 중이면 동작을 끝까지 하고 쫓습니다.
        if (!mOneShotPlaying && GetDistanceTo(*Target) > GetAttackRange() + LeaveRangeMargin) {
            mChaseGoal = GetFeetPoint(*Target, *this);

            if (mMovementProvider != nullptr && mMovementProvider->RequestMove(*this, mChaseGoal)) {
                SetState(TowerDefense::EUnitState::Chase);
            } else {
                ResumeAttackMoveOrIdle();
            }
            return;
        }

        FaceTarget(*Target);

        // 휘두르는 중이 아니고 쿨다운이 끝났으면 한 번 공격합니다. 피해는 애니의 AttackHit 순간에 Fire로 들어갑니다.
        TowerDefense::UAttackComponent* Attack{mAttack.Get()};

        // 스킬이 준비됐으면 기본 공격보다 먼저 씁니다(자동 시전). 피해는 스킬 애니의 SkillHit 순간에 들어갑니다.
        if (!mOneShotPlaying && IsSkillReady()) {
            mSkillCooldownRemaining = mSkillCooldown;
            mCastingSkill = true;
            UE_LOG(LogTemp, Verbose, "[Unit] {}: cast skill at {}", GetName(), Target->GetName());
            PlayUnitSound(mSkillCastSound, Engine::ESoundKind::Combat);
            PlayOneShot(mSkillAnimation);
            return;
        }

        if (Attack != nullptr && !mOneShotPlaying && Attack->CanAttack()) {
            Attack->BeginAttack(Target);
            PlayAttackMotion(*Attack);
        }
    }

    void ATDUnit::PlayAttackMotion(UAttackComponent&) {
        if (mAttackAnimation.empty()) {
            // 스태틱 메시 유닛도 같은 타격 이벤트로 피해와 이펙트를 재생합니다.
            Engine::UWorld::FDispatchScope Scope{GetWorld()};
            GetOnAnimNotify().Broadcast(AttackHitNotify);
            return;
        }
        PlayOneShot(mAttackAnimation);
        SkipAttackStart();
        BeginCharge();
        if (mOneShotPlaying && (mInCoachAura || mMinimumAttackClipRate > 0.f)) UpdateAttackClipRate();
        BeginAttackFlourish();
        BeginTridentStab();
        if (const Engine::AActor* Target{GetValidTarget()}) ArmLash(Target->GetActorLocation());
    }

    void ATDUnit::BeginAttackFlourish() {
        // 발광은 내 몸 가운데(발에서 0.6m 위)에, 떨기는 공격 동작이 끝날 때까지(없으면 0.8초).
        SpawnEffectAt(mAttackSelfEffect, GetFootLocation() + FVector{0.0f, 0.0f, 0.6f}, 1.0f);
        if (mAttackShake > 0.0f) {
            const Asset::UAnimSequence* Clip{mAttackAnimation.empty() ? nullptr : LoadAnimation(mAttackAnimation)};
            mShakeRemaining = Clip ? std::max(static_cast<float>(Clip->GetPlayLength()) - mAttackStartTime, 0.1f) : 0.8f;
        }
    }

    void ATDUnit::BeginLash(const FVector& Target) {
        Engine::UWorld* World{GetWorld()};
        if (mLashMaterial.empty() || World == nullptr || mIsSpawnTemplate) {
            return;
        }
        if (auto* Old{mLash.Get()}; Old && !Old->IsPendingDestroy()) {
            Old->Destroy();
        }

        auto* Lash{CoreUObject::Cast<Engine::AStaticMeshActor>(World->SpawnActor(Engine::AStaticMeshActor::StaticClass()))};
        if (Lash == nullptr) {
            return;
        }
        auto* Mesh{Lash->GetStaticMeshComponent()};
        Mesh->SetCollisionEnabled(false);
        Mesh->SetRaycastEnabled(false);
        Mesh->SetCastShadow(false);
        Mesh->SetMeshPath("");
        Mesh->SetPrimitiveType(Engine::EPrimitiveType::Cube);
        Mesh->SetMaterialPath(mLashMaterial);
        mLash = CoreUObject::MakeObjectRef<Engine::AActor>(Lash);
        mLashTarget = Target;
        mLashElapsed = 0.0f;
        UpdateLash(0.0f);
    }

    void ATDUnit::UpdateLash(float DeltaTime) {
        Engine::AActor* Lash{mLash.Get()};
        if (Lash == nullptr || Lash->IsPendingDestroy()) {
            return;
        }

        mLashElapsed += DeltaTime;
        const float P{mLashTime > 0.0f ? mLashElapsed / mLashTime : 1.0f};
        if (P >= 1.0f || mState == EUnitState::Dead) {
            Lash->Destroy();
            mLash = {};
            return;
        }

        // 뻗은 비율: 0~40% 늘어남 → 40~60% 끝까지 → 60~100% 줄어듦. 예: 목표 2.5m, P 0.2 → 1.25m.
        const float Reach{P < 0.4f ? P / 0.4f : P < 0.6f ? 1.0f : (1.0f - P) / 0.4f};
        // 입은 매 프레임 머리뼈를 따라갑니다. 고개를 숙이거나 몸이 앞으로 나가도 혀 뿌리가 입에 붙어 있습니다.
        const FVector Mouth{GetLashMouth()};

        // 목표가 살아 있으면 지금 위치로 갱신합니다(쏠 때 저장한 위치는 그새 움직였거나 다른 적일 수 있음).
        // 목표가 없으면(미리보기 헛스윙, 목표가 막 죽음) 지금 입 앞 2.5m를 겨눕니다. 저장한 점을 쓰면 걷던 중에 쏜 혀가
        // 공격 시작 때 서 있던 자리 기준이라 옆이나 뒤로 날아갑니다.
        const FVector Forward{GetActorTransform().mRotation.ForwardVector()};
        if (const Engine::AActor* Target{GetValidTarget()}) mLashTarget = Target->GetActorLocation();
        else mLashTarget = Mouth + Forward * 2.5f;

        // 목표 점이 입보다 뒤에 있으면(가까이 붙은 적의 몸 중심을 머리가 지나침) 혀가 뒤통수로 나갑니다.
        // 앞방향 성분이 0.3m보다 작으면 0.3m 앞으로 밀어 냅니다. 예: 앞 −0.2m → 0.3m.
        FVector ToTarget{mLashTarget - Mouth};
        if (const float Along{ToTarget.Dot(Forward)}; Along < 0.3f) ToTarget = ToTarget + Forward * (0.3f - Along);
        const float Length{std::max(ToTarget.Length() * Reach, 0.01f)};
        const FVector Direction{ToTarget.Normalized()};

        // 정육면체(1m)는 가운데가 기준이라, 길이 L이면 입에서 L/2 앞에 두고 X로 L배 늘립니다.
        Lash->SetActorTransform({Mouth + Direction * (Length * 0.5f), Direction.Rotation().Quaternion(), {Length, mLashWidth, mLashWidth}});
    }

    namespace {
        // 두 갈래 창 조각: 손잡이 기준 (창끝 방향, 옆, 위) 가운데와 크기(m). 창을 앞으로 눕혀 들고, 갈래 두 개는 위아래로 벌어져
        // 앞쪽에서 안으로 살짝 휩니다(계단식). 예: 자루 −0.40 ~ 0.60, 갈래 끝 x 1.02.
        struct FTridentPiece { FVector Center; FVector Size; bool Accent{false}; };
        const FTridentPiece TridentPieces[]{
            {{0.10f, 0, 0}, {1.00f, 0.04f, 0.04f}},      // 자루
            {{-0.42f, 0, 0}, {0.05f, 0.06f, 0.06f}},     // 자루 끝 마개
            {{0.60f, 0, 0}, {0.05f, 0.05f, 0.30f}},      // 갈래가 갈라지는 받침(세로)
            {{0.68f, 0, 0.14f}, {0.12f, 0.045f, 0.045f}}, {{0.79f, 0, 0.16f}, {0.12f, 0.045f, 0.045f}},   // 위 갈래
            {{0.90f, 0, 0.15f}, {0.11f, 0.045f, 0.045f}}, {{0.99f, 0, 0.12f}, {0.08f, 0.04f, 0.04f}},
            {{1.03f, 0, 0.08f}, {0.04f, 0.035f, 0.06f}},
            {{0.68f, 0, -0.14f}, {0.12f, 0.045f, 0.045f}}, {{0.79f, 0, -0.16f}, {0.12f, 0.045f, 0.045f}}, // 아래 갈래
            {{0.90f, 0, -0.15f}, {0.11f, 0.045f, 0.045f}}, {{0.99f, 0, -0.12f}, {0.08f, 0.04f, 0.04f}},
            {{1.03f, 0, -0.08f}, {0.04f, 0.035f, 0.06f}},
            {{0.72f, 0, 0.11f}, {0.03f, 0.03f, 0.04f}}, {{0.82f, 0, 0.12f}, {0.03f, 0.03f, 0.04f}}, {{0.92f, 0, 0.11f}, {0.03f, 0.03f, 0.04f}},    // 위 갈래 안쪽 톱니
            {{0.72f, 0, -0.11f}, {0.03f, 0.03f, 0.04f}}, {{0.82f, 0, -0.12f}, {0.03f, 0.03f, 0.04f}}, {{0.92f, 0, -0.11f}, {0.03f, 0.03f, 0.04f}}, // 아래 갈래 안쪽 톱니
        };

        // 일렉 기타 조각: 손잡이 기준 (몸통 방향, 폭, 두께). 손에는 헤드를 쥐고 몸통이 멀리 갑니다(곤봉처럼).
        // 머리 → 목 → 몸통(뿔 두 개, 아래 둥근 곳) → 금속 부품. 예: 헤드 −0.06 ~ 0.10, 몸통 0.58 ~ 1.13. 크기 배율 1이면 전체 약 1.2m.
        const FTridentPiece GuitarPieces[]{
            {{-0.02f, 0, 0}, {0.16f, 0.07f, 0.025f}},          // 머리(헤드)
            {{-0.02f, 0.045f, 0.0f}, {0.12f, 0.02f, 0.035f}, true}, // 줄감개 줄
            {{0.35f, 0, 0}, {0.60f, 0.05f, 0.03f}},            // 목
            {{0.71f, 0, 0}, {0.16f, 0.26f, 0.07f}},            // 몸통 위쪽
            {{0.92f, 0, 0}, {0.30f, 0.36f, 0.07f}},            // 몸통 가운데
            {{1.10f, 0, 0}, {0.07f, 0.28f, 0.07f}},            // 몸통 아래 둥근 끝
            {{0.61f, 0.12f, 0}, {0.16f, 0.07f, 0.07f}},        // 위 뿔
            {{0.65f, -0.12f, 0}, {0.09f, 0.07f, 0.07f}},       // 아래 뿔
            {{0.76f, 0, 0.04f}, {0.03f, 0.09f, 0.012f}, true}, // 픽업 1
            {{0.86f, 0, 0.04f}, {0.03f, 0.09f, 0.012f}, true}, // 픽업 2
            {{0.99f, 0, 0.04f}, {0.05f, 0.13f, 0.015f}, true}, // 브리지
            {{1.03f, -0.13f, 0.04f}, {0.03f, 0.03f, 0.02f}, true}, // 노브
            {{0.53f, 0, 0.02f}, {0.95f, 0.012f, 0.006f}, true}, // 줄
        };
    }

    TowerDefense::UTDUnitLateTickComponent::UTDUnitLateTickComponent() {
        SetTickGroup(Engine::ETickingGroup::PostUpdateWork);
    }

    void TowerDefense::UTDUnitLateTickComponent::Tick(float DeltaTime) {
        Engine::UActorComponent::Tick(DeltaTime);
        if (auto* Unit{CoreUObject::Cast<TowerDefense::ATDUnit>(GetOwner())}) {
            Unit->LateTick(DeltaTime);
        }
    }

    void ATDUnit::BeginCharge() {
        if (mChargeDistance <= 0.0f || mChargeTime <= 0.0f) {
            return;
        }
        // 목표가 있으면 목표를 지나 1.5m 뒤까지(최대 mChargeDistance), 없으면(미리보기) 앞으로 mChargeDistance.
        FVector Direction{GetActorTransform().mRotation.ForwardVector()};
        float Distance{mChargeDistance};
        if (const Engine::AActor* Target{GetValidTarget()}) {
            FVector ToTarget{Target->GetActorLocation() - GetActorLocation()};
            ToTarget.z = 0.0f;
            if (ToTarget.LengthSquared() > 0.0001f) {
                Direction = ToTarget.Normalized();
                Distance = std::min(mChargeDistance, ToTarget.Length() + 1.5f);
            }
        }
        Direction.z = 0.0f;
        mChargeVelocity = Direction.Normalized() * (Distance / mChargeTime);
        mChargeRemaining = mChargeTime;
    }

    void ATDUnit::SkipAttackStart() {
        Engine::USkeletalMeshComponent* Mesh{GetMesh()};
        if (mAttackStartTime <= 0.0f || !mOneShotPlaying || Mesh == nullptr) {
            return;
        }
        if (auto* Player{CoreUObject::Cast<Engine::UAnimSingleNodeInstance>(Mesh->GetAnimInstance())}) {
            Player->SetPosition(mAttackStartTime);
        }
    }

    void ATDUnit::LateTick(float DeltaTime) {
        UpdateLash(DeltaTime);
        UpdateTrident(DeltaTime);
        UpdateMount();
    }

    namespace {
        // 뼈에 절반 넘게 붙은 정점 중 지금 자세에서 가장 높은 점의 월드 높이. 못 구하면 Fallback.
        // 정점(바인드 자세) → 역바인드로 뼈 기준 → 지금 뼈 월드로. 예: 말 등 정점 300개 중 최고 1.62m.
        float GetBoneTopZ(Engine::USkeletalMeshComponent* Mesh, const Core::FString& BoneName, float Fallback) {
            const Int32 BoneIndex{static_cast<Int32>(Mesh->GetBoneIndex(BoneName))};
            const Asset::USkeletalMesh* MeshAsset{Mesh->GetSkeletalMesh()};
            const Asset::USkeleton* Skeleton{Mesh->GetSkeleton()};
            FTransform Bone{};
            if (MeshAsset == nullptr || Skeleton == nullptr || BoneIndex < 0 || BoneIndex >= static_cast<Int32>(Skeleton->GetInverseBindPoses().size())
                || !Mesh->GetBoneWorldTransform(BoneIndex, Bone)) {
                return Fallback;
            }
            const FMatrix BoneWorld{Bone.ToMatrix()};
            const FMatrix& InverseBind{Skeleton->GetInverseBindPoses()[BoneIndex]};
            const auto& Positions{MeshAsset->GetMeshData().GetPositions()};
            const auto& Weights{MeshAsset->GetSkinWeights()};
            float Top{Fallback};
            for (size_t Vertex{}; Vertex < Positions.size() && Vertex < Weights.size(); ++Vertex) {
                for (size_t Slot{}; Slot < Asset::FMeshImportSkinWeight::MaxInfluences; ++Slot) {
                    if (static_cast<Int32>(Weights[Vertex].GetBoneIndices()[Slot]) == BoneIndex && Weights[Vertex].GetWeights()[Slot] > 0.5f) {
                        FTransform World{};
                        if ((FTransform{InverseBind.TransformPosition(Positions[Vertex]), FQuat{}, FVector{1.0f, 1.0f, 1.0f}}.ToMatrix() * BoneWorld).TryGetTransform(World)) {
                            Top = std::max(Top, World.mLocation.z);
                        }
                    }
                }
            }
            return Top;
        }

        // 뼈에 절반 넘게 붙은 정점 중 뼈 시작점(어깨)에서 가장 먼 10%의 평균 = 팔 끝(손)의 지금 월드 위치. 못 구하면 false.
        // 예: 히토리 Arm_R 시작점은 어깨(목 높이)라, 거기에 쥐여 주면 기타가 목에 매달려 보였습니다.
        bool GetBoneTip(Engine::USkeletalMeshComponent* Mesh, const Core::FString& BoneName, FVector& OutTip) {
            const Int32 BoneIndex{static_cast<Int32>(Mesh->GetBoneIndex(BoneName))};
            const Asset::USkeletalMesh* MeshAsset{Mesh->GetSkeletalMesh()};
            const Asset::USkeleton* Skeleton{Mesh->GetSkeleton()};
            FTransform Bone{};
            if (MeshAsset == nullptr || Skeleton == nullptr || BoneIndex < 0 || BoneIndex >= static_cast<Int32>(Skeleton->GetInverseBindPoses().size())
                || !Mesh->GetBoneWorldTransform(BoneIndex, Bone)) {
                return false;
            }
            const FMatrix BoneWorld{Bone.ToMatrix()};
            const FMatrix& InverseBind{Skeleton->GetInverseBindPoses()[BoneIndex]};
            const auto& Positions{MeshAsset->GetMeshData().GetPositions()};
            const auto& Weights{MeshAsset->GetSkinWeights()};
            std::vector<FVector> Points{};
            for (size_t Vertex{}; Vertex < Positions.size() && Vertex < Weights.size(); ++Vertex) {
                for (size_t Slot{}; Slot < Asset::FMeshImportSkinWeight::MaxInfluences; ++Slot) {
                    FTransform World{};
                    if (static_cast<Int32>(Weights[Vertex].GetBoneIndices()[Slot]) == BoneIndex && Weights[Vertex].GetWeights()[Slot] > 0.5f
                        && (FTransform{InverseBind.TransformPosition(Positions[Vertex]), FQuat{}, FVector{1.0f, 1.0f, 1.0f}}.ToMatrix() * BoneWorld).TryGetTransform(World)) {
                        Points.push_back(World.mLocation);
                    }
                }
            }
            if (Points.empty()) {
                return false;
            }
            const FVector Origin{Bone.mLocation};
            std::sort(Points.begin(), Points.end(), [&Origin](const FVector& A, const FVector& B) { return (A - Origin).LengthSquared() > (B - Origin).LengthSquared(); });
            const size_t Count{std::max<size_t>(1, Points.size() / 10)};
            OutTip = FVector{};
            for (size_t Index{}; Index < Count; ++Index) OutTip = OutTip + Points[Index] / static_cast<float>(Count);
            return true;
        }
    }

    void ATDUnit::UpdateMount() {
        Engine::UWorld* World{GetWorld()};
        Engine::USkeletalMeshComponent* Rider{GetMesh()};
        if (mMountMesh.empty() || mIsSpawnTemplate || World == nullptr || Rider == nullptr) {
            return;
        }

        // 말은 내 발밑, 내가 보는 방향(+메시 보정)으로 둡니다. 예: 발 (3, 4, 0), Yaw 30 + 보정 90 → 말 Yaw 120.
        const float Yaw{GetActorTransform().mRotation.Rotator().yaw + mMeshYawOffset + mMountYawOffset};
        const FTransform MountTransform{GetFootLocation(), FQuat{FRotator{0.0f, Yaw, 0.0f}}, FVector{mMountScale, mMountScale, mMountScale}};

        // 1) 처음 한 번: 말을 만들고, 말 등(SeatBone) 높이에 내 다리뼈(RiderBone)가 오도록 내 메시를 올립니다.
        if (!mMountBuilt) {
            mMountBuilt = true;
            auto* Mount{CoreUObject::Cast<Engine::ASkeletalMeshActor>(World->SpawnActor(Engine::ASkeletalMeshActor::StaticClass()))};
            Engine::USkeletalMeshComponent* MountMesh{Mount != nullptr ? Mount->GetSkeletalMeshComponent() : nullptr};
            if (MountMesh == nullptr) {
                return;
            }
            // 메시만 넣으면 뼈대가 없어 말 뼈(torso)를 못 찾습니다. 같은 폴더의 "<이름>_Skeleton.masset"을 함께 넣습니다.
            // 예: FarmHorseRig.masset → FarmHorseRig_Skeleton.masset
            Core::FString SkeletonPath{mMountMesh};
            if (SkeletonPath.ends_with(".masset")) SkeletonPath.resize(SkeletonPath.size() - 7);
            MountMesh->SetSkeletonPath(SkeletonPath + "_Skeleton.masset");
            MountMesh->SetMeshPath(mMountMesh);
            MountMesh->SetCollisionEnabled(false);
            Mount->SetActorTransform(MountTransform);
            mMount = CoreUObject::MakeObjectRef<Engine::AActor>(Mount);
            if (const Asset::UAnimSequence* Idle{LoadAnimation(mMountIdleAnimation)}) MountMesh->PlayAnimation(Idle, true);
        }

        auto* Mount{CoreUObject::Cast<Engine::ASkeletalMeshActor>(mMount.Get())};
        if (Mount == nullptr || Mount->IsPendingDestroy()) {
            return;
        }
        Mount->SetActorTransform(MountTransform);

        // 말 등(SeatBone) 높이에 내 다리뼈(RiderBone)가 오도록 내 메시를 한 번 올립니다. 막 만든 말은 첫 프레임에 아직 포즈가 없어
        // 뼈를 못 찾으므로, 찾을 때까지 매 프레임 다시 봅니다(30프레임 넘으면 1m). 예: 말 등 1.3m, 다리뼈 0.5m, 안장 0.1 → 0.9m.
        if (!mMountSeated) {
            Engine::USkeletalMeshComponent* MountMesh{Mount->GetSkeletalMeshComponent()};
            FTransform Seat{}, Hip{};
            const bool Found{MountMesh->GetBoneWorldTransform(MountMesh->GetBoneIndex(mMountSeatBone), Seat)
                && Rider->GetBoneWorldTransform(Rider->GetBoneIndex(mMountRiderBone), Hip)};
            if (Found || ++mMountSeatTries > 30) {
                mMountSeated = true;
                // 등뼈(torso)는 몸통 한가운데라 그 높이에 맞추면 엉덩이가 몸통 속에 묻힙니다. 등뼈에 붙은 정점 중 가장 높은 점(등 윗면)을 씁니다.
                // 예: 등뼈 1.1m, 등 윗면 1.6m, 다리뼈 0.7m → 1.6 − 0.7 = 0.9m 올림.
                const float BackTop{Found ? GetBoneTopZ(MountMesh, mMountSeatBone, Seat.mLocation.z) : 0.0f};
                const float Lift{Found ? BackTop - Hip.mLocation.z + mMountSeatUp : 1.0f};
                Rider->MoveComponent(FVector{0.0f, 0.0f, Lift}, false);
                UE_LOG(LogTemp, Log, "[Mount] {}: seat {}, torso {:.2f}m back top {:.2f}m hip {:.2f}m foot {:.2f}m, rider lifted {:.2f}m", GetName(), Found ? "found" : "not found",
                    Seat.mLocation.z, BackTop, Hip.mLocation.z, GetFootLocation().z, Lift);
            }
        }

        // 2) 0.3m/s보다 빠르면 달리기, 아니면 서기. 바뀔 때만 애니를 갈아 끼웁니다. 죽으면 말은 그 자리에 섭니다.
        const Engine::UCharacterMovementComponent* Movement{GetCharacterMovement()};
        FVector Velocity{Movement != nullptr ? Movement->GetVelocity() : FVector{}};
        Velocity.z = 0.0f;
        const bool Running{mState != EUnitState::Dead && (Velocity.LengthSquared() > 0.09f || mChargeRemaining > 0.0f)};
        if (Running != mMountRunning) {
            mMountRunning = Running;
            if (const Asset::UAnimSequence* Clip{LoadAnimation(Running ? mMountRunAnimation : mMountIdleAnimation)}) {
                Mount->GetSkeletalMeshComponent()->PlayAnimation(Clip, true);
            }
        }
    }

    void ATDUnit::BeginTridentStab() {
        if (mTridentBone.empty()) {
            return;
        }
        const Asset::UAnimSequence* Clip{mAttackAnimation.empty() ? nullptr : LoadAnimation(mAttackAnimation)};
        mStabLength = Clip != nullptr ? static_cast<float>(Clip->GetPlayLength()) : 0.6f;
        mStabHitTime = mStabLength * std::clamp(mAttackHitRatio, 0.05f, 0.95f);
        mStabElapsed = 0.0f;
    }

    void ATDUnit::UpdateTrident(float DeltaTime) {
        Engine::UWorld* World{GetWorld()};
        Engine::USkeletalMeshComponent* Mesh{GetMesh()};
        if (mTridentBone.empty() || mIsSpawnTemplate || World == nullptr || Mesh == nullptr) {
            return;
        }
        FTransform Bone{};
        if (!Mesh->GetBoneWorldTransform(Mesh->GetBoneIndex(mTridentBone), Bone)) {
            return;
        }
        const FMatrix BoneWorld{Bone.ToMatrix()};
        const FQuat Rotation{GetActorTransform().mRotation};
        const FVector Forward{Rotation.ForwardVector()}, Right{Rotation.RightVector()}, Up{Rotation.UpVector()};

        // 1) 처음 한 번: 지금(서 있는 자세) 몸 기준으로 똑바로 세운 삼지창을 만들고, 조각마다 "팔뼈 기준 변환"을 저장합니다.
        //    로컬 = 원하는 월드 × 팔뼈 월드의 역행렬. 이후에는 월드 = 로컬 × 팔뼈 월드라서 팔이 돌면 삼지창도 같이 돕니다(소켓에 붙인 것과 같음).
        if (!mTridentBuilt) {
            FMatrix BoneInverse{};
            if (!BoneWorld.TryInverse(BoneInverse)) {
                return;
            }
            mTridentBuilt = true;

            // 손잡이는 두 팔 사이 가운데에서 몸 반지름만큼 앞(배 앞)입니다. 예: 팔 (−0.2,0,0.3)·(0.2,0,0.3) → 가운데 (0,0,0.3), 앞 0.2 → (0.2,0,0.3).
            // 창은 팔뼈가 아니라 몸뼈(mTridentBone, 예: pelvis)에 붙입니다. 치이카와 팔은 짧고 걸을 때 크게 흔들려서, 팔뼈에 붙이면
            // 창이 몸에서 떨어졌다 붙었다 했습니다. 몸뼈에 붙이면 몸과 한 덩어리로 움직입니다.
            // 뼈 이름은 캐릭터마다 대소문자가 다릅니다(치이카와 arm_R, 히토리 Arm_R).
            const auto FindBone{[Mesh](const char* Lower, const char* Upper, FTransform& Out) {
                return Mesh->GetBoneWorldTransform(Mesh->GetBoneIndex(Lower), Out) || Mesh->GetBoneWorldTransform(Mesh->GetBoneIndex(Upper), Out);
            }};
            const bool Guitar{mWeaponShape == "Guitar"};
            FTransform ArmL{}, ArmR{};
            FVector Grip{Bone.mLocation};
            const bool HasArms{FindBone("arm_L", "Arm_L", ArmL) && FindBone("arm_R", "Arm_R", ArmR)};
            FVector Hand{};
            if (Guitar && (GetBoneTip(Mesh, "Arm_R", Hand) || GetBoneTip(Mesh, "arm_R", Hand))) {
                // 기타는 오른손(팔 끝)으로 헤드를 쥡니다.
                Grip = Hand;
            } else if (HasArms && Guitar) {
                Grip = ArmR.mLocation;
            } else if (HasArms) {
                Grip = (ArmL.mLocation + ArmR.mLocation) * 0.5f + Forward * ((ArmL.mLocation - ArmR.mLocation).Length() * 0.5f);
            }
            Grip = Grip + Forward * mTridentOffset.x + Right * mTridentOffset.y + Up * mTridentOffset.z;
            // 기타를 든 손이 몸 어느 쪽에 있는지(몸뼈 → 손, 수평). 뼈 이름(Arm_R)이 화면상 어느 쪽인지 모델마다 달라서 방향을 실제 위치로 정합니다.
            // 예: 몸 (0,0,1.2), 손 (0.1,−0.45,0.5) → 바깥 (0.2,−0.98,0). 기타는 이 바깥쪽으로 뻗어야 몸을 뚫지 않습니다.
            FVector Outward{Grip - Bone.mLocation};
            Outward = Outward - Up * Outward.Dot(Up);
            Outward = Outward.LengthSquared() > 0.0001f ? Outward.Normalized() : Right;
            UE_LOG(LogTemp, Log, "[Trident] {}: grip ({:.2f},{:.2f},{:.2f}) shoulder z {:.2f} on {}, body ({:.2f},{:.2f},{:.2f}) outward·right {:.2f} outward·forward {:.2f}", GetName(), Grip.x, Grip.y, Grip.z, ArmR.mLocation.z, mTridentBone,
                Bone.mLocation.x, Bone.mLocation.y, Bone.mLocation.z, Outward.Dot(Right), Outward.Dot(Forward));
            mTridentGripLocal = FTransform{Grip, FQuat{}, FVector{1.0f, 1.0f, 1.0f}}.ToMatrix() * BoneInverse;

            // 창은 그림처럼 몸 앞을 가로질러 왼쪽 앞(앞에서 60도)을 향합니다. 앞으로만 뻗으면 위에서 보는 카메라에서 둥근 몸에 가렸습니다.
            // 기타는 한 손으로 목(헤드)을 쥐고, 몸 바깥쪽으로 비스듬히 앞·위를 향해 듭니다. 예전에는 늘 "오른쪽(Right)"으로 뻗어서
            // 손이 몸 왼쪽에 있는 히토리는 기타가 몸을 가로질러 관통했습니다.
            const FVector Along{Guitar ? (Outward * 0.85f + Forward * 0.35f + Up * 0.25f).Normalized() : (Forward * 0.5f - Right * 0.87f).Normalized()};
            const FQuat SpearRotation{Along.Rotation().Quaternion()};
            const FVector Side{SpearRotation.RightVector()}, SpearUp{SpearRotation.UpVector()};
            const std::span<const FTridentPiece> Pieces{Guitar ? std::span<const FTridentPiece>{GuitarPieces} : std::span<const FTridentPiece>{TridentPieces}};
            for (const FTridentPiece& Piece : Pieces) {
                auto* Part{CoreUObject::Cast<Engine::AStaticMeshActor>(World->SpawnActor(Engine::AStaticMeshActor::StaticClass()))};
                if (Part == nullptr) continue;
                auto* PartMesh{Part->GetStaticMeshComponent()};
                PartMesh->SetCollisionEnabled(false);
                PartMesh->SetRaycastEnabled(false);
                PartMesh->SetMeshPath("");
                PartMesh->SetPrimitiveType(Engine::EPrimitiveType::Cube);
                PartMesh->SetMaterialPath(Piece.Accent && !mWeaponAccentMaterial.empty() ? mWeaponAccentMaterial : mTridentMaterial);
                const FVector Center{Grip + (Along * Piece.Center.x + Side * Piece.Center.y + SpearUp * Piece.Center.z) * mTridentScale};
                mTridentLocal.push_back(FTransform{Center, SpearRotation, Piece.Size * mTridentScale}.ToMatrix() * BoneInverse);
                mTridentParts.push_back(CoreUObject::MakeObjectRef<Engine::AActor>(Part));
            }
        }

        // 2) 찌르기: 0 → AttackHit까지 앞으로 눕히며 내밀고, 그 뒤 애니 끝까지 돌아옵니다. 예: 길이 0.8초, 비율 0.5 → 0.4초에 가장 깊이.
        FMatrix Stab{FMatrix::Identity()};
        if (mStabElapsed >= 0.0f && mState != EUnitState::Dead) {
            mStabElapsed += DeltaTime;
            float Amount{mStabElapsed < mStabHitTime ? mStabElapsed / std::max(mStabHitTime, 0.01f)
                                                     : 1.0f - (mStabElapsed - mStabHitTime) / std::max(mStabLength - mStabHitTime, 0.01f)};
            if (mStabElapsed >= mStabLength) {
                mStabElapsed = -1.0f;
                Amount = 0.0f;
            }
            Amount = std::clamp(Amount, 0.0f, 1.0f);
            Amount = Amount * Amount * (3.0f - 2.0f * Amount);   // 부드럽게 시작·끝(smoothstep)

            if (mWeaponSwing > 0.0f) {
                // 휘두르기: 손잡이를 중심으로 세로축(위) 둘레로 돌립니다. 각도 +는 뒤로 젖힘, −는 앞을 지나 왼쪽으로.
                // 예: 애니 0.8초, 맞는 때 0.4초 → 0~0.3초 25도 젖힘, 0.3~0.5초 −160도까지 쓸고, 끝까지 제자리로.
                const auto Smooth{[](float X) { X = std::clamp(X, 0.0f, 1.0f); return X * X * (3.0f - 2.0f * X); }};
                const float T{std::max(mStabElapsed, 0.0f)}, Hit{mStabHitTime}, SweepStart{std::max(Hit - 0.1f, 0.01f)}, SweepEnd{Hit + 0.1f};
                const float WindUp{25.0f};
                float Degrees{};
                if (mStabElapsed < 0.0f) Degrees = 0.0f;
                else if (T < SweepStart) Degrees = WindUp * Smooth(T / SweepStart);
                else if (T < SweepEnd) Degrees = WindUp + (-mWeaponSwing - WindUp) * Smooth((T - SweepStart) / (SweepEnd - SweepStart));
                else Degrees = -mWeaponSwing * (1.0f - Smooth((T - SweepEnd) / std::max(mStabLength - SweepEnd, 0.01f)));
                // 부호: −90도 돌렸을 때 "손이 있는 바깥쪽" 벡터가 앞을 향하도록 고릅니다. 그래야 바깥 → 앞 → 반대편으로, 몸 앞을 지나 휘두릅니다.
                const float Radians{Degrees * 3.14159265f / 180.0f};
                FTransform GripWorld{};
                (mTridentGripLocal * BoneWorld).TryGetTransform(GripWorld);
                FVector Outward{GripWorld.mLocation - Bone.mLocation};
                Outward = Outward - Up * Outward.Dot(Up);
                Outward = Outward.LengthSquared() > 0.0001f ? Outward.Normalized() : Right;
                mSwingOutward = Outward;
                FQuat Yaw{Up, Radians};
                if (FQuat{Up, -1.5707963f}.RotateVector(Outward).Dot(Forward) < 0.0f) Yaw = FQuat{Up, -Radians};
                const FVector Pivot{GripWorld.mLocation};
                Stab = FTransform{FVector{0.0f, 0.0f, 0.0f} - Pivot, FQuat{}, FVector{1.0f, 1.0f, 1.0f}}.ToMatrix()
                     * FTransform{FVector{0.0f, 0.0f, 0.0f}, Yaw, FVector{1.0f, 1.0f, 1.0f}}.ToMatrix()
                     * FTransform{Pivot, FQuat{}, FVector{1.0f, 1.0f, 1.0f}}.ToMatrix();
            } else {
            // 손잡이를 중심으로 "위 → 앞" 방향으로 눕힙니다. 축의 부호는 실제로 위 벡터가 앞으로 가는지 확인해 고릅니다.
            const float Radians{mTridentStabTilt * Amount * 3.14159265f / 180.0f};
            FQuat Tilt{Right, Radians};
            if (Tilt.RotateVector(Up).Dot(Forward) < 0.0f) Tilt = FQuat{Right, -Radians};
            FTransform GripWorld{};
            (mTridentGripLocal * BoneWorld).TryGetTransform(GripWorld);
            const FVector Pivot{GripWorld.mLocation};
            Stab = FTransform{FVector{0.0f, 0.0f, 0.0f} - Pivot, FQuat{}, FVector{1.0f, 1.0f, 1.0f}}.ToMatrix()
                 * FTransform{FVector{0.0f, 0.0f, 0.0f}, Tilt, FVector{1.0f, 1.0f, 1.0f}}.ToMatrix()
                 * FTransform{Pivot + Forward * (mTridentStabReach * Amount), FQuat{}, FVector{1.0f, 1.0f, 1.0f}}.ToMatrix();
            }
        }

        // 3) 조각 배치: 몸뼈를 따라간 뒤 찌르기를 얹습니다.
        for (size_t Index{}; Index < mTridentParts.size() && Index < mTridentLocal.size(); ++Index) {
            auto* Part{mTridentParts[Index].Get()};
            FTransform PartWorld{};
            if (Part == nullptr || Part->IsPendingDestroy() || !(mTridentLocal[Index] * BoneWorld * Stab).TryGetTransform(PartWorld)) continue;
            Part->SetActorTransform(PartWorld);
        }
    }

    FVector ATDUnit::GetLashMouth() const {
        const FVector Forward{GetActorTransform().mRotation.ForwardVector()};
        FTransform Head{};
        if (const Engine::USkeletalMeshComponent* Mesh{GetMesh()}; Mesh && !mLashMouthBone.empty() && Mesh->GetBoneWorldTransform(Mesh->GetBoneIndex(mLashMouthBone), Head)) {
            // 예: 머리뼈 (0, 0, 1.55), 앞 (1,0,0), 앞 0.15 → 입 (0.15, 0, 1.55).
            return Head.mLocation + Forward * mLashMouthForward + FVector{0.0f, 0.0f, mLashMouthUp};
        }
        return GetFootLocation() + FVector{0.0f, 0.0f, mLashHeight};
    }

    bool ATDUnit::ArmLash(const FVector& Target) {
        if (mLashMaterial.empty() || mLashHandBones.empty() || mIsSpawnTemplate) {
            return false;
        }
        mLashArmed = true;
        mLashArmTarget = Target;
        mLashArmElapsed = 0.0f;
        mLashBestReach = -1000.0f;
        mLashStartReach = -1000.0f;
        return true;
    }

    float ATDUnit::FindHandPeakTime() const {
        const Engine::USkeletalMeshComponent* Mesh{GetMesh()};
        const Asset::USkeleton* Skeleton{Mesh != nullptr ? Mesh->GetSkeleton() : nullptr};
        const Asset::UAnimSequence* Clip{mAttackAnimation.empty() ? nullptr : LoadAnimation(mAttackAnimation)};
        if (Skeleton == nullptr || Clip == nullptr || !Clip->IsValid()) {
            return -1.0f;
        }

        // 트랙 이름 → 뼈 번호, 손뼈 번호들을 찾습니다.
        const auto& Bones{Skeleton->GetBones()};
        const auto& Tracks{Clip->GetDataModel().GetBoneAnimationTracks()};
        std::vector<Int32> TrackToBone(Tracks.size(), -1);
        for (size_t Track{}; Track < Tracks.size(); ++Track) {
            for (size_t Bone{}; Bone < Bones.size(); ++Bone) {
                if (Bones[Bone].GetName() == Tracks[Track].mName) { TrackToBone[Track] = static_cast<Int32>(Bone); break; }
            }
        }
        std::vector<Int32> Hands{};
        for (size_t Start{}; Start <= mLashHandBones.size();) {
            const size_t Comma{std::min(mLashHandBones.find(',', Start), mLashHandBones.size())};
            const Core::FString Name{mLashHandBones.substr(Start, Comma - Start)};
            for (size_t Bone{}; Bone < Bones.size(); ++Bone) {
                if (Bones[Bone].GetName() == Name) Hands.push_back(static_cast<Int32>(Bone));
            }
            Start = Comma + 1;
        }
        if (Hands.empty()) {
            return -1.0f;
        }

        // 1/60초마다 포즈를 만들어(기준 포즈 위에 트랙을 덮고, 부모부터 곱해 내려감) 손이 몸 앞으로 나간 거리를 잽니다.
        // 엔진과 같은 순서: 뼈 전역 = 로컬 × 부모 전역, 월드 = 전역 × 메시 월드. 예: 길이 1.4초 → 85번 재서 가장 큰 시각.
        const FMatrix MeshWorld{Mesh->GetTransform().ToMatrix()};
        const FVector Forward{GetActorTransform().mRotation.ForwardVector()};
        const FVector Center{GetActorLocation()};
        const double Length{Clip->GetPlayLength()};
        Core::TArray<FTransform> TrackPose{};
        std::vector<FMatrix> Globals(Bones.size(), FMatrix::Identity());
        float BestTime{-1.0f}, BestReach{-1000.0f};
        for (double Time{}; Time <= Length; Time += 1.0 / 60.0) {
            Clip->GetTrackPose(Time, false, TrackPose);
            Core::TArray<FTransform> Locals{Skeleton->GetReferencePose()};
            for (size_t Track{}; Track < std::min(TrackPose.size(), TrackToBone.size()); ++Track) {
                if (TrackToBone[Track] >= 0 && TrackToBone[Track] < static_cast<Int32>(Locals.size())) Locals[TrackToBone[Track]] = TrackPose[Track];
            }
            for (size_t Bone{}; Bone < Bones.size() && Bone < Locals.size(); ++Bone) {
                const Int32 Parent{Bones[Bone].GetParentIndex()};
                Globals[Bone] = Locals[Bone].ToMatrix() * (Parent >= 0 ? Globals[Parent] : FMatrix::Identity());
            }
            for (const Int32 Hand : Hands) {
                FTransform World{};
                if (!(Globals[Hand] * MeshWorld).TryGetTransform(World)) continue;
                const float Reach{(World.mLocation - Center).Dot(Forward)};
                if (Reach > BestReach) { BestReach = Reach; BestTime = static_cast<float>(Time); }
            }
        }
        UE_LOG(LogTemp, Log, "[Lash] {}: hand reaches {:.2f}m at {:.2f}s of {:.2f}s", GetName(), BestReach, BestTime, Length);
        return BestTime;
    }

    void ATDUnit::UpdateLashArm(float DeltaTime) {
        if (!mLashArmed) {
            return;
        }
        mLashArmElapsed += DeltaTime;
        if (GetMesh() == nullptr || mState == EUnitState::Dead) {
            mLashArmed = false;
            return;
        }

        // 손이 가장 멀리 나가는 시각은 애니에서 한 번 미리 구해 둡니다. 그 시각이 되면 혀를 쏩니다.
        // 예: 페페 공격 1.4초 중 손 최대 0.9초 → 공격 시작 0.9초 뒤 혀. 못 구했으면 공격 시작 0.5초 뒤.
        if (mLashPeakTime < -1.5f) {
            mLashPeakTime = FindHandPeakTime();
        }
        // 앞을 잘라 틀었으면 그만큼 빨리 옵니다. 예: 손 최대 2.37초, 1.5초부터 재생 → 시작 0.87초 뒤.
        const float FireTime{mLashPeakTime >= 0.0f ? std::max(mLashPeakTime - mAttackStartTime, 0.0f) : 0.5f};
        if (mLashArmElapsed >= FireTime) {
            mLashArmed = false;
            PlayUnitSound(mAttackSound, Engine::ESoundKind::Combat);
            BeginLash(mLashArmTarget);
        }
    }

    void ATDUnit::UpdateAttackShake(float DeltaTime) {
        // 예: 세기 0.04 → 이번 프레임 (+0.03, -0.01) 옮김 → 다음 프레임 그만큼 되돌리고 (-0.02, +0.04)로. 끝나면 0으로 돌아옵니다.
        static std::mt19937 Random{std::random_device{}()};
        mShakeRemaining = std::max(mShakeRemaining - DeltaTime, 0.0f);
        FVector Next{};
        if (mShakeRemaining > 0.0f && mState != EUnitState::Dead) {
            std::uniform_real_distribution<float> Jitter{-mAttackShake, mAttackShake};
            Next = FVector{Jitter(Random), Jitter(Random), 0.0f};
        }
        if (Engine::USkeletalMeshComponent* Mesh{GetMesh()}; Mesh && (Next.x != mShakeOffset.x || Next.y != mShakeOffset.y)) {
            Mesh->MoveComponent(Next - mShakeOffset, false);
            mShakeOffset = Next;
        }
    }

    UAttackComponent* ATDUnit::GetAttackComponent() const {
        return mAttack.Get();
    }

    bool TowerDefense::ATDUnit::TryAcquireTargetThrottled(float DeltaTime) {
        // 처음에는 유닛마다 다른 시각으로 시작해 탐색이 한 프레임에 몰리지 않게 합니다. 0.618은 황금비라 번호가 이어져도 고르게 흩어집니다.
        if (mAcquireTimer < 0.0f) {
            mAcquireTimer = AcquireInterval * std::fmod(static_cast<float>(mThrottleSlot) * 0.618034f, 1.0f);
        }

        mAcquireTimer -= DeltaTime;

        if (mAcquireTimer > 0.0f) {
            return false;
        }

        mAcquireTimer = AcquireInterval;

        return TryAcquireTarget();
    }

    bool TowerDefense::ATDUnit::TryAcquireTarget() {
        if (!CanAcquireTarget()) return false;
        const Core::FScopedStatTimer Timer{gStatAcquire};
        const TowerDefense::UHealthComponent* Health{mHealth.Get()};

        if (Health == nullptr || mAttack.Get() == nullptr || mMovementProvider == nullptr) {
            return false;
        }

        // 아군이면 적 팀을, 적이면 아군 팀을 찾습니다.
        const TowerDefense::ETeam HitTeam{Health->GetTeam() == TowerDefense::ETeam::Ally ? TowerDefense::ETeam::Enemy : TowerDefense::ETeam::Ally};
        Engine::AActor* Found{TowerDefense::Combat::FindClosestTarget(this, GetActorLocation(), AcquireRadius, HitTeam)};

        if (Found == nullptr || Found == this) {
            return false;
        }

        // Attack 명령과 같은 시작: 목표의 발밑 점으로 첫 경로를 잡고 Chase로 바꿉니다.
        mChaseGoal = GetFeetPoint(*Found, *this);

        if (!mMovementProvider->RequestMove(*this, mChaseGoal)) {
            if (mAttackMoving) mAcquireTimer = std::max(AcquireInterval, mMarchRetryInterval);
            return false;
        }

        mTarget = Found;
        SetState(TowerDefense::EUnitState::Chase);
        return true;
    }

    void TowerDefense::ATDUnit::ResumeAttackMoveOrIdle() {
        mTarget = {};

        // AttackMove 중이었으면 원래 목적지로 다시 걷습니다. 걷는 동안 Tick이 다음 적을 또 찾습니다.
        if (mAttackMoving && mMovementProvider != nullptr && mMovementProvider->RequestMove(*this, mMoveGoal)) {
            SetState(TowerDefense::EUnitState::Move);
            return;
        }

        // 길을 못 잡아도 AttackMove를 기억해 둡니다. Idle에서 재시도 간격을 기다립니다.
        SetState(TowerDefense::EUnitState::Idle);
    }

    Engine::AActor* TowerDefense::ATDUnit::GetValidTarget() const {
        Engine::AActor* Target{mTarget.Get()};

        if (Target == nullptr || Target->IsPendingDestroy()) {
            return nullptr;
        }

        // 체력 컴포넌트가 있고 이미 죽었으면 목표가 아닙니다.
        const TowerDefense::UHealthComponent* Health{TowerDefense::Combat::FindHealth(Target)};
        return Health != nullptr && Health->IsDead() ? nullptr : Target;
    }

    float TowerDefense::ATDUnit::GetDistanceTo(const Engine::AActor& Target) const {
        FVector Offset{Target.GetActorLocation() - GetActorLocation()};
        Offset.z = 0.0f;

        // 중심 사이 거리에서 목표 반지름을 뺍니다. 예: 3m 본진 중심까지 2.6m면 가장자리까지 1.1m → 사거리 1.5 안.
        return std::max(0.0f, Offset.Length() - GetTargetRadius(Target));
    }

    float TowerDefense::ATDUnit::GetAttackRange() const {
        const TowerDefense::UAttackComponent* Attack{mAttack.Get()};
        const float Range{Attack != nullptr ? Attack->GetRange() : 0.0f};

        // 스킬이 준비돼 있으면 스킬 사거리에서 멈춰 섭니다. 예: 근접 1.5m, 백만볼트 6m → 6m 앞에서 쏘고, 그다음 1.5m까지 다가감.
        return IsSkillReady() ? std::max(Range, mSkillRange) : Range;
    }

}
