#pragma once

#include "Engine/AGameHUD.h"
#include "Core/Math/FMatrix.h"
#include "TowerDefense/Audio/TDSoundBank.h"
#include "TowerDefense/Economy/TDLeaderboard.h"
#include <array>
#include <deque>
#include <set>
#include <optional>
#include "ATDBattlefieldHUD.generated.h"

namespace Asset {
    class UTexture2D;
}

namespace Engine {
    class ULandscapeComponent;
    struct FWidgetRect;
    class UImage;
    class UButton;
    class UTextBlock;
    class UWidget;
    class UPanelWidget;
    class UProgressBar;
}

namespace TowerDefense {

    class AFogOfWar;

    class UProductionComponent;
    class AWaveRunner;

    UCLASS()
    class ATDBattlefieldHUD : public Engine::AGameHUD {
        GENERATED_BODY()

    public:
        bool InitializeDefaultComponents() override;
        void BeginPlay() override;
        void Tick(float DeltaTime) override;
        bool IsGameMenuOpen() const override;
        bool WantsBorderlessWindow() const override;
        void EndPlay() override;
        bool HandleMenuKeys(const Core::FInput& Input) override;
        bool DrawsMouseCursor() const override;
        void CollectHUDDrawCommands(Engine::FWidgetDrawList& OutDrawList, const FVector2& ViewportSize, const Engine::FSceneView* View = nullptr) const override;
        bool HandlePointerMove(const FVector2& Position, const FVector2& ViewportSize) override;
        bool HandlePointerDown(const FVector2& Position, const FVector2& ViewportSize) override;
        bool HandlePointerUp(const FVector2& Position, const FVector2& ViewportSize) override;
        void PlayCue(const wchar_t* File) const;
        void PlaySelectionVoice(const wchar_t* Event) const;
        /** 전장 유닛 소리. 이벤트 이름은 Content/Audio의 파일 이름에서 확장자와 `_01` 번호를 뗀 것이다. */
        void PlayUnitSound(const wchar_t* Event, const FVector& Location, ETDSoundKind Kind = ETDSoundKind::Combat, float Cooldown = 0.f, float Pitch = 1.f, float Volume = 1.f) const;
        bool HasResultScreen() const { return mResultWidget.IsValid(); }

    protected:
        void InitializeUnitSounds();
        void DrawCombatantHUD(Engine::FWidgetDrawList& DrawList, const Engine::FSceneView& View) const;

