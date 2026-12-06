/**
 * @file AActor.h
 * @brief 컴포넌트를 소유하고 루트 컴포넌트를 통해 공간 변환을 제공하는 월드 객체입니다.
 * @ingroup Engine
 */

#pragma once

#include "CoreUObject/TObjectRef.h"
#include "CoreUObject/TDelegate.h"

#include "Core/ReflectionMacros.h"
#include "CoreUObject/UObject.h"
#include "Core/Math/FVector.h"
#include "Engine/Tick/FTickFunction.h"
#include "AActor.generated.h"

struct FBox;
struct FTransform;

namespace Core {
    class FInput;
}

namespace Engine {

    class UGameInstance;
    class UWorld;
    class ULevel;
    class UActorComponent;
    class USceneComponent;
    class UPrimitiveComponent;
    struct FHitResult;

    /**
     * @brief 컴포넌트를 소유하고 루트 컴포넌트를 통해 공간 변환을 제공하는 월드 객체입니다.
     * @ingroup Engine
     */
    UCLASS()
    class AActor : public CoreUObject::UObject {
        GENERATED_BODY()

    public:
        /** @brief 액터에 전달된 컴포넌트 충돌 알림의 종류입니다. */
        enum class EComponentCollision {
            BeginOverlap, ///< 다른 컴포넌트와의 겹침이 시작되었습니다.
            EndOverlap, ///< 다른 컴포넌트와의 겹침이 끝났습니다.
            Hit ///< 차단 충돌이 발생했습니다.
        };

        using FAnimNotifyDelegate = CoreUObject::TDelegate<const Core::FString&>;

        using FComponentCollisionDelegate = CoreUObject::TDelegate<Engine::AActor::EComponentCollision, Engine::UPrimitiveComponent*, Engine::AActor*, Engine::UPrimitiveComponent*, const Engine::FHitResult*>; ///< 이벤트 종류, 발생 컴포넌트, 상대 액터·컴포넌트와 선택적 적중 결과를 전달합니다.

    public:
        /**
         * @brief AActor의 초기 상태와 전달받은 의존성을 구성합니다.
         */
        AActor();

        /**
         * @brief 객체의 수명을 끝내고 소유한 리소스를 정리합니다.
         */
        ~AActor() override;

    public:
        /**
         * @brief 현재 소속되거나 관리하는 월드의 비소유 주소를 반환합니다.
         * @return 조회한 값의 비소유 주소이며, 해당 값이 없으면 nullptr입니다.
         */
        Engine::UWorld* GetWorld() const;

		// 소속 월드의 게임 인스턴스 조회
		Engine::UGameInstance* GetGameInstance() const;

        /**
         * @brief 액터의 직접 외부 객체가 레벨이면 해당 레벨을 반환합니다.
         * @return 레벨의 비소유 주소이며, 레벨 밖의 액터는 nullptr입니다.
         */
        Engine::ULevel* GetLevel() const;

        /**
         * @brief 컴포넌트의 소유권을 액터로 옮기고 필요하면 월드에 등록합니다.
         * @param[in] Component 액터가 소유권을 넘겨받을 컴포넌트입니다.
         * @return 조건을 만족하거나 작업이 성공하면 true, 그렇지 않으면 false입니다.
         */
        bool AddComponent(std::unique_ptr<Engine::UActorComponent> Component);
        virtual bool RemoveComponent(Engine::UActorComponent* Component);

        /**
         * @brief 액터가 소유한 컴포넌트 목록을 반환합니다.
         * @return 소유 목록의 읽기 전용 참조입니다.
         */
        const Core::TArray<std::unique_ptr<Engine::UActorComponent>>& GetComponents() const;

        /**
         * @brief 컴포넌트 목록이 바뀔 때마다 달라지는 번호를 반환합니다.
         * @details 컴포넌트 검색 결과를 저장한 쪽이 다시 찾아야 하는지 판단할 때 씁니다.
         */
        Uint32 GetComponentsRevision() const;

