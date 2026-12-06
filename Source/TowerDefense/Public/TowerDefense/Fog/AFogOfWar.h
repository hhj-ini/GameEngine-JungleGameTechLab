/**
 * @file AFogOfWar.h
 * @brief 스타크래프트식 전장의 안개(시야) 시스템입니다. 아군이 본 곳만 밝히고, 시야 밖의 적은 숨깁니다.
 * @ingroup TowerDefense
 */

#pragma once

#include "CoreUObject/TObjectRef.h"
#include "Engine/AActor.h"
#include "Core/Math/FVector.h"
#include "Core/Math/FVector2.h"

#include <memory>

#include "AFogOfWar.generated.h"

namespace Asset {
    class UTexture2D;
}

namespace Engine {
    class UPrimitiveComponent;
}

namespace TowerDefense {

    /**
     * @brief 지형 높이 격자 위에서 아군의 시야를 계산하고, 결과를 렌더러에 시야 마스크로 넘깁니다.
     * @details 규칙은 스타크래프트와 같습니다.
     *          - 한 번도 못 본 곳은 검고, 본 적 있지만 지금은 안 보이는 곳은 어둡고, 지금 보이는 곳은 원래 색입니다.
     *          - 낮은 지대의 유닛은 높은 지대를 보지 못합니다. 높은 지대의 유닛은 낮은 지대를 모두 봅니다.
     *          - 시야 밖의 적 유닛은 숨깁니다(보이지도, 클릭되지도, 자동 조준 대상이 되지도 않습니다). 한 번 본 적 건물은 계속 보입니다.
     *          맵에 한 개만 두면 됩니다. 시야 계산은 mUpdateInterval초마다 하고, 마스크는 mFadeSpeed로 부드럽게 따라갑니다.
     */
    UCLASS()
    class AFogOfWar : public Engine::AActor {
        GENERATED_BODY()

    public:
        AFogOfWar();
        ~AFogOfWar() override;

        void BeginPlay() override;
        void Tick(float DeltaTime) override;

        /**
         * @brief 숨겼던 적을 모두 되돌리고 렌더러의 안개를 걷습니다.
         */
        void EndPlay() override;

        /**
         * @brief 안개가 켜졌고 지형 격자가 준비됐는지 반환합니다.
         */
        bool IsActive() const { return mReady && !mSuspended; }

        /**
         * @brief 안개를 잠시 끄거나 다시 켭니다. 끄면 숨긴 적을 되돌리고 화면과 미니맵의 안개를 걷으며, 탐색 기록은 남깁니다.
         * @param[in] Suspended true면 끕니다.
         */
        void SetSuspended(bool Suspended);

        /**
         * @brief 월드 XY 한 점의 시야 상태를 0(미탐색)·0.5(탐색)·1(보임)로 돌려줍니다. 격자 밖은 0입니다.
         * @param[in] X 월드 X(m)입니다.
         * @param[in] Y 월드 Y(m)입니다.
         */
        float GetLevelAt(float X, float Y) const;

        /**
         * @brief 월드 XY 아래 지형의 높이(m)를 돌려줍니다. 시작할 때 지형 타일에서 만든 격자 값이며, 안개를 꺼 두어도 읽을 수 있습니다.
         * @param[in] X 월드 X(m)입니다.
         * @param[in] Y 월드 Y(m)입니다.
         * @param[out] Height 지형 높이를 받습니다.
         * @return 격자 안이면 true, 격자가 없거나 밖이면 false입니다.
         */
        bool GetGroundHeight(float X, float Y, float& Height) const;

        /**
         * @brief 월드 위치가 지금 아군의 시야 안인지 반환합니다. 안개가 꺼져 있으면 항상 true입니다.
         */
        bool IsPositionVisible(const FVector& Position) const;

        /**
         * @brief 시야 격자가 바뀔 때마다 1씩 늘어나는 번호입니다. 미니맵이 다시 그릴지 판단하는 데 씁니다.
         */
        Uint32 GetRevision() const { return mRevision; }

    private:
        /**
         * @brief 월드의 모든 지형 타일을 훑어 격자 범위와 셀 높이를 만듭니다. 지형이 없으면 false입니다.
         */
        bool BuildHeightGrid();

        /**
         * @brief 아군 유닛·타워·본진에서 시야를 찍고, 탐색 기록과 목표 밝기를 갱신합니다.
         */
        void UpdateVision();

        /**
         * @brief 시야 한 곳을 격자에 찍습니다. 같거나 낮은 지대(허용 오차 내)만 보입니다.
         * @param[in] Position 시야의 중심 월드 위치입니다.
         * @param[in] Radius 시야 반경(m)입니다.
         * @param[in] IgnoreHeight true면 지대 높이와 무관하게 반경 안을 모두 봅니다. 공중 유닛이 씁니다.
         */
        void StampVision(const FVector& Position, float Radius, bool IgnoreHeight);

        /**
         * @brief 시야 안의 적을 보이게, 밖의 적을 숨깁니다.
         */
        void UpdateEnemyVisibility();

        /** @brief 한 셀의 목표 밝기(0, 0.5, 1 사이의 연속값)입니다. */
        float GetTargetLevel(Index_t Index) const;

        /**
         * @brief 목표 밝기로 마스크를 다가가게 하고 텍스처 픽셀에 씁니다.
         * @param[in] DeltaTime 지난 시간(초)입니다.
         * @return 픽셀이 바뀌었으면 true입니다.
         */
        bool BlendMask(float DeltaTime);

        /** @brief 마스크 텍스처를 렌더러에 올립니다. */
        void PushToScene();

        /** @brief 숨겼던 모든 적을 되돌립니다. */
        void RestoreHiddenActors();