    private:
        enum class EMenu { Battle, Title, Intro, Pause, Help, Settings, Display, Sound, Controls, Credits, Result, Retry, Leave, DisplayConfirm, Leaderboard };
        enum class EMenuAction { None, Start, Continue, Resume, Help, Settings, Display, Sound, Controls, Credits, Back, Retry, Leave, ConfirmRetry, ConfirmLeave, Apply, Defaults, HUDSize, Speed, Edge, Zoom, Music, Effects, Keys, Motion, WindowMode, ConfirmDisplay, Leaderboard };
        /** HUD SIZE 100%가 실제로 그리는 배율입니다. 예전 85% 크기를 100% 기준으로 삼습니다. */
        static constexpr float HUDBaseScale{0.85f};
        static float ToHUDScale(int Percent) { return Percent / 100.f * HUDBaseScale; }
        /** HUD SIZE 옵션은 100%를 가운데로 15%씩 줄이거나 늘립니다(85·100·115). */
        static constexpr int HUDSizeStep{15}, HUDSizeMin{100 - HUDSizeStep}, HUDSizeMax{100 + HUDSizeStep};
        struct FPreferences {
            int HUD{100}, Speed{100}, Zoom{100}, Music{70}, Effects{80};
            bool Edge{true}, Keys{true}, Motion{true}, Borderless{};
        };
        FPreferences mPreferences{}, mDraft{};
        EMenu mMenu{EMenu::Battle}, mReturnMenu{EMenu::Title};
        enum class EMusic { None, Title, Battle };
        EMusic mMusic{EMusic::None};
        void PlayMusic(EMusic Music);
        std::array<EMenuAction, 6> mRowActions{};
        int mFocusRow{};
        int mMenuCursorRow{-2}; // 커서 소리용으로 기억한 줄. -2는 메뉴를 막 연 상태라 소리를 내지 않는다.
        bool mKeyboardFocus{};
        CoreUObject::TObjectRef<Engine::UUserWidget> mBattleWidget{}, mMenuWidget{}, mTitleWidget{}, mGuideWidget{}, mResultWidget{};
        CoreUObject::TObjectRef<Engine::UPanelWidget> mMenuPanel{};
        void InitializeMenu(Engine::UUserWidget* Battle);
        void OpenMenu(EMenu Page);
        void RefreshMenu();
        void UpdateTitleIntro();
        void ActivateMenuRow(int Index, int Direction = 1);
        void BackFromMenu();
        void RestartBattle(bool ToTitle);
        void OnMatchEnded(bool Victory);
        struct FFighterNotice {
            Core::FString Name, Portrait;
            Core::FString Detail{};
        };
        struct FFighterBanner {
            CoreUObject::TObjectRef<Engine::UUserWidget> Widget{};
            std::set<Core::FString> Seen{};
            std::deque<FFighterNotice> Pending{};
            float Remaining{};
        };
        FFighterBanner mAllyBanner{}, mEnemyBanner{};
        std::set<Core::FString> mBannerWaveSeen{};   // 이번 웨이브에 나온 적 종류입니다.
        int mBannerWave{-1};
        CoreUObject::TObjectRef<UProductionComponent> mBannerProduction{};
        struct FNewArrival {
            CoreUObject::TObjectRef<Engine::AActor> Unit;
            float Until{};
        };
        Core::TArray<FNewArrival> mNewArrivals{};
        struct FWavePortrait {
            CoreUObject::TObjectRef<Asset::UTexture2D> Image;
            Int32 Count{};
        };
        CoreUObject::TObjectRef<AWaveRunner> mWaveRunner{};
        Core::TArray<FWavePortrait> mWavePortraits{};
        Int32 mPreviewWave{};
        void RefreshWavePreview();
        void DrawBattleUpdates(Engine::FWidgetDrawList& List, const FVector2& Size) const;
        std::shared_ptr<Asset::UTexture2D> mCommandRing{};
        void DrawOrderMarkers(Engine::FWidgetDrawList& List, const Engine::FSceneView& View) const;
        bool SetOrderFeedback(const FVector4& Value);
        // XYZ는 클릭한 지면, W는 이동(1), 공격 이동(-1), 취소(0).
        UPROPERTY(Transient, Setter = SetOrderFeedback, Meta = (LuaWritable = "true"))
        FVector4 mOrderFeedback{};
        float mOrderFeedbackStart{};
        Engine::FWidgetRect BattleUpdateRect(int Key, const FVector2& Size) const;
        int BattleUpdateAt(const FVector2& Position, const FVector2& Size) const;
        bool SetControlGroup(const FVector4& Value);
        UPROPERTY(Transient, Setter = SetControlGroup, Meta = (LuaWritable = "true"))
        FVector4 mControlGroup{};
        std::array<int, 10> mGroupSizes{};
        std::array<bool, 10> mBuildingGroups{};
        void OnAllyProduced(Engine::AActor* Unit);
        void OnEnemySummoned(const Core::FString& TemplateName, const Core::FString& DisplayName);
        static const char* FindCombatPortrait(const Engine::AActor& Actor);
        Asset::UTexture2D* LoadPortrait(const Core::FString& Path);
        void UpdateFighterBanner(FFighterBanner& Banner, float DeltaTime, float EntryOffset);
        void LoadPreferences();
        bool SavePreferences() const;
        void ApplyPreferences();
        bool SetBattleCue(const Core::FString& Cue);
        UPROPERTY(Transient, Setter = SetBattleCue, Meta = (LuaWritable = "true"))
        Core::FString mBattleCue{};
        std::shared_ptr<FTDSoundBank> mCommandSounds{};
        Core::FString mMenuError{};
        double mMenuOpenedAt{};
        bool mDisplayKept{};
        void RefreshMenuFocus();
        void DrawCombatRecords(Engine::FWidgetDrawList& List, const FVector2& Size) const;
        CoreUObject::TObjectRef<Asset::UTexture2D> mMvpPortrait{};
        void DrawLeaderboard(Engine::FWidgetDrawList& List, const FVector2& Size) const;
        FTDLeaderboard mLeaderboard{};
        Int32 mLeaderboardRank{};      // 방금 끝난 판의 순위. 0이면 상위권 밖이거나 기록하지 않은 판입니다.
        bool mLeaderboardSkipped{};     // 개발자 모드를 켠 판이라 기록하지 않았습니다.
        bool mLeaderboardSaveFailed{};
        void SubmitMatchRecord(bool Victory);
        void DrawSettingsPreview(Engine::FWidgetDrawList& List, const FVector2& Size, float BattleRatio) const;
        float GetHUDScale(const FVector2& Size) const;
        static float GetBattleScale(float MenuScale);
        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        float mCameraSpeed{1.0f};
        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        float mZoomSpeed{1.0f};
        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        bool mEdgeScroll{true};