        FComponentCollisionDelegate& GetOnComponentCollision();
        FAnimNotifyDelegate& GetOnAnimNotify();

        /**
         * @brief 액터 변환을 제공하는 루트 컴포넌트의 비소유 주소를 반환합니다.
         * @return 조회한 값의 비소유 주소이며, 해당 값이 없으면 nullptr입니다.
         */
        Engine::USceneComponent* GetRootComponent() const;

        /**
         * @brief 소유한 공간 컴포넌트를 액터의 루트로 지정합니다.
         * @param[in] Component 이 액터가 소유한 공간 컴포넌트이며 nullptr이면 루트를 해제합니다.
         * @return 소유 관계를 검증하여 지정하면 true입니다.
         */
        bool SetRootComponent(Engine::USceneComponent* Component);

        bool CanPromoteRootComponent(const Engine::USceneComponent* Component) const;
        bool PromoteRootComponent(Engine::USceneComponent* Component);

        /**
         * @brief 씬 아웃라이너의 계층에 표시할 상위 액터를 조회합니다.
         * @return 기본 구현에서는 루트가 부착된 부모 컴포넌트의 소유 액터이며 부모가 없으면 빈 참조입니다.
         */
        virtual CoreUObject::TObjectRef<Engine::AActor> GetSceneOutlinerParent() const;
        /**
         * @brief 에디터가 이 액터와 소유 컴포넌트를 선택해도 되는지 판정합니다.
         * @return 선택을 허용하면 true입니다. 기반 액터는 선택을 허용합니다.
         */
        virtual bool CanSelectInEditor() const;
        /**
         * @brief 편집 도구가 액터의 변환을 수정해도 되는지 판정합니다.
         * @return 기본 구현에서는 변환 잠금이 해제되어 있으면 true입니다.
         */
        virtual bool CanTransformInEditor() const;

        /**
         * @brief 장면에 저장되는 에디터 변환 잠금 상태를 조회합니다.
         * @return 변환 편집이 잠겨 있으면 true입니다.
         */
        bool IsEditorTransformLocked() const;
        /**
         * @brief 에디터에서 사용하는 변환 잠금 플래그를 설정합니다.
         * @param[in] Locked true이면 변환 편집을 잠급니다.
         */
        void SetEditorTransformLocked(bool Locked);

        /**
         * @brief 루트 공간 컴포넌트에 액터의 변환을 적용합니다.
         * @param[in] Transform 적용할 위치, 회전과 스케일입니다.
         * @return 조건을 만족하거나 작업이 성공하면 true, 그렇지 않으면 false입니다.
         */
        bool SetActorTransform(const FTransform& Transform);

        /**
         * @brief 루트 컴포넌트의 변환을 반환합니다.
         * @return 루트 컴포넌트의 변환이며, 루트가 없으면 기본 변환입니다.
         */
        FTransform GetActorTransform() const;

        /**
         * @brief 루트 컴포넌트의 월드 위치를 반환합니다.
         * @return 루트가 없으면 원점입니다.
         */
        FVector GetActorLocation() const;

        /**
         * @brief 액터를 지정한 월드 위치로 옮기고, 요청하면 이동 경로를 쓸어 막히는 지점에서 멈춥니다.
         * @param[in] NewLocation 루트 컴포넌트의 새 월드 위치입니다.
         * @param[in] Sweep true이면 루트 컴포넌트의 바디로 이동 경로를 쓸어 막히는 지점에서 멈춥니다.
         * @param[out] OutSweepHitResult 막힌 지점의 정보를 받을 주소이며, nullptr이면 받지 않습니다.
         * @return 루트가 있고 이동을 적용했으면 true입니다. 막혀서 덜 움직였어도 true입니다.
         */
        bool SetActorLocation(const FVector& NewLocation, bool Sweep = false, Engine::FHitResult* OutSweepHitResult = nullptr);

