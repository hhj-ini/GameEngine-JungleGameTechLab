/**
 * @file UProductionComponent.h
 * @brief 아군 본진에 붙는 유닛 생산 대기열입니다. 골드를 내고 유닛을 줄 세워 차례로 스폰합니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "Core/Math/FVector.h"
#include "Core/Types.h"
#include "CoreUObject/TDelegate.h"
#include "Engine/Component/UActorComponent.h"
#include "UProductionComponent.generated.h"

namespace CoreUObject {
    class UClass;
}

namespace TowerDefense {
    class ATDUnit;

    /**
     * @brief 생산 대기열의 한 항목입니다.
     */
    struct FProductionOrder {
        /**
         * @brief 스폰할 유닛 클래스입니다. 보통 ATDUnit 파생입니다.
         */
        const CoreUObject::UClass* UnitClass{};

        /**
         * @brief 낸 골드입니다. 취소하면 이만큼 돌려줍니다.
         */
        Int32 Cost{};

        /**
         * @brief 생산에 걸리는 시간(초)입니다.
         */
        float BuildTime{};

        /**
         * @brief 남은 생산 시간(초)입니다. 대기열 맨 앞 항목만 줄어듭니다.
         */
        float Remaining{};

        /**
         * @brief 본뜰 템플릿 유닛 이름입니다. 비어 있으면 컴포넌트의 UnitTemplateName을 씁니다.
         */
        Core::FString TemplateName{};
        Int32 UnitIndex{-1};
        Uint32 Id{};
    };

    /**
     * @brief 골드로 유닛을 생산하는 대기열 컴포넌트입니다. (소유: C)
     * @details A: 생산 버튼에서 TryQueueUnit을 부르고 OnQueueChanged로 대기열 UI를 갱신합니다.
     *          B: OnUnitProduced로 갓 나온 유닛을 받아 집결 지점 이동 등을 시킵니다.
     *          비용·생산 시간은 호출하는 쪽이 넘깁니다. 유닛별 수치표는 C가 Economy 안에 둡니다.
     */
    UCLASS()
    class UProductionComponent : public Engine::UActorComponent {
        GENERATED_BODY()

    public:
        using FQueueChangedDelegate = CoreUObject::TDelegate<>;                ///< 대기열이 바뀜. A: UI
        using FUnitProducedDelegate = CoreUObject::TDelegate<Engine::AActor*>; ///< 스폰된 유닛. B·D

        UProductionComponent();
        ~UProductionComponent() override;

        void Tick(float DeltaTime) override;

        /**
         * @brief 골드를 내고 대기열 끝에 유닛을 넣습니다.
         * @return 대기열이 가득 찼거나 골드가 모자라면 false입니다.
         */
        bool TryQueueUnit(Int32 UnitIndex);

        /**
         * @brief 대기열 Index번째 항목을 빼고 비용을 돌려줍니다.
         * @return Index가 범위 밖이면 false입니다.
         */
        bool CancelOrder(Int32 Index);

        const Core::TArray<TowerDefense::FProductionOrder>& GetQueue() const;
        Int32 GetMaxQueueSize() const;

        FQueueChangedDelegate& GetOnQueueChanged();
        FUnitProducedDelegate& GetOnUnitProduced();

        const FVector* GetRallyPoint() const { return mHasRallyPoint ? &mRallyPoint : nullptr; }

    private:
        bool SetRallyPoint(const FVector& Point);
        bool ClearRallyPoint(bool Clear);

        UPROPERTY(Transient, Setter = ClearRallyPoint, Meta = (LuaWritable = "true"))
        bool mClearRally{};

        bool mHasRallyPoint{};
        UPROPERTY(Transient, Setter = SetRallyPoint, Meta = (LuaWritable = "true"))
        FVector mRallyPoint{};

        /**
         * @brief 동시에 줄 세울 수 있는 최대 개수입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Production")
        Int32 mMaxQueueSize{5};

        /**
         * @brief 본진 위치에서 유닛이 나타날 위치까지의 오프셋입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Production")
        FVector mSpawnOffset{ 0.0f, 3.0f, 0.9f };

        /**
         * @brief 생산한 유닛이 메시·애니·체력·공격·명령 받기를 본뜰 템플릿 유닛의 이름입니다.
         * @details 맵에 IsSpawnTemplate을 켠 ATDUnit을 이 이름으로 둡니다. 웨이브 스포너의 EnemyTemplate과 같은 방식입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Production")
        Core::FString mUnitTemplateName{"AllyTemplate"};

        Core::TArray<TowerDefense::FProductionOrder> mQueue{};
        Uint32 mLastOrderId{};
        float mRetryRemaining{};
        FQueueChangedDelegate mOnQueueChanged{};
        FUnitProducedDelegate mOnUnitProduced{};

        // 유닛 스폰함수
        Engine::AActor* SpawnUnit(const TowerDefense::FProductionOrder& Order, const FVector& Ground);

        /**
         * @brief 맵에서 Name 이름의 템플릿 유닛을 찾습니다. 없으면 nullptr입니다.
         */
        const TowerDefense::ATDUnit* FindUnitTemplate(const Core::FString& Name) const;
    };

}