        Engine::FWidgetRect GetMinimapRect(const FVector2& ViewportSize) const;
        void DrawMinimap(Engine::FWidgetDrawList& DrawList, const Engine::FSceneView& View) const;
        bool SetMinimapBounds(const FVector4& Bounds);
        FVector2 WorldToMap(const FVector2& WorldXY) const;
        Core::TArray<CoreUObject::TObjectRef<Engine::ULandscapeComponent>> mMapTiles{};
        CoreUObject::TObjectRef<Asset::UTexture2D> mMinimapImage{};
        std::shared_ptr<Asset::UTexture2D> mMinimapTerrain{};

        /**
         * @brief 전장의 안개를 미니맵 방향으로 옮겨 그린 반투명 검정 덮개입니다. 시야가 바뀔 때만 다시 만듭니다.
         */
        void UpdateMinimapFog(const TowerDefense::AFogOfWar& Fog) const;
        mutable std::shared_ptr<Asset::UTexture2D> mMinimapFog{};
        mutable Uint32 mMinimapFogRevision{~0u};
        mutable float mMinimapFogTime{-1.0f};
        mutable std::optional<FMatrix> mFootprintView{};
        mutable std::array<FVector, 4> mFootprintWorld{};
        void SetMinimapTarget(const FVector2& Position, const Engine::FWidgetRect& Rect);
        CoreUObject::TObjectRef<Engine::UImage> mMinimapSlot{};
        CoreUObject::TObjectRef<Engine::UImage> mMinimapFrame{};
        bool mDraggingMinimap{};
        bool mRightPressed{};

        /** @brief 전장 지면의 최소 XY와 최대 XY입니다. */
        UPROPERTY(Transient, Setter = SetMinimapBounds, Meta = (LuaWritable = "true"))
        FVector4 mMinimapBounds{};
        UPROPERTY(Transient, Meta = (LuaWritable = "true"))
        float mMinimapGroundZ{};

        /** @brief 게임모드에 본진이 등록되기 전 표시할 전장 배치 액터입니다. */
        UPROPERTY(Transient, Meta = (LuaWritable = "true"))
        CoreUObject::TObjectRef<Engine::AActor> mMinimapAllyBase{};
        UPROPERTY(Transient, Meta = (LuaWritable = "true"))
        CoreUObject::TObjectRef<Engine::AActor> mMinimapEnemyBase{};

        /** @brief 미니맵에서 요청한 위치입니다. Lua가 처리하면 U를 -1로 되돌립니다. */
        UPROPERTY(Transient, Meta = (LuaReadable = "true", LuaWritable = "true"))
        float mMinimapU{-1.0f};
        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        float mMinimapV{};
        /** @brief 동적 미니맵의 시계 방향 90도 회전 횟수입니다 (0=+X 위/+Y 오른쪽, 1=-90도 카메라 기준 -Y 위/+X 오른쪽). */
        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        Int32 mMinimapQuarterTurns{};

        /** @brief Lua가 지정한 드래그 박스의 좌상단 픽셀 좌표와 폭·높이입니다. */
        UPROPERTY(Transient, Meta = (LuaWritable = "true"))
        FVector4 mSelectionRect{};

        /** @brief 공격 가능한 대상 위에서 Z가 2이면 XY 화면 좌표에 조준점을 표시합니다. */
        UPROPERTY(Transient, Meta = (LuaWritable = "true"))
        FVector4 mOrderCursor{};

        UPROPERTY(Transient, Meta = (LuaWritable = "true"))
        CoreUObject::TObjectRef<Engine::AActor> mPointerHintTarget{};

        /** @brief 설치 칸 중심 XYZ와 한 변의 길이입니다. W가 음수면 설치 불가, 0이면 숨깁니다. */
        UPROPERTY(Transient, Meta = (LuaWritable = "true"))
        FVector4 mPlacementHint{};