        /**
         * @brief 액터를 월드 변위만큼 옮기고, 요청하면 이동 경로를 쓸어 막히는 지점에서 멈춥니다.
         * @param[in] DeltaLocation 이동할 월드 변위(m)입니다.
         * @param[in] Sweep true이면 루트 컴포넌트의 바디로 이동 경로를 쓸어 막히는 지점에서 멈춥니다.
         * @param[out] OutSweepHitResult 막힌 지점의 정보를 받을 주소이며, nullptr이면 받지 않습니다.
         * @return 루트가 있고 이동을 적용했으면 true입니다. 막혀서 덜 움직였어도 true입니다.
         * @note 언리얼처럼 루트 컴포넌트의 바디만 쓸고, 나머지 컴포넌트는 함께 옮기기만 합니다.
         */
        bool AddActorWorldOffset(const FVector& DeltaLocation, bool Sweep = false, Engine::FHitResult* OutSweepHitResult = nullptr);

        /**
         * @brief 월드에서 이 액터를 제거합니다. 실행 전달 중이면 안전한 시점까지 미룹니다.
         * @return 제거를 수락하면 true입니다.
         */
        bool Destroy();

        /**
         * @brief 액터의 기본 컴포넌트를 생성하고 루트 컴포넌트를 정합니다.
         * @return 조건을 만족하거나 작업이 성공하면 true, 그렇지 않으면 false입니다.
         */
        virtual bool InitializeDefaultComponents();

        /**
         * @brief 액터의 게임 실행 시작 시 호출되는 확장 지점입니다.
         * @note 생명주기 상태는 월드의 전달 경로가 관리합니다.
         */
        virtual void BeginPlay();

        /**
         * @brief 기본 액터 Tick 함수가 실행 차례에 호출하는 갱신 확장 지점입니다.
         * @param[in] DeltaTime 호출에 전달된 초 단위 시간 간격입니다.
         */
        virtual void Tick(float DeltaTime);

        /**
         * @brief 액터의 게임 실행 종료 시 호출되는 확장 지점입니다.
         */
        virtual void EndPlay();

        /**
         * @brief 뷰포트 입력을 받아 프레임 시간에 따라 액터의 동작을 갱신합니다.
         * @param[in] Input 현재 프레임의 키보드·마우스 입력 상태입니다.
         * @param[in] DeltaTime 이전 갱신 이후의 경과 시간이며 초 단위입니다.
         */
        virtual void Input(const Core::FInput& Input, float DeltaTime);

        /**
         * @brief 액터가 실행 시작 전달에 진입했는지 검사합니다.
         * @return 실행 시작 전달 이후 종료 전달 전이면 true입니다.
         */
        bool HasBegunPlay() const;

        /**
         * @brief UWorld::SpawnActorDeferred로 미뤄 둔 스폰을 마치고 BeginPlay를 전달합니다.
         * @details 언리얼 AActor::FinishSpawning과 같은 역할입니다. 우리 엔진에는 생성 스크립트가 없으므로 BeginPlay만 미룹니다.
         *          이미 스폰을 마친 액터에서 부르면 아무 일도 하지 않습니다.
         */
        void FinishSpawning();

        /**
         * @brief 스폰을 마쳤는지 검사합니다.
         * @return 지연 스폰 후 FinishSpawning 전이면 false, 그 밖에는 true입니다.
         */
        bool HasFinishedSpawning() const;

        /**
         * @brief 지연 삭제가 예약되었는지 검사합니다.
         * @return 삭제 요청을 수락한 뒤 실제 해제 전이면 true입니다.
         */
        bool IsPendingDestroy() const;

        /**
         * @brief 정지한 편집 월드에서도 Tick을 허용하는지 반환합니다.
         * @return 검사 조건을 만족하면 true, 그렇지 않으면 false입니다.
         */
        bool IsEditorTickable() const;