        Int32 GetCellIndex(float X, float Y) const;

        /** @brief 시야 계산을 반복하는 간격(초)입니다. */
        UPROPERTY(Edit, Serialize, Category = "Fog")
        float mUpdateInterval{0.1f};

        /** @brief 격자 한 칸의 크기(m)입니다. 작을수록 부드럽지만 계산이 늘어납니다. 1m에서 맵 하나가 약 6만 칸입니다. */
        UPROPERTY(Edit, Serialize, Category = "Fog")
        float mCellSize{1.0f};

        /**
         * @brief 켜면 시작부터 모든 곳이 "탐색은 했지만 지금은 안 보임"(반안개)으로 보입니다. 끄면 못 본 곳이 완전히 검습니다.
         * @details 적 건물과 적 유닛은 이 값과 무관하게 직접 시야에 들어와야 보입니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Look")
        bool mStartExplored{true};

        /** @brief 시야 가장자리가 투명해지는 폭(m)입니다. 클수록 경계가 부드럽습니다. 반경 안쪽으로 이만큼에 걸쳐 흐려집니다. */
        UPROPERTY(Edit, Serialize, Category = "Look")
        float mEdgeSoftness{4.0f};

        /** @brief 아군 유닛의 시야 반경(m)입니다. */
        UPROPERTY(Edit, Serialize, Category = "Vision")
        float mUnitSight{14.0f};

        /** @brief 아군 타워의 시야 반경(m)입니다. */
        UPROPERTY(Edit, Serialize, Category = "Vision")
        float mTowerSight{18.0f};

        /** @brief 아군 본진의 시야 반경(m)입니다. */
        UPROPERTY(Edit, Serialize, Category = "Vision")
        float mBaseSight{24.0f};

        /**
         * @brief 보는 쪽보다 이 높이(m)까지 높은 땅은 볼 수 있습니다. 지대 한 단계 차이(약 3.9m)보다 작게 두어야 낮은 곳에서 높은 지대가 가려집니다.
         */
        UPROPERTY(Edit, Serialize, Category = "Vision")
        float mHighGroundTolerance{2.0f};

        /** @brief 한 번 본 적 건물을 시야 밖에서도 계속 보여 줄지 정합니다. */
        UPROPERTY(Edit, Serialize, Category = "Vision")
        bool mRememberStructures{true};

        /** @brief 한 번도 못 본 곳의 밝기 배율입니다. 0이면 완전히 검습니다. */
        UPROPERTY(Edit, Serialize, Category = "Look")
        float mUnexploredBrightness{0.0f};

        /** @brief 봤지만 지금은 안 보이는 곳의 밝기 배율입니다. */
        UPROPERTY(Edit, Serialize, Category = "Look")
        float mExploredBrightness{0.45f};

        /** @brief 봤지만 지금은 안 보이는 곳이 회색에 가까워지는 정도입니다(0~1). */
        UPROPERTY(Edit, Serialize, Category = "Look")
        float mExploredDesaturation{0.5f};

        /** @brief 마스크가 목표 밝기를 따라가는 속도(초당 변화량)입니다. 클수록 경계가 빨리 바뀝니다. */
        UPROPERTY(Edit, Serialize, Category = "Look")
        float mFadeSpeed{6.0f};

        /** @brief 켜면 시야 안에서만 적이 보이고 화면이 어두워집니다. 끄면 아무것도 하지 않습니다. */
        UPROPERTY(Edit, Serialize, Category = "Fog")
        bool mEnabled{true};

        /** @brief 격자 왼쪽 아래(최소 X, 최소 Y) 월드 XY입니다. */
        FVector2 mOrigin{};

        Int32 mWidth{};
        Int32 mHeight{};
        bool mReady{};

        /** @brief 개발자 단축키로 일시 정지한 상태입니다. */
        bool mSuspended{};
        float mTimer{};

        /** @brief 마지막으로 마스크 텍스처를 올린 뒤 쌓인 시간(초)입니다. 올리는 횟수를 초당 약 30번으로 제한합니다. */
        float mPushTimer{};
        Uint32 mRevision{};

        /** @brief 셀마다의 지형 높이(m)입니다. */
        Core::TArray<float> mCellHeights{};

        /** @brief 이번 계산에서 보이는 셀입니다. */
        Core::TArray<Uint8> mVisibleCells{};

        /** @brief 셀마다 시야 가장자리를 부드럽게 만든 가림 정도(0~1)입니다. 1이면 시야 한가운데입니다. */
        Core::TArray<float> mVisibility{};

        /** @brief 지금까지 본 가장 밝은 정도의 절반입니다(0~0.5). 시야가 지나간 자리의 어두운 기억입니다. */
        Core::TArray<float> mExploredAmount{};

        /** @brief 화면에 쓰기 전에 가장자리를 한 번 더 흐리는 임시 버퍼입니다. */
        Core::TArray<float> mBlurScratch{};

        /** @brief 한 번이라도 본 셀입니다. */
        Core::TArray<Uint8> mExploredCells{};

        /** @brief 화면에 쓰는 부드러운 밝기 단계(0, 0.5, 1)입니다. */
        Core::TArray<float> mLevels{};

        Core::TArray<Uint8> mPixels{};
        std::shared_ptr<Asset::UTexture2D> mMask{};

        /** @brief 숨긴 적과 그때 끈 충돌 컴포넌트입니다. */
        struct FHiddenActor {
            CoreUObject::TObjectRef<Engine::AActor> mActor{};
            Core::TArray<CoreUObject::TObjectRef<Engine::UPrimitiveComponent>> mRaycastComponents{};
        };
        Core::TArray<FHiddenActor> mHidden{};
    };

}