        void DrawPointerHint(Engine::FWidgetDrawList& DrawList, const Engine::FSceneView& View) const;
        float mSecondsToLunchBell{18.f};
        bool SetHealthCardTarget(const CoreUObject::TObjectRef<Engine::AActor>& Target);
        UPROPERTY(Transient, Setter = SetHealthCardTarget, Meta = (LuaWritable = "true"))
        CoreUObject::TObjectRef<Engine::AActor> mHealthCardTarget{};
        void DrawDeploymentGrid(Engine::FWidgetDrawList& DrawList, const Engine::FSceneView& View) const;
        void DrawOrderCursor(Engine::FWidgetDrawList& DrawList, const FVector2& ViewportSize) const;
        CoreUObject::TObjectRef<Engine::UImage> mAttackCursorIcon{};

        /** @brief Lua에서 만든 선택 요약을 하단 위젯에 표시합니다. */
        bool SetSelectionInfo(const Core::FString& Text);
        bool SetProductionInfo(const Core::FString& Text);
        bool SetWaitingInfo(const Core::FString& Text);
        bool SetProductionProgress(float Progress);
        void AddArmySlot();
        void LayoutArmyGrid(const FVector2& Size) const;
        void RefreshArmyGrid();
        void DrawArmySlotAccents(Engine::FWidgetDrawList& List, const FVector2& Size) const;
        void RefreshSelection();
        bool SetBuildingInfo(const Core::FString& Text);
        bool SetUpgradeInfo(const Core::FString& Text);
        bool SetInputTrace(const Core::FString& Text);
        bool SetResultTitle(const Core::FString& Text);
        bool SetResultReason(const Core::FString& Text);
        bool SetStatusInfo(const Core::FString& Text);
        bool SetGoldText(const Core::FString& Text);
        bool SetBuildPrice(const Core::FString& Text);
        void LayoutCommandCost(const Core::FString& Prefix, const Core::FString& Price);
        void SetCommandPriceRow(const Core::FString& Prefix, const Core::FString& Price, const Engine::UWidget* Button, bool Muted = false);
        bool SetActionPrice(const Core::FString& Text);
        bool SetActionIcon(const Core::FString& Name);
        bool SetTowerSelected(bool Selected);
        bool SetBaseSelected(bool Selected);
        bool SetNotice(const Core::FString& Text);
        void QueueBattleTip(const char* Key, const char* Text);
        void UpdateBattleTip(float DeltaTime);
        std::deque<Core::FString> mBattleTips{};
        std::set<Core::FString> mSeenTips{};
        float mTipRemaining{};
        void DrawCommandTooltip(Engine::FWidgetDrawList& DrawList, const FVector2& ViewportSize) const;
        static constexpr Int32 TrainSlots{9};
        // 0 공격 이동, 1 정지, 2 건물 동작, 3 경비탑, 4 치유탑, 5 벌레탑, 6 레이저탑, 7 장판탑, 8 몸빵탑, 9 버프탑 건설
        static constexpr Int32 FirstTrainButton{10};
        static constexpr Int32 FirstQueueButton{FirstTrainButton + TrainSlots};
        static constexpr Int32 QuestionButtonIndex{FirstQueueButton + 5};
        std::array<CoreUObject::TObjectRef<Engine::UButton>, QuestionButtonIndex + 1> mCommandButtons{};
        void BindDeploymentControls();
        void RefreshDeploymentControls();
        bool HandleTrainingHotkey(const Core::FInput& Input);
        void DrawTrainingHotkeys(Engine::FWidgetDrawList& DrawList, const FVector2& ViewportSize) const;
        void DrawQueuePage(Engine::FWidgetDrawList& DrawList, const FVector2& ViewportSize) const;
        bool ScrollQueue(const FVector2& Position, const FVector2& ViewportSize);
        void SetCommandTexture(const Core::FString& Widget, const Core::FString& Path);
        bool GetDeploymentTooltip(const Engine::UButton* Button, Core::FString& Title, Core::FString& Detail) const;
        UPROPERTY(Transient, Meta = (LuaWritable = "true"))
        bool mTrainMenu{};
        std::array<Uint32, 5> mDisplayedOrders{};
        std::array<Uint32, 2> mPreviewOrders{};
        size_t mQueuePage{};
        float mQueueWheel{};
        Uint32 mPressedOrder{};
        bool mRosterVisible{};
        Int32 mRosterGold{-1};
        Int32 mRosterQueueCount{-1};
        CoreUObject::TObjectRef<Engine::UButton> mHoveredCommand{};
        float mHoverSeconds{};
        bool SetBuildInfo(const Core::FString& Text);
        bool SetActionInfo(const Core::FString& Text);
        bool SetBuildEnabled(bool Enabled);
        bool SetHealBuildInfo(const Core::FString& Text);
        bool SetHealBuildPrice(const Core::FString& Text);
        bool SetHealBuildEnabled(bool Enabled);
        bool SetDroneBuildInfo(const Core::FString& Text);
        bool SetDroneBuildPrice(const Core::FString& Text);
        bool SetDroneBuildEnabled(bool Enabled);
        bool SetLaserBuildInfo(const Core::FString& Text);
        bool SetLaserBuildPrice(const Core::FString& Text);
        bool SetLaserBuildEnabled(bool Enabled);
        bool SetPoolBuildInfo(const Core::FString& Text);
        bool SetPoolBuildPrice(const Core::FString& Text);
        bool SetPoolBuildEnabled(bool Enabled);
        bool SetTankBuildInfo(const Core::FString& Text);
        bool SetTankBuildPrice(const Core::FString& Text);
        bool SetTankBuildEnabled(bool Enabled);
        bool SetBuffBuildInfo(const Core::FString& Text);
        bool SetBuffBuildPrice(const Core::FString& Text);
        bool SetBuffBuildEnabled(bool Enabled);
        bool SetActionEnabled(bool Enabled);
        bool SetUnitActionsVisible(bool Visible);
        bool SetQuestionCooldown(float Seconds);
        bool SetQuestionTargeting(bool Targeting);
        Engine::UWidget* FindWidget(const Core::FString& Name) const;
        void SetWidgetText(const Core::FString& Name, const Core::FString& Text);
        void ShowDecoration(const Core::FString& Name, bool Visible);
        bool IsOverInfoPanel(const FVector2& Position, const FVector2& ViewportSize) const;