        /**
         * @brief 정지한 편집 월드에서의 Tick 허용 여부를 설정합니다.
         * @param[in] EditorTickable 정지한 편집 월드에서 Tick을 허용할지 나타냅니다.
         */
        void SetEditorTickable(bool EditorTickable);

        /** @brief 이 액터의 Tick()을 호출하는 기본 Tick 함수의 참조를 반환합니다. */
        Engine::FActorTickFunction& GetPrimaryActorTick();

        /** @brief 액터의 기본 Tick에 설정된 그룹을 반환합니다. */
        Engine::ETickingGroup GetTickGroup() const;

        /**
         * @brief 액터의 기본 Tick에 설정할 그룹을 지정합니다.
         * @param[in] Group 액터의 기본 Tick이 시작할 수 있는 가장 이른 그룹입니다.
         * @return 지정할 수 있는 그룹이면 true입니다.
         */
        bool SetTickGroup(Engine::ETickingGroup Group);

        /**
         * @brief 이 액터의 기본 Tick을 소속 레벨에 등록하거나 등록을 해제합니다.
         * @param[in] Register 등록할 때 true이고 해제할 때 false입니다.
         * @details 별도의 Tick 함수를 소유하는 파생 클래스는 이 함수를 재정의해 함께 등록하고 해제할 수 있습니다.
         */
        virtual void RegisterActorTickFunctions(bool Register);

        /**
         * @brief 액터의 표시 여부를 반환합니다.
         * @return 액터와 소유 컴포넌트를 표시하도록 설정했으면 true입니다.
         */
        bool IsVisible() const;

        /**
         * @brief 액터의 표시 여부를 변경하고 소유 컴포넌트의 렌더 상태에 반영합니다.
         * @param[in] Visible 액터를 표시하려면 true입니다.
         * @note 렌더링과 에디터 피킹에만 영향을 주며 Tick과 충돌은 그대로 동작합니다.
         */
        void SetVisible(bool Visible);

		// 월드 파티션 공간 스트리밍 대상 여부를 조회 및 설정
		bool IsSpatiallyLoaded() const;
		void SetSpatiallyLoaded(bool SpatiallyLoaded);

		// 소유 프리미티브 컴포넌트의 월드 경계 상자를 합산해 반환
		bool ComputeActorWorldBounds(FBox& OutBounds) const;

    protected:
        Engine::UActorComponent* FindDefaultComponent(const CoreUObject::UClass* Class, const Core::FName& Name) const;

    private:
        friend class USceneComponent; ///< 루트 컴포넌트가 변환 변경을 액터에 알릴 수 있게 합니다.

        /**
         * @brief 액터의 월드 연결이 갱신된 뒤 파생 액터가 월드별 연결을 정리하고 다시 등록할 수 있게 합니다.
         * @param[in] PreviousWorld 이전 월드의 비소유 주소입니다. 처음 연결할 때는 nullptr입니다.
         */
        virtual void OnWorldChanged(Engine::UWorld* PreviousWorld);
        /**
         * @brief 루트 컴포넌트의 월드 변환 변경을 파생 액터에 알립니다.
         * @param[in] PreviousTransform 변경 전 액터의 월드 변환입니다.
         */
        virtual void OnActorTransformChanged(const FTransform& PreviousTransform);

        /**
         * @brief 객체가 소속된 월드 연결을 지정합니다.
         * @param[in] World 연결할 월드이며, nullptr이면 연결을 해제합니다.
         * @details 기존 월드에서 액터와 컴포넌트의 Tick 등록을 해제하고 새 월드에 연결된 뒤 다시 등록합니다.
         */
        void SetWorld(Engine::UWorld* World);

        /**
         * @brief 월드가 액터의 실행 전달과 지연 삭제 상태를 관리하도록 허용합니다.
         */
        friend class UWorld;

        /**
         * @brief 레벨이 소유 액터의 월드 연결을 관리하도록 허용합니다.
         */
        friend class ULevel;

