/**
 * @file ATDPlayerController.h
 * @brief 화면 입력을 월드 명령으로 바꾸는 플레이어 컨트롤러입니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "Core/Types.h"
#include "Core/Math/FVector4.h"
#include "CoreUObject/Reflection/TNativeEnum.h"
#include "Engine/APlayerController.h"
#include "TowerDefense/Economy/TowerDefenseBalance.h"
#include "ATDPlayerController.generated.h"

namespace CoreUObject {
    class UClass;
}
namespace Engine { class ULandscapeComponent; }

namespace TowerDefense {

    /**
     * @brief 같은 클릭을 다르게 해석하게 만드는 현재 입력 상태입니다.
     */
    UENUM()
    enum class EInputState : Uint8 {
        /**
         * @brief 선택·이동·공격 명령을 받습니다.
         */
        Default,
        /**
         * @brief 타워 설치 미리보기 중입니다. 좌클릭 설치, 우클릭 취소입니다.
         */
        Placing
    };

    /**
     * @brief 카메라·선택·명령·설치를 처리하는 컨트롤러입니다. (소유: A)
     * @details 클릭 판별 순서(계약):
     *          1) HUD::HandlePointerDown이 true면 UI가 먹은 것이므로 끝
     *          2) Placing이면 좌클릭 = ATDGameMode::TryPlaceTower, 우클릭 = 취소
     *          3) UWorld::Raycast로 맞은 액터를 판별
     *             - UHealthComponent Team == Enemy → 우클릭: Attack 명령
     *             - UCommandableComponent (Ally)   → 좌클릭/드래그: 선택
     *             - 타워                           → 좌클릭: 타워 선택 UI
     *             - 그 외(지면)                    → 우클릭: Move 명령
     */
    UCLASS()
    class ATDPlayerController : public Engine::APlayerController {
        GENERATED_BODY()

    public:
        ATDPlayerController();
        ~ATDPlayerController() override;

        bool CancelPendingInput() override;
        void Tick(float DeltaTime) override;
        TowerDefense::EInputState GetInputState() const;

        /**
         * @brief 타워 설치 모드로 들어갑니다. 타워 선택 UI에서 호출합니다.
         */
        void BeginPlacing(const CoreUObject::UClass* TowerClass, Int32 Cost);

        /**
         * @brief 설치 모드를 끝내고 Default로 돌아갑니다.
         */
        void CancelPlacing();
        bool IsPlacementActive() const;
        bool SetPlacementActive(bool Active);
        bool BeginTraining(float UnitIndex);
        bool ResolveDeployment(const FVector& Anchor, Int32 Footprint, bool Tower, FVector& Center, Core::FString& Reason) const;
        bool FindDeployment(const FVector& Anchor, Int32 Footprint, FVector& Center) const;
        const FVector4& GetDeploymentZone() const { return mDeploymentZone; }
        float GetGridCellSize() const { return mGridCellSize; }
        Int32 GetTrainingIndex() const { return mTrainingIndex; }
        void FinishReadyPlacement(Uint32 OrderId);

        /** @brief 미리보기와 확정 시 같은 셀 중심을 사용합니다. W가 1이면 설치를 요청합니다. */
        bool UpdatePlacement(const FVector4& Cell);

        /**
         * @brief 건설할 타워를 Balance::BuildableTowers에서 클래스 이름으로 고릅니다. 설치 중이면 미리보기도 바뀝니다.
         * @details 설치가 끝나거나 취소되면 기본(경비탑)으로 돌아갑니다.
         */
        bool SelectTower(const Core::FString& ClassName);

    private:
        bool SetAttackTargeting(bool Active);
        bool BindPlacementGround(const CoreUObject::TObjectRef<Engine::AActor>& Ground);
        bool ProbeGround(float X, float Y, float& Height) const;
        bool BeginReadyPlacement(bool Active);
        Uint32 mReadyOrderId{};
        Core::TArray<CoreUObject::TObjectRef<Engine::ULandscapeComponent>> mPlacementTiles{};

        UPROPERTY(Transient, Setter = BindPlacementGround, Meta = (LuaWritable = "true"))
        CoreUObject::TObjectRef<Engine::AActor> mPlacementGround{};
        UPROPERTY(Transient, Meta = (LuaWritable = "true"))
        FVector4 mDeploymentZone{};
        UPROPERTY(Transient, Meta = (LuaWritable = "true"))
        FVector4 mProtectedLane{};
        UPROPERTY(Transient, Setter = BeginTraining, Meta = (LuaWritable = "true"))
        float mTrainingRequest{};
        UPROPERTY(Transient, Setter = BeginReadyPlacement, Meta = (LuaWritable = "true"))
        bool mReadyPlacement{};
        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Int32 mTrainingIndex{-1};
        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Int32 mFootprint{1};

        void ApplyTowerKind();

        // Balance::BuildableTowers에서 지금 고른 타워 번호입니다.
        Int32 mTowerIndex{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Core::FString mTowerName{};

        UPROPERTY(Transient, Setter = SelectTower, Meta = (LuaWritable = "true"))
        Core::FString mRequestedTower{};

        /** @brief 치유탑 건설 버튼이 쓰는 이름과 비용입니다. 고른 종류와 상관없이 고정입니다. */
        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Core::FString mHealTowerName{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Int32 mHealTowerCost{-1};

        /** @brief 벌레탑 건설 버튼이 쓰는 이름과 비용입니다. */
        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Core::FString mDroneTowerName{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Int32 mDroneTowerCost{-1};

        /** @brief 레이저탑 건설 버튼이 쓰는 이름과 비용입니다. */
        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Core::FString mLaserTowerName{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Int32 mLaserTowerCost{-1};

        /** @brief 장판탑 건설 버튼이 쓰는 이름과 비용입니다. */
        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Core::FString mPoolTowerName{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Int32 mPoolTowerCost{-1};

        /** @brief 몸빵탑 건설 버튼이 쓰는 이름과 비용입니다. */
        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Core::FString mTankTowerName{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Int32 mTankTowerCost{-1};

        /** @brief 버프탑 건설 버튼이 쓰는 이름과 비용입니다. */
        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Core::FString mBuffTowerName{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Int32 mBuffTowerCost{-1};

        // 테크 트리(TowerDefenseTech.h) 잠금 이유입니다. 비어 있으면 지을 수 있고, 아니면 "몸빵탑 필요" 같은 문구입니다.
        // 선행 타워가 부서지면 다시 잠기므로 매 프레임 갱신합니다. mTowerLock은 지금 고른 종류(mTowerName)의 것입니다.
        void RefreshTechLocks();

        // 설치 중인 타워의 실제 모양 미리보기(ATDTowerPreview)입니다. Feet가 nullptr이면 숨깁니다. Blocked면 빨갛게 보입니다.
        void UpdateTowerPreview(const FVector* Feet, bool Blocked);
        CoreUObject::TObjectRef<Engine::AActor> mTowerPreview{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Core::FString mTowerLock{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Core::FString mHealTowerLock{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Core::FString mDroneTowerLock{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Core::FString mLaserTowerLock{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Core::FString mPoolTowerLock{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Core::FString mTankTowerLock{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Core::FString mBuffTowerLock{};

        UPROPERTY(Transient, Setter = SetAttackTargeting, Meta = (LuaReadable = "true", LuaWritable = "true"))
        bool mAttackTargeting{};

        TowerDefense::EInputState mInputState{TowerDefense::EInputState::Default};
        const CoreUObject::UClass* mPlacingTowerClass{};
        Int32 mPlacingCost{-1};

        UPROPERTY(Edit, Serialize, Category = "Construction")
        Core::FString mTowerClassName{"ATDTower"};

        UPROPERTY(Edit, Serialize, Category = "Construction", Meta = (LuaReadable = "true"))
        Int32 mTowerCost{Balance::TowerBuildCost};

        UPROPERTY(Edit, Serialize, Category = "Construction", Meta = (LuaReadable = "true"))
        float mTowerPreviewRange{6.0f};

        UPROPERTY(Edit, Serialize, Category = "Construction", Meta = (LuaReadable = "true"))
        float mGridCellSize{2.0f};

        UPROPERTY(Edit, Serialize, Category = "Construction", Meta = (LuaReadable = "true"))
        float mGridOriginX{};

        UPROPERTY(Edit, Serialize, Category = "Construction", Meta = (LuaReadable = "true"))
        float mGridOriginY{};

        UPROPERTY(Transient, Getter = IsPlacementActive, Setter = SetPlacementActive, Meta = (LuaReadable = "true", LuaWritable = "true"))
        bool mPlacementActive{};

        UPROPERTY(Transient, Setter = UpdatePlacement, Meta = (LuaWritable = "true"))
        FVector4 mPlacementCell{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Core::FString mPlacementReason{};

        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        CoreUObject::TObjectRef<Engine::AActor> mPlacedTower{};
    };

}