        UPROPERTY(Transient, Setter = SetSelectionInfo, Meta = (LuaWritable = "true"))
        Core::FString mSelectionInfo{};

        struct FArmySlot {
            CoreUObject::TObjectRef<Engine::UButton> Button{};
            CoreUObject::TObjectRef<Engine::UImage> Icon{};
            CoreUObject::TObjectRef<Engine::UProgressBar> HealthBar{};
            CoreUObject::TObjectRef<Engine::AActor> Unit{};
            Core::FString IconPath{};
            FVector4 LabStripeColor{0, 0, 0, 0};
            size_t Tier{};
            bool Selected{};
        };
        Core::TArray<FArmySlot> mArmySlots{};
        size_t mArmyCount{};
        size_t mSelectedArmyCount{};
        mutable FVector2 mArmyLayoutSize{};
        mutable size_t mArmyLayoutCount{static_cast<size_t>(-1)};
        mutable bool mArmyLayoutPortrait{};
        CoreUObject::TObjectRef<Engine::UImage> mArmyPanel{};
        CoreUObject::TObjectRef<Engine::UImage> mArmyReserve{};
        CoreUObject::TObjectRef<Engine::AActor> mPressedCardUnit{};
        UPROPERTY(Transient, Meta = (LuaReadable = "true"))
        CoreUObject::TObjectRef<Engine::AActor> mArmyClickTarget{};

        UPROPERTY(Transient, Setter = SetBuildingInfo, Meta = (LuaWritable = "true"))
        Core::FString mBuildingInfo{};

        UPROPERTY(Transient, Setter = SetUpgradeInfo, Meta = (LuaWritable = "true"))
        Core::FString mUpgradeInfo{};

        UPROPERTY(Transient, Setter = SetProductionInfo, Meta = (LuaWritable = "true"))
        Core::FString mProductionInfo{};
        UPROPERTY(Transient, Setter = SetWaitingInfo, Meta = (LuaWritable = "true"))
        Core::FString mWaitingInfo{};
        /** @brief 생산 진행률입니다. 음수면 진행 바를 숨깁니다. */
        UPROPERTY(Transient, Setter = SetProductionProgress, Meta = (LuaWritable = "true"))
        float mProductionProgress{-1.0f};

