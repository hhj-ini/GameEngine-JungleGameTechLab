/**
 * @file AWaveSpawner.h
 * @brief 적이 나오는 문입니다. 맵에 배치한 템플릿 유닛을 본떠 적을 만들고 아군 본진 쪽으로 진군시킵니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "Core/Math/FBox.h"
#include "Engine/AActor.h"
#include "AWaveSpawner.generated.h"

namespace TowerDefense {

    class ATDUnit;
    class IMovementProvider;

    /**
     * @brief 적 스폰 지점입니다. (소유: B)
     * @details 웨이브 러너가 "몇 마리, 언제"를 정하고, 스포너는 "어디서, 무엇을"만 맡습니다.
     *          무엇을: 맵에 IsSpawnTemplate을 켜 둔 유닛(템플릿)의 메시·애니·체력·공격 값을 그대로 본뜹니다.
     *          새 병종은 템플릿 유닛을 하나 더 배치하고 TemplateName만 바꾸면 됩니다.
     */
    UCLASS()
    class AWaveSpawner : public Engine::AActor {
        GENERATED_BODY()

    public:
        AWaveSpawner();
        const Core::FString& GetUpcomingTemplate(size_t Offset) const;
        ~AWaveSpawner() override;

        /**
         * @brief 템플릿을 본뜬 적 한 마리를 스포너 위치에 만들고 진군 명령을 내립니다.
         * @param[in] Provider 진군에 쓸 이동 방식입니다. 예: 웨이브의 흐름장 이동. nullptr이면 유닛 기본값(NavMesh)입니다.
         * @param[in] FootLocation 유닛 발이 놓일 월드 위치입니다. 스폰 지점을 여러 곳에 두는 웨이브가 씁니다. nullptr이면 이 스포너 자리에 좌우로 번갈아 세웁니다.
         * @return 만든 유닛입니다. 템플릿이나 진군 목표를 못 찾으면 nullptr입니다.
         */
        TowerDefense::ATDUnit* SpawnUnit(TowerDefense::IMovementProvider* Provider = nullptr, const FVector* FootLocation = nullptr);

        /**
         * @brief 진군 목표 지점의 수평 위치를 계산합니다. 목표 액터 중심에서 스포너 쪽으로 GoalStandOff만큼 앞입니다. 높이는 목표 액터 높이입니다.
         * @details 흐름장의 목표 칸을 정할 때도 씁니다. 예: 본진 (0,-15), 스포너 (0,13), 3m → (0,-12).
         */
        bool FindGoalLocation(FVector& OutGoal) const;

        /**
         * @brief 목표 액터(본진)가 차지하는 상자입니다. 스켈레탈 메시를 뺀 모든 모양의 월드 범위를 합칩니다.
         * @details 흐름장이 이 상자 둘레를 목표로 써서, 적이 본진 가장자리에 바짝 붙게 합니다. 예: 본진 (-4,-8) 반폭 1.75 → X −5.75~−2.25.
         * @return 목표 액터나 모양이 없으면 false입니다.
         */
        bool FindGoalArea(FBox& OutArea) const;

    private:
        /**
         * @brief 이름이 TemplateName인 템플릿 유닛을 찾습니다.
         */
        TowerDefense::ATDUnit* FindTemplate(const Core::FString& Name) const;

        /**
         * @brief 진군 목표 지점(발 높이)을 계산합니다. 목표 액터 중심에서 스포너 쪽으로 GoalStandOff만큼 앞입니다.
         * @details 본진 중심은 건물 안이라 NavMesh가 없어서, 건물 앞에 멈출 지점을 목표로 줍니다.
         */
        bool FindMarchGoal(const TowerDefense::ATDUnit& Unit, FVector& OutGoal) const;

        /**
         * @brief 본뜰 템플릿 유닛의 액터 이름입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Spawn")
        Core::FString mTemplateName{"EnemyTemplate"};

        // 설정한 경우 두 번째 스폰부터 두 템플릿을 번갈아 사용합니다.
        UPROPERTY(Edit, Serialize, Category = "Spawn")
        Core::FString mAlternateTemplateName{};

        UPROPERTY(Edit, Serialize, Category = "Spawn")
        Core::TArray<Core::FString> mFollowingTemplateNames{};

        /** 첫 소환 띠에 사용할 병종명입니다. 비우면 템플릿 이름을 사용합니다. */
        UPROPERTY(Edit, Serialize, Category = "Spawn")
        Core::FString mFighterDisplayName{};

        /**
         * @brief 진군할 목표 액터 이름입니다. 보통 아군 본진입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Spawn")
        Core::FString mGoalActorName{"AllyBase"};

        /**
         * @brief 목표 액터 중심에서 이만큼(m) 앞에 멈춥니다. 본진 반 크기(1.75m)보다 커야 합니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Spawn")
        float mGoalStandOff{3.0f};

        /**
         * @brief 연달아 나오는 적을 좌우로 이만큼(m)씩 벌려 세웁니다. 한 점에 겹쳐 나오지 않게 합니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Spawn")
        float mSpawnSpread{1.0f};

        /**
         * @brief 지금까지 만든 수입니다. 좌우 위치를 번갈아 고르는 데 씁니다.
         */
        Int32 mSpawnedCount{};
    };

}