        /**
         * @brief 컴포넌트를 먼저 시작한 뒤 살아 있는 액터의 시작 콜백을 전달합니다.
         */
        void DispatchBeginPlay();

        /**
         * @brief 시작된 액터의 종료 콜백과 컴포넌트 역순 종료를 전달합니다.
         */
        void DispatchEndPlay();

        /**
         * @brief 콜백 중 컴포넌트 추가에 영향받지 않는 핸들 스냅샷을 만듭니다.
         * @return 현재 소유 컴포넌트의 전역 핸들 목록입니다.
         */
        Core::TArray<CoreUObject::TObjectRef<Engine::UActorComponent>> GetComponentRefs() const;
        void UpdateRootMovementComponents();

    private:
        /**
         * @brief 액터가 속한 월드이며, 레벨에 추가되기 전에는 nullptr입니다.
         */
        Engine::UWorld* mWorld{};

        /**
         * @brief 액터가 소유한 컴포넌트 목록입니다.
         */
        Core::TArray<std::unique_ptr<Engine::UActorComponent>> mComponents{};

        /**
         * @brief 컴포넌트 목록이 바뀔 때마다 올리는 번호입니다. 0은 쓰지 않습니다.
         */
        Uint32 mComponentsRevision{1};

        FComponentCollisionDelegate mOnComponentCollision{};
        FAnimNotifyDelegate mOnAnimNotify{};

        /**
         * @brief 액터 변환을 제공하는 루트 컴포넌트의 비소유 주소입니다.
         */
        Engine::USceneComponent* mRootComponent{};

        /**
         * @brief 액터가 시작 전달에 진입하여 아직 종료되지 않았는지 나타냅니다.
         */
        bool mHasBegunPlay{};

        /**
         * @brief 스폰을 마쳤는지 나타냅니다. false인 동안은 BeginPlay를 전달하지 않습니다.
         * @note 지연 스폰만 false로 시작하므로 맵 로드나 일반 스폰은 지금처럼 동작합니다.
         */
        bool mHasFinishedSpawning{true};

        /**
         * @brief 액터 자체의 BeginPlay 호출 여부이며 부분 시작 시 EndPlay 짝을 구분합니다.
         */
        bool mBeginPlayCalled{};

        /**
         * @brief 안전한 전달 경계에서 액터를 제거하도록 예약한 상태입니다.
         */
        bool mPendingDestroy{};

        /**
         * @brief 월드 연결 변경 중 재진입에 의한 컴포넌트 변경을 제한합니다.
         */
        bool mChangingWorld{};

        /**
         * @brief 정지한 편집 월드에서도 이 객체의 Tick을 허용하는 설정입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Actor Tick")
        bool mEditorTickable{};

        /** @brief 액터의 Tick()을 호출하는 기본 함수이며, 설정 그룹을 편집 및 직렬화에 노출합니다. */
        UPROPERTY(Edit, Serialize, Category = "Actor Tick", Name = "TickGroup", Getter = GetTickGroup, Setter = SetTickGroup)
        Engine::FActorTickFunction mPrimaryActorTick{*this};

        /**
         * @brief 액터와 소유 컴포넌트의 표시 여부이며 아웃라이너에서 변경합니다.
         */
        UPROPERTY(Serialize, Getter = IsVisible, Setter = SetVisible)
        bool mVisible{true};

        UPROPERTY(Serialize, Getter = IsEditorTransformLocked, Setter = SetEditorTransformLocked)
        bool mEditorTransformLocked{}; ///< 장면에 저장되는 에디터 변환 잠금 플래그입니다.

		// 월드 파티션 빌드 시 공간 스트리밍 셀 배치 허용 여부
		UPROPERTY(Edit, Serialize, Category = "World Partition", Getter = IsSpatiallyLoaded, Setter = SetSpatiallyLoaded)
		bool mIsSpatiallyLoaded{true};
    };

}