        UPROPERTY(Transient, Setter = SetStatusInfo, Meta = (LuaWritable = "true"))
        Core::FString mStatusInfo{};

        UPROPERTY(Transient, Setter = SetGoldText, Meta = (LuaWritable = "true"))
        Core::FString mGoldText{};
        UPROPERTY(Transient, Setter = SetBuildPrice, Meta = (LuaWritable = "true"))
        Core::FString mBuildPrice{};
        UPROPERTY(Transient, Setter = SetActionPrice, Meta = (LuaWritable = "true"))
        Core::FString mActionPrice{};
        UPROPERTY(Transient, Setter = SetActionIcon, Meta = (LuaWritable = "true"))
        Core::FString mActionIcon{};
        UPROPERTY(Transient, Setter = SetTowerSelected, Meta = (LuaWritable = "true"))
        bool mTowerSelected{};
        UPROPERTY(Transient, Setter = SetBaseSelected, Meta = (LuaWritable = "true"))
        bool mBaseSelected{};

        UPROPERTY(Transient, Setter = SetResultTitle, Meta = (LuaWritable = "true"))
        Core::FString mResultTitle{};

        UPROPERTY(Transient, Setter = SetInputTrace, Meta = (LuaWritable = "true"))
        Core::FString mInputTrace{};

        UPROPERTY(Transient, Setter = SetResultReason, Meta = (LuaWritable = "true"))
        Core::FString mResultReason{};

        UPROPERTY(Transient, Setter = SetNotice, Meta = (LuaWritable = "true"))
        Core::FString mNotice{};

        UPROPERTY(Transient, Setter = SetBuildInfo, Meta = (LuaWritable = "true"))
        Core::FString mBuildInfo{};

        UPROPERTY(Transient, Setter = SetActionInfo, Meta = (LuaWritable = "true"))
        Core::FString mActionInfo{};

        UPROPERTY(Transient, Setter = SetBuildEnabled, Meta = (LuaWritable = "true"))
        bool mBuildEnabled{true};

        UPROPERTY(Transient, Setter = SetActionEnabled, Meta = (LuaWritable = "true"))
        bool mActionEnabled{true};

        /** @brief 아랫줄 가운데(몸빵탑 오른쪽) 칸의 치유탑 건설 버튼입니다. 빈 문자열이면 숨깁니다. */
        UPROPERTY(Transient, Setter = SetHealBuildInfo, Meta = (LuaWritable = "true"))
        Core::FString mHealBuildInfo{};
        UPROPERTY(Transient, Setter = SetHealBuildPrice, Meta = (LuaWritable = "true"))
        Core::FString mHealBuildPrice{};
        UPROPERTY(Transient, Setter = SetHealBuildEnabled, Meta = (LuaWritable = "true"))
        bool mHealBuildEnabled{true};

        /** @brief 아랫줄 오른쪽(치유탑 오른쪽) 칸의 벌레탑 건설 버튼입니다. 빈 문자열이면 숨깁니다. */
        UPROPERTY(Transient, Setter = SetDroneBuildInfo, Meta = (LuaWritable = "true"))
        Core::FString mDroneBuildInfo{};
        UPROPERTY(Transient, Setter = SetDroneBuildPrice, Meta = (LuaWritable = "true"))
        Core::FString mDroneBuildPrice{};
        UPROPERTY(Transient, Setter = SetDroneBuildEnabled, Meta = (LuaWritable = "true"))
        bool mDroneBuildEnabled{true};

        /** @brief 가운데 줄 오른쪽(벌레탑 바로 위) 칸의 레이저탑 건설 버튼입니다. 빈 문자열이면 숨깁니다. */
        UPROPERTY(Transient, Setter = SetLaserBuildInfo, Meta = (LuaWritable = "true"))
        Core::FString mLaserBuildInfo{};
        UPROPERTY(Transient, Setter = SetLaserBuildPrice, Meta = (LuaWritable = "true"))
        Core::FString mLaserBuildPrice{};
        UPROPERTY(Transient, Setter = SetLaserBuildEnabled, Meta = (LuaWritable = "true"))
        bool mLaserBuildEnabled{true};

        /** @brief 가운데 줄 가운데(치유탑 바로 위) 칸의 장판탑 건설 버튼입니다. 빈 문자열이면 숨깁니다. */
        UPROPERTY(Transient, Setter = SetPoolBuildInfo, Meta = (LuaWritable = "true"))
        Core::FString mPoolBuildInfo{};
        UPROPERTY(Transient, Setter = SetPoolBuildPrice, Meta = (LuaWritable = "true"))
        Core::FString mPoolBuildPrice{};
        UPROPERTY(Transient, Setter = SetPoolBuildEnabled, Meta = (LuaWritable = "true"))
        bool mPoolBuildEnabled{true};

        /** @brief 아랫줄 왼쪽(경비탑 바로 아래) 칸의 몸빵탑 건설 버튼입니다. 빈 문자열이면 숨깁니다. */
        UPROPERTY(Transient, Setter = SetTankBuildInfo, Meta = (LuaWritable = "true"))
        Core::FString mTankBuildInfo{};
        UPROPERTY(Transient, Setter = SetTankBuildPrice, Meta = (LuaWritable = "true"))
        Core::FString mTankBuildPrice{};
        UPROPERTY(Transient, Setter = SetTankBuildEnabled, Meta = (LuaWritable = "true"))
        bool mTankBuildEnabled{true};
        UPROPERTY(Transient, Setter = SetBuffBuildInfo, Meta = (LuaWritable = "true"))
        Core::FString mBuffBuildInfo{};
        UPROPERTY(Transient, Setter = SetBuffBuildPrice, Meta = (LuaWritable = "true"))
        Core::FString mBuffBuildPrice{};
        UPROPERTY(Transient, Setter = SetBuffBuildEnabled, Meta = (LuaWritable = "true"))
        bool mBuffBuildEnabled{true};

        // 테크 트리 잠금 이유("몸빵탑 필요" 등)입니다. 비어 있으면 열린 타워입니다. 툴팁에 씁니다.
        UPROPERTY(Transient, Meta = (LuaWritable = "true"))
        Core::FString mBuildLock{};
        UPROPERTY(Transient, Meta = (LuaWritable = "true"))
        Core::FString mHealBuildLock{};
        UPROPERTY(Transient, Meta = (LuaWritable = "true"))
        Core::FString mDroneBuildLock{};
        UPROPERTY(Transient, Meta = (LuaWritable = "true"))
        Core::FString mLaserBuildLock{};
        UPROPERTY(Transient, Meta = (LuaWritable = "true"))
        Core::FString mPoolBuildLock{};
        UPROPERTY(Transient, Meta = (LuaWritable = "true"))
        Core::FString mTankBuildLock{};
        UPROPERTY(Transient, Meta = (LuaWritable = "true"))
        Core::FString mBuffBuildLock{};

        UPROPERTY(Transient, Setter = SetUnitActionsVisible, Meta = (LuaWritable = "true"))
        bool mUnitActionsVisible{};
        // -1 hides the contextual command when the selection has no available coach unit.
        UPROPERTY(Transient, Setter = SetQuestionCooldown, Meta = (LuaWritable = "true"))
        float mQuestionCooldown{-1.f};
        UPROPERTY(Transient, Setter = SetQuestionTargeting, Meta = (LuaWritable = "true"))
        bool mQuestionTargeting{};

        /** @brief 버튼에서 완성된 클릭 한 건을 Lua 입력 단계로 넘깁니다. */
        UPROPERTY(Transient, Meta = (LuaReadable = "true", LuaWritable = "true"))
        Core::FString mPendingAction{};
        int mHomeHealthPercent{-2};

        CoreUObject::TObjectRef<Engine::UPanelWidget> mRootPanel{};
        CoreUObject::TObjectRef<Engine::UTextBlock> mSelectionLabel{};
        CoreUObject::TObjectRef<Engine::UImage> mSelectionPanel{};
        CoreUObject::TObjectRef<Engine::UImage> mSelectionPortrait{};
        CoreUObject::TObjectRef<Engine::UImage> mConsole{};
        CoreUObject::TObjectRef<Engine::UImage> mCommandDeck{};
        CoreUObject::TObjectRef<Engine::UImage> mProductionPanel{};
        CoreUObject::TObjectRef<Engine::UProgressBar> mProductionBar{};
        CoreUObject::TObjectRef<Engine::UImage> mStatusPanel{};
        CoreUObject::TObjectRef<Engine::UImage> mNoticePanel{};
    };

}
