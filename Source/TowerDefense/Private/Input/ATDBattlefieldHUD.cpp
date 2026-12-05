#include "TowerDefense/Input/ATDBattlefieldHUD.h"
#include "Asset/FAssetManager.h"
#include "Core/FilePath.h"
#include "Asset/FMeshData.h"
#include "Asset/UMaterial.h"
#include "Asset/UTexture2D.h"
#include "CoreUObject/Reflection/NewObject.h"
#include "Core/Log/Log.h"
#include "Core/Math/FRay.h"
#include "Core/Math/MathUtility.h"
#include "Engine/FSceneView.h"
#include "Engine/AStaticMeshActor.h"
#include "Engine/Component/UStaticMeshComponent.h"
#include "Engine/Landscape/ULandscapeComponent.h"
#include "Engine/ULevel.h"
#include "Engine/Component/ULuaScriptComponent.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/UI/UButton.h"
#include "Engine/UI/UImage.h"
#include "Engine/UI/UProgressBar.h"
#include "Engine/UI/UTextBlock.h"
#include "Engine/UI/FWidgetDrawList.h"
#include "Engine/UI/UPanelWidget.h"
#include "Engine/UI/UUserWidget.h"
#include "Engine/UWorld.h"
#include "TowerDefense/Combat/CombatLibrary.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Input/UCommandableComponent.h"
#include "TowerDefense/Input/UTDBuildingComponent.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace TowerDefense {

    DEFINE_LOG_CATEGORY_STATIC(LogBattlefieldHUD, Log, All);

    static float GetHUDScale(const FVector2& Size) {
        if (Size.x <= 0 || Size.y <= 0) {
            return 1.0f;
        }
        return std::min(Size.x / 1280.0f, Size.y / 720.0f);
    }

    void ATDBattlefieldHUD::CollectHUDDrawCommands(Engine::FWidgetDrawList& OutDrawList, const FVector2& ViewportSize, const Engine::FSceneView* View) const {
        if (!IsHUDVisible()) {
            return;
        }
        const float Scale{GetHUDScale(ViewportSize)};
        const FVector2 LayoutSize{ViewportSize / Scale};
        const auto First{OutDrawList.GetCommands().size()};
        Engine::AGameHUD::CollectHUDDrawCommands(OutDrawList, LayoutSize, View);
        if (View != nullptr) {
            auto LayoutView{*View};
            LayoutView.mSize = LayoutSize;
            DrawMinimap(OutDrawList, LayoutView);
            DrawPointerHint(OutDrawList, LayoutView);
        }
        DrawCommandTooltip(OutDrawList, LayoutSize);
        OutDrawList.ScaleCommandsFrom(First, Scale);

        // The cursor hotspot and drag rectangle come from the viewport in physical pixels.
        DrawOrderCursor(OutDrawList, ViewportSize);

        const float X{mSelectionRect.x}, Y{mSelectionRect.y};
        const float Width{mSelectionRect.z}, Height{mSelectionRect.w};
        if (Width <= 0.0f || Height <= 0.0f) {
            return;
        }

        constexpr float Thickness{2.0f};
        const FVector4 Edge{0.48f, 0.90f, 0.32f, 0.94f};
        OutDrawList.AddSolidRect({X, Y, Width, Height}, {0.25f, 0.73f, 0.15f, 0.17f}, -1);
        const float Horizontal{std::min(Thickness, Height)}, Vertical{std::min(Thickness, Width)};
        OutDrawList.AddSolidRect({X, Y, Width, Horizontal}, Edge, -1);
        OutDrawList.AddSolidRect({X, Y + Height - Horizontal, Width, Horizontal}, Edge, -1);
        OutDrawList.AddSolidRect({X, Y, Vertical, Height}, Edge, -1);
        OutDrawList.AddSolidRect({X + Width - Vertical, Y, Vertical, Height}, Edge, -1);
    }

    void ATDBattlefieldHUD::DrawPointerHint(Engine::FWidgetDrawList& DrawList, const Engine::FSceneView& View) const {
        const bool Placing{mPlacementHint.w != 0};
        const bool Blocked{mPlacementHint.w < 0};
        const bool Attack{!Placing && mOrderCursor.z == 2.0f};
        FVector Center{}, Low{}, High{};
        if (Placing) {
            Center = {mPlacementHint.x, mPlacementHint.y, mPlacementHint.z};
            const float Half{std::abs(mPlacementHint.w) * 0.5f};
            Low = Center - FVector{Half, Half, 0};
            High = Center + FVector{Half, Half, 0};
        } else {
            const auto* Target{mPointerHintTarget.Get()};
            if (!Target || Target->IsPendingDestroy() || !Target->IsVisible()) {
                return;
            }
            Center = Target->GetActorLocation();
            Low = Center;
            High = Center;
            for (const auto& Item : Target->GetComponents()) {
                if (Item->GetName() == "Selection Bounds") {
                    if (const auto* Bounds{CoreUObject::Cast<Engine::UPrimitiveComponent>(Item.get())}) {
                        const auto Box{Bounds->GetWorldBounds()};
                        Low = Box.mMinimum;
                        High = Box.mMaximum;
                    }
                    break;
                }
            }
        }
        FVector2 Anchor{};
        if (!Core::Math::Project(Center, View.mViewProjection, View.mSize, Anchor)) {
            return;
        }
        // 장애물이 칸 안의 X를 가려도 안내 문구는 바닥 외곽 아래에서 읽을 수 있습니다.
        for (const float X : {Low.x, High.x}) {
            for (const float Y : {Low.y, High.y}) {
                FVector2 Pixel{};
                if (Core::Math::Project({X, Y, Low.z}, View.mViewProjection, View.mSize, Pixel)) {
                    Anchor.y = std::max(Anchor.y, Pixel.y);
                }
            }
        }

        const float Width{Attack || Blocked ? 91.0f : 64.0f};
        constexpr float Height{24.0f};
        const float X{Anchor.x - Width * 0.5f}, Y{Anchor.y + 5.0f};
        if (X < 0 || Y < 0 || X + Width > View.mSize.x || Y + Height > View.mSize.y
            || IsOverInfoPanel({X, Y}, View.mSize) || IsOverInfoPanel({X + Width, Y + Height}, View.mSize)) {
            return;
        }

        constexpr int Layer{-1};
        const FVector4 Accent{Attack || Blocked ? FVector4{1.0f, 0.67f, 0.50f, 1} : FVector4{0.91f, 0.84f, 0.61f, 1}};
        DrawList.AddSolidRect({X, Y, Width, Height}, {0.09f, 0.12f, 0.12f, 0.95f}, Layer);
        if (Blocked) {
            const Engine::FWidgetRect Clip{X, Y, Width, Height};
            DrawList.AddLine({X + 9, Y + 7}, {X + 19, Y + 17}, 2, Clip, Accent, Layer);
            DrawList.AddLine({X + 19, Y + 7}, {X + 9, Y + 17}, 2, Clip, Accent, Layer);
        } else {
            // 마우스 윤곽 안에서 해당 버튼 쪽만 채웁니다.
            DrawList.AddSolidRect({X + 8, Y + 4, 12, 16}, Accent, Layer);
            DrawList.AddSolidRect({X + 9, Y + 5, 10, 14}, {0.14f, 0.17f, 0.17f, 1}, Layer);
            DrawList.AddSolidRect({X + (Attack ? 15 : 9), Y + 5, 4, 6}, Accent, Layer);
        }
        const char* Text{Placing ? (Blocked ? "설치 불가" : "설치") : (Attack ? "집중 공격" : "선택")};
        DrawList.AddText({X + 26, Y, Width - 30, Height}, Text, 14,
            {0.97f, 0.96f, 0.90f, 1}, Engine::EWidgetHorizontalAlignment::Left, Engine::EWidgetVerticalAlignment::Center, Layer);
    }

    bool ATDBattlefieldHUD::DrawsMouseCursor() const {
        return IsHUDVisible() && mOrderCursor.z == 2.0f && mAttackCursorIcon.Get() != nullptr;
    }

    void ATDBattlefieldHUD::DrawOrderCursor(Engine::FWidgetDrawList& DrawList, const FVector2& ViewportSize) const {
        if (!DrawsMouseCursor()) {
            return;
        }
        const auto* Icon{mAttackCursorIcon.Get()};

        // 조준점의 정렬 기준을 실제 피킹 좌표에 고정합니다.
        const auto Rect{Icon->ComputeRect({mOrderCursor.x, mOrderCursor.y, ViewportSize.x, ViewportSize.y})};

        const auto& Color{Icon->GetColorAndOpacity()};
        const auto Depth{Icon->GetZOrder()};
        if (auto* Texture{Icon->GetTexture()}) {
            DrawList.AddTexturedRect(Rect, Texture, Icon->GetUVRect(), Color, Depth);
            return;
        }

        // 커서 텍스처가 비어 있으면 14칸 기준으로 열린 조준점을 그립니다.
        auto Stroke = [&](float X, float Y, float Width, float Height) {
            const float SX{Rect.mWidth / 14.0f}, SY{Rect.mHeight / 14.0f};
            DrawList.AddSolidRect({Rect.mX + X * SX, Rect.mY + Y * SY, Width * SX, Height * SY}, Color, Depth);
        };
        Stroke(6, 0, 2, 4);
        Stroke(6, 10, 2, 4);
        Stroke(0, 6, 4, 2);
        Stroke(10, 6, 4, 2);
    }

    bool ATDBattlefieldHUD::InitializeDefaultComponents() {
        if (!Engine::AGameHUD::InitializeDefaultComponents()) {
            return false;
        }
        auto Script{CoreUObject::NewObject<Engine::ULuaScriptComponent>()};
        Script->SetName("Battlefield HUD");
        Script->SetScriptPath("Scripts/BattlefieldHUD.lua");
        return AddComponent(std::move(Script));
    }

    void ATDBattlefieldHUD::BeginPlay() {
        Engine::AGameHUD::BeginPlay();

        Engine::UUserWidget* Widget{AddWidgetFromAsset("UI/BattlefieldHUD.masset")};
        auto* Panel{Widget != nullptr ? CoreUObject::Cast<Engine::UPanelWidget>(Widget->GetRootWidget()) : nullptr};

        if (Panel == nullptr) {
            MACAW_LOG(LogBattlefieldHUD, Warning, "Cannot load the UI/BattlefieldHUD.masset widget tree.");
            return;
        }

        mRootPanel = CoreUObject::MakeObjectRef(Panel);
        mMinimapSlot = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("MinimapSlot")));
        mMinimapFrame = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("MinimapFrame")));
        mProductionPanel = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("ProductionPanel")));
        mProductionBar = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UProgressBar>(FindWidget("ProductionBar")));
        mAttackCursorIcon = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("AttackCursor")));
        mSelectionLabel = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UTextBlock>(FindWidget("SelectionInfo")));
        mSelectionPanel = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("SelectionPanel")));
        mSelectionPortrait = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("SelectionPortrait")));
        mConsole = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("Console")));
        mCommandDeck = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("CommandDeck")));

        mStatusPanel = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("StatusPanel")));
        mNoticePanel = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("NoticePanel")));

        constexpr std::array Names{"AttackMove", "Stop", "BuildingAction", "BuildButton", "HealBuildButton", "DroneBuildButton", "LaserBuildButton", "PoolBuildButton"};
        for (size_t Index{}; Index < Names.size(); ++Index) {
            auto* Button{CoreUObject::Cast<Engine::UButton>(FindWidget(Names[Index]))};
            mCommandButtons[Index] = CoreUObject::MakeObjectRef(Button);
            if (Button) {
                Button->SetHoveredColor({1.0f, 0.87f, 0.60f, 1.0f});
                Button->SetPressedColor({0.98f, 0.66f, 0.25f, 1.0f});
            }
        }

        if (auto* Restart{CoreUObject::Cast<Engine::UButton>(FindWidget("RestartButton"))}) {
            Restart->GetOnClicked().Add([this]() { mPendingAction = "Restart"; });
        }
        if (auto* Build{CoreUObject::Cast<Engine::UButton>(FindWidget("BuildButton"))}) {
            Build->GetOnClicked().Add([this]() {
                if (mBuildEnabled) {
                    mPendingAction = "Build";
                }
            });
        }
        if (auto* Build{CoreUObject::Cast<Engine::UButton>(FindWidget("HealBuildButton"))}) {
            Build->GetOnClicked().Add([this]() {
                if (mHealBuildEnabled) {
                    mPendingAction = "BuildHeal";
                }
            });
        }
        if (auto* Build{CoreUObject::Cast<Engine::UButton>(FindWidget("DroneBuildButton"))}) {
            Build->GetOnClicked().Add([this]() {
                if (mDroneBuildEnabled) {
                    mPendingAction = "BuildDrone";
                }
            });
        }
        if (auto* Build{CoreUObject::Cast<Engine::UButton>(FindWidget("LaserBuildButton"))}) {
            Build->GetOnClicked().Add([this]() {
                if (mLaserBuildEnabled) {
                    mPendingAction = "BuildLaser";
                }
            });
        }
        if (auto* Build{CoreUObject::Cast<Engine::UButton>(FindWidget("PoolBuildButton"))}) {
            Build->GetOnClicked().Add([this]() {
                if (mPoolBuildEnabled) {
                    mPendingAction = "BuildPool";
                }
            });
        }

        if (auto* Action{CoreUObject::Cast<Engine::UButton>(FindWidget("BuildingAction"))}) {
            Action->GetOnClicked().Add([this]() {
                if (mActionEnabled) {
                    mPendingAction = "Building";
                }
            });
        }
        for (const auto* Name : {"AttackMove", "Stop"}) {
            if (auto* Button{CoreUObject::Cast<Engine::UButton>(FindWidget(Name))}) {
                Button->GetOnClicked().Add([this, Name]() {
                    if (mUnitActionsVisible) {
                        mPendingAction = Name;
                    }
                });
            }
        }
        for (const auto* Name : {"UnitCard1", "UnitCard2", "UnitCard3", "TypeFilter1", "TypeFilter2", "TypeFilter3"}) {
            if (auto* Button{CoreUObject::Cast<Engine::UButton>(FindWidget(Name))}) {
                if (Name[0] == 'U') {
                    Button->SetHoveredColor({1.0f, 0.87f, 0.60f, 1.0f});
                    Button->SetPressedColor({0.98f, 0.66f, 0.25f, 1.0f});
                }
                Button->GetOnClicked().Add([this, Name]() {
                    if (mPressedCardUnit.IsValid()) {
                        const auto* Action{Name[0] == 'T' ? "SelectType/" : "SelectUnit/"};
                        mPendingAction = Action + mPressedCardUnit.GetGuid().ToString();
                    }
                });
            }
        }
        if (auto* Button{CoreUObject::Cast<Engine::UButton>(FindWidget("CardPage"))}) {
            Button->GetOnClicked().Add([this]() { mPendingAction = "CardPage"; });
        }
        RefreshSelection();
    }

    Engine::UWidget* ATDBattlefieldHUD::FindWidget(const Core::FString& Name) const {
        if (const auto* Panel{mRootPanel.Get()}) {
            for (const auto& Child : Panel->GetChildren()) {
                if (Child->GetName() == Name) {
                    return Child.get();
                }
            }
        }
        return nullptr;
    }

    void ATDBattlefieldHUD::SetWidgetText(const Core::FString& Name, const Core::FString& Text) {
        auto* Widget{FindWidget(Name)};
        if (Widget == nullptr) {
            return;
        }
        auto* Button{CoreUObject::Cast<Engine::UButton>(Widget)};
        if (auto* Label{CoreUObject::Cast<Engine::UTextBlock>(Button != nullptr ? Button->GetContent() : Widget)}) {
            Label->SetText(Text);
        }
        using Engine::ESlateVisibility;
        Widget->SetVisibility(Text.empty() ? ESlateVisibility::Collapsed
            : (Button != nullptr ? ESlateVisibility::Visible : ESlateVisibility::HitTestInvisible));
    }

    bool ATDBattlefieldHUD::SetUpgradeInfo(const Core::FString& Text) {
        mUpgradeInfo = Text;
        SetWidgetText("UpgradeInfo", Text);
        RefreshSelection();
        return true;
    }

    bool ATDBattlefieldHUD::SetInputTrace(const Core::FString& Text) {
        mInputTrace = Text;
        SetWidgetText("InputTrace", Text);
        if (auto* Panel{FindWidget("TracePanel")}) {
            Panel->SetVisibility(Text.empty() ? Engine::ESlateVisibility::Collapsed : Engine::ESlateVisibility::HitTestInvisible);
        }
        return true;
    }

    bool ATDBattlefieldHUD::SetResultTitle(const Core::FString& Text) {
        mResultTitle = Text;
        SetWidgetText("ResultTitle", Text);
        if (auto* Button{FindWidget("RestartButton")}) {
            Button->SetVisibility(Text.empty() ? Engine::ESlateVisibility::Collapsed : Engine::ESlateVisibility::Visible);
        }
        if (auto* Panel{FindWidget("ResultPanel")}) {
            Panel->SetVisibility(Text.empty() ? Engine::ESlateVisibility::Collapsed : Engine::ESlateVisibility::HitTestInvisible);
        }
        return true;
    }

    bool ATDBattlefieldHUD::SetResultReason(const Core::FString& Text) {
        mResultReason = Text;
        SetWidgetText("ResultReason", Text);
        return true;
    }

    bool ATDBattlefieldHUD::SetStatusInfo(const Core::FString& Text) {
        mStatusInfo = Text;
        SetWidgetText("BattleStatus", Text);
        return true;
    }

    void ATDBattlefieldHUD::ShowDecoration(const Core::FString& Name, bool Visible) {
        if (auto* Widget{FindWidget(Name)}) {
            Widget->SetVisibility(Visible ? Engine::ESlateVisibility::HitTestInvisible : Engine::ESlateVisibility::Collapsed);
        }
    }

    bool ATDBattlefieldHUD::SetGoldText(const Core::FString& Text) {
        mGoldText = Text;
        SetWidgetText("GoldAmount", Text);
        ShowDecoration("GoldIcon", !Text.empty());
        return true;
    }

    bool ATDBattlefieldHUD::SetBuildPrice(const Core::FString& Text) {
        mBuildPrice = Text;
        SetWidgetText("BuildPrice", Text);
        ShowDecoration("BuildCoin", !Text.empty());
        if (auto* Caption{CoreUObject::Cast<Engine::UTextBlock>(FindWidget("BuildCaption"))}) {
            Caption->SetVerticalAlignment(Text.empty() ? Engine::EWidgetVerticalAlignment::Center : Engine::EWidgetVerticalAlignment::Top);
        }
        return true;
    }

    bool ATDBattlefieldHUD::SetActionPrice(const Core::FString& Text) {
        mActionPrice = Text;
        SetWidgetText("ActionPrice", Text);
        ShowDecoration("ActionCoin", !Text.empty());
        return true;
    }

    bool ATDBattlefieldHUD::SetActionIcon(const Core::FString& Name) {
        if (mActionIcon != Name && mHoveredCommand.Get() == mCommandButtons[2].Get()) {
            mHoverSeconds = 0.0f;
        }
        mActionIcon = Name;
        ShowDecoration("InfantryActionIcon", Name == "Infantry");
        ShowDecoration("UpgradeActionIcon", Name == "Upgrade");
        return true;
    }

    bool ATDBattlefieldHUD::SetTowerSelected(bool Selected) {
        mTowerSelected = Selected;
        ShowDecoration("SelectedTowerIcon", Selected);
        return true;
    }

    bool ATDBattlefieldHUD::SetNotice(const Core::FString& Text) {
        mNotice = Text;
        SetWidgetText("ActionNotice", Text);
        if (auto* Panel{mNoticePanel.Get()}) {
            Panel->SetVisibility(Text.empty() ? Engine::ESlateVisibility::Collapsed : Engine::ESlateVisibility::HitTestInvisible);
        }
        return true;
    }

    bool ATDBattlefieldHUD::SetBuildInfo(const Core::FString& Text) {
        mBuildInfo = Text;
        SetWidgetText("BuildButton", Text);
        SetWidgetText("BuildCaption", Text);
        ShowDecoration("TowerIcon", !Text.empty());
        return true;
    }

    bool ATDBattlefieldHUD::SetActionInfo(const Core::FString& Text) {
        mActionInfo = Text;
        SetWidgetText("BuildingAction", Text);
        SetWidgetText("ActionCaption", Text.substr(0, Text.find('\n')));
        return true;
    }

    bool ATDBattlefieldHUD::SetBuildEnabled(bool Enabled) {
        mBuildEnabled = Enabled;
        for (const auto* Name : {"BuildButton", "BuildCaption", "TowerIcon", "BuildCoin", "BuildPrice"}) {
            if (auto* Widget{FindWidget(Name)}) {
                Widget->SetRenderOpacity(Enabled ? 1.0f : 0.76f);
            }
        }
        return true;
    }

    bool ATDBattlefieldHUD::SetHealBuildInfo(const Core::FString& Text) {
        mHealBuildInfo = Text;
        SetWidgetText("HealBuildButton", Text);
        SetWidgetText("HealBuildCaption", Text);
        ShowDecoration("HealTowerIcon", !Text.empty());
        return true;
    }

    bool ATDBattlefieldHUD::SetHealBuildPrice(const Core::FString& Text) {
        mHealBuildPrice = Text;
        SetWidgetText("HealBuildPrice", Text);
        ShowDecoration("HealBuildCoin", !Text.empty());
        if (auto* Caption{CoreUObject::Cast<Engine::UTextBlock>(FindWidget("HealBuildCaption"))}) {
            Caption->SetVerticalAlignment(Text.empty() ? Engine::EWidgetVerticalAlignment::Center : Engine::EWidgetVerticalAlignment::Top);
        }
        return true;
    }

    bool ATDBattlefieldHUD::SetHealBuildEnabled(bool Enabled) {
        mHealBuildEnabled = Enabled;
        for (const auto* Name : {"HealBuildButton", "HealBuildCaption", "HealTowerIcon", "HealBuildCoin", "HealBuildPrice"}) {
            if (auto* Widget{FindWidget(Name)}) {
                Widget->SetRenderOpacity(Enabled ? 1.0f : 0.76f);
            }
        }
        return true;
    }

    bool ATDBattlefieldHUD::SetDroneBuildInfo(const Core::FString& Text) {
        mDroneBuildInfo = Text;
        SetWidgetText("DroneBuildButton", Text);
        SetWidgetText("DroneBuildCaption", Text);
        ShowDecoration("DroneTowerIcon", !Text.empty());
        return true;
    }

    bool ATDBattlefieldHUD::SetDroneBuildPrice(const Core::FString& Text) {
        mDroneBuildPrice = Text;
        SetWidgetText("DroneBuildPrice", Text);
        ShowDecoration("DroneBuildCoin", !Text.empty());
        if (auto* Caption{CoreUObject::Cast<Engine::UTextBlock>(FindWidget("DroneBuildCaption"))}) {
            Caption->SetVerticalAlignment(Text.empty() ? Engine::EWidgetVerticalAlignment::Center : Engine::EWidgetVerticalAlignment::Top);
        }
        return true;
    }

    bool ATDBattlefieldHUD::SetDroneBuildEnabled(bool Enabled) {
        mDroneBuildEnabled = Enabled;
        for (const auto* Name : {"DroneBuildButton", "DroneBuildCaption", "DroneTowerIcon", "DroneBuildCoin", "DroneBuildPrice"}) {
            if (auto* Widget{FindWidget(Name)}) {
                Widget->SetRenderOpacity(Enabled ? 1.0f : 0.76f);
            }
        }
        return true;
    }

    bool ATDBattlefieldHUD::SetLaserBuildInfo(const Core::FString& Text) {
        mLaserBuildInfo = Text;
        SetWidgetText("LaserBuildButton", Text);
        SetWidgetText("LaserBuildCaption", Text);
        ShowDecoration("LaserTowerIcon", !Text.empty());
        return true;
    }

    bool ATDBattlefieldHUD::SetLaserBuildPrice(const Core::FString& Text) {
        mLaserBuildPrice = Text;
        SetWidgetText("LaserBuildPrice", Text);
        ShowDecoration("LaserBuildCoin", !Text.empty());
        if (auto* Caption{CoreUObject::Cast<Engine::UTextBlock>(FindWidget("LaserBuildCaption"))}) {
            Caption->SetVerticalAlignment(Text.empty() ? Engine::EWidgetVerticalAlignment::Center : Engine::EWidgetVerticalAlignment::Top);
        }
        return true;
    }

    bool ATDBattlefieldHUD::SetLaserBuildEnabled(bool Enabled) {
        mLaserBuildEnabled = Enabled;
        for (const auto* Name : {"LaserBuildButton", "LaserBuildCaption", "LaserTowerIcon", "LaserBuildCoin", "LaserBuildPrice"}) {
            if (auto* Widget{FindWidget(Name)}) {
                Widget->SetRenderOpacity(Enabled ? 1.0f : 0.76f);
            }
        }
        return true;
    }

    bool ATDBattlefieldHUD::SetPoolBuildInfo(const Core::FString& Text) {
        mPoolBuildInfo = Text;
        SetWidgetText("PoolBuildButton", Text);
        SetWidgetText("PoolBuildCaption", Text);
        ShowDecoration("PoolTowerIcon", !Text.empty());
        return true;
    }

    bool ATDBattlefieldHUD::SetPoolBuildPrice(const Core::FString& Text) {
        mPoolBuildPrice = Text;
        SetWidgetText("PoolBuildPrice", Text);
        ShowDecoration("PoolBuildCoin", !Text.empty());
        if (auto* Caption{CoreUObject::Cast<Engine::UTextBlock>(FindWidget("PoolBuildCaption"))}) {
            Caption->SetVerticalAlignment(Text.empty() ? Engine::EWidgetVerticalAlignment::Center : Engine::EWidgetVerticalAlignment::Top);
        }
        return true;
    }

    bool ATDBattlefieldHUD::SetPoolBuildEnabled(bool Enabled) {
        mPoolBuildEnabled = Enabled;
        for (const auto* Name : {"PoolBuildButton", "PoolBuildCaption", "PoolTowerIcon", "PoolBuildCoin", "PoolBuildPrice"}) {
            if (auto* Widget{FindWidget(Name)}) {
                Widget->SetRenderOpacity(Enabled ? 1.0f : 0.76f);
            }
        }
        return true;
    }

    bool ATDBattlefieldHUD::SetActionEnabled(bool Enabled) {
        mActionEnabled = Enabled;
        for (const auto* Name : {"BuildingAction", "ActionCaption", "InfantryActionIcon", "UpgradeActionIcon", "ActionCoin", "ActionPrice"}) {
            if (auto* Widget{FindWidget(Name)}) {
                Widget->SetRenderOpacity(Enabled ? 1.0f : 0.76f);
            }
        }
        return true;
    }

    bool ATDBattlefieldHUD::SetUnitActionsVisible(bool Visible) {
        mUnitActionsVisible = Visible;
        using Engine::ESlateVisibility;
        for (const auto* Name : {"AttackMove", "Stop"}) {
            if (auto* Button{FindWidget(Name)}) {
                Button->SetVisibility(Visible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
            }
        }
        for (const auto* Name : {"AttackMoveIcon", "StopIcon", "AttackMoveKey", "StopKey"}) {
            ShowDecoration(Name, Visible);
        }
        return true;
    }

    bool ATDBattlefieldHUD::SetBuildingInfo(const Core::FString& Text) {
        mBuildingInfo = Text;
        RefreshSelection();
        return true;
    }

    bool ATDBattlefieldHUD::SetProductionInfo(const Core::FString& Text) {
        mProductionInfo = Text;
        SetWidgetText("ProductionInfo", Text);
        ShowDecoration("QueueInfantryIcon", !Text.empty());
        if (auto* Panel{mProductionPanel.Get()}) {
            Panel->SetVisibility(Text.empty() ? Engine::ESlateVisibility::Collapsed : Engine::ESlateVisibility::HitTestInvisible);
        }
        return true;
    }

    bool ATDBattlefieldHUD::SetWaitingInfo(const Core::FString& Text) {
        mWaitingInfo = Text;
        SetWidgetText("WaitingInfo", Text);
        ShowDecoration("WaitingInfantryIcon", !Text.empty());
        return true;
    }

    bool ATDBattlefieldHUD::SetProductionProgress(float Progress) {
        auto* Bar{mProductionBar.Get()};
        if (Bar == nullptr) {
            return false;
        }
        mProductionProgress = Progress;
        Bar->SetVisibility(Progress < 0 ? Engine::ESlateVisibility::Collapsed : Engine::ESlateVisibility::HitTestInvisible);
        return Bar->SetPercentImmediate(Progress);
    }

    bool ATDBattlefieldHUD::SetSelectionInfo(const Core::FString& Text) {
        mSelectionInfo = Text;
        RefreshSelection();
        return true;
    }

    bool ATDBattlefieldHUD::SetCardPage(const Core::FString& Text) {
        mCardPage = Text;
        SetWidgetText("CardPage", Text);
        return true;
    }

    bool ATDBattlefieldHUD::SetTypeFilter1(const Core::FString& Text) {
        mTypeFilter1 = Text;
        SetWidgetText("TypeFilter1", Text);
        RefreshSelection();
        return true;
    }

    bool ATDBattlefieldHUD::SetTypeFilter2(const Core::FString& Text) {
        mTypeFilter2 = Text;
        SetWidgetText("TypeFilter2", Text);
        return true;
    }

    bool ATDBattlefieldHUD::SetTypeFilter3(const Core::FString& Text) {
        mTypeFilter3 = Text;
        SetWidgetText("TypeFilter3", Text);
        return true;
    }

    bool ATDBattlefieldHUD::SetUnitCard1(const CoreUObject::TObjectRef<Engine::AActor>& Unit) {
        mUnitCard1 = Unit;
        const bool Updated{RefreshUnitCard("UnitCard1", Unit)};
        if (auto* Portrait{mSelectionPortrait.Get()}) {
            const auto* Card{CoreUObject::Cast<Engine::UImage>(FindWidget("UnitCard1Portrait"))};
            Portrait->SetTexture(Card && Card->IsRendered() ? Card->GetTexture() : nullptr);
            ShowDecoration("SelectionPortrait", Portrait->GetTexture() != nullptr);
        }
        return Updated;
    }

    bool ATDBattlefieldHUD::SetUnitCard2(const CoreUObject::TObjectRef<Engine::AActor>& Unit) {
        mUnitCard2 = Unit;
        return RefreshUnitCard("UnitCard2", Unit);
    }

    bool ATDBattlefieldHUD::SetUnitCard3(const CoreUObject::TObjectRef<Engine::AActor>& Unit) {
        mUnitCard3 = Unit;
        return RefreshUnitCard("UnitCard3", Unit);
    }

    bool ATDBattlefieldHUD::RefreshUnitCard(const Core::FString& Name, const CoreUObject::TObjectRef<Engine::AActor>& Unit) {
        using Engine::ESlateVisibility;
        auto* Button{FindWidget(Name)};
        auto* Bar{CoreUObject::Cast<Engine::UProgressBar>(FindWidget(Name + "Health"))};
        if (!Button || !Bar) {
            return false;
        }

        auto* Actor{Unit.Get()};
        const auto* Health{Combat::FindHealth(Actor)};
        const UCommandableComponent* Command{};
        if (Actor != nullptr && Health != nullptr) {
            for (const auto& Component : Actor->GetComponents()) {
                Command = CoreUObject::Cast<UCommandableComponent>(Component.get());
                if (Command != nullptr) {
                    break;
                }
            }
        }

        const bool Visible{Command != nullptr && Command->IsSelected() && !Health->IsDead()};
        Button->SetVisibility(Visible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
        SetWidgetText(Name + "Label", Visible ? Command->GetUnitName() : "");
        Bar->SetVisibility(Visible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        if (Visible) {
            Bar->SetPercentImmediate(Health->GetMaxHP() > 0 ? Health->GetHP() / Health->GetMaxHP() : 0.0f);
        }
        auto* Icon{CoreUObject::Cast<Engine::UImage>(FindWidget(Name + "Portrait"))};
        if (Visible && Icon) {
            auto* Assets{GetWorld()->GetAssets()};
            const auto& Path{Command->GetHudIconPath()};
            Core::FString Error;
            Icon->SetTexture(Assets && !Path.empty() ? Assets->LoadTexture(Core::FilePath::FromUtf8(Path), Error) : nullptr);
        }
        const bool HasPortrait{Icon != nullptr && Icon->GetTexture() != nullptr};
        if (Icon != nullptr) {
            Icon->SetVisibility(Visible && HasPortrait ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        }
        if (auto* Label{CoreUObject::Cast<Engine::UTextBlock>(FindWidget(Name + "Label"))}) {
            Label->SetVerticalAlignment(HasPortrait ? Engine::EWidgetVerticalAlignment::Bottom : Engine::EWidgetVerticalAlignment::Center);
        }
        return true;
    }

    void ATDBattlefieldHUD::RefreshSelection() {
        const auto& Text{mBuildingInfo.empty() ? mSelectionInfo : mBuildingInfo};
        using Engine::ESlateVisibility;
        const auto Visibility{Text.empty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible};
        const bool TitleOnly{!mBuildingInfo.empty() && mUpgradeInfo.empty()};
        if (auto* Label{mSelectionLabel.Get()}) {
            Label->SetText(Text);
            Label->SetVisibility(mTypeFilter1.empty() ? Visibility : ESlateVisibility::Collapsed);
            const auto& Slot{Label->GetAnchorData()};
            Label->SetOffsets(Slot.mOffsetLeft, TitleOnly ? -14.0f : -66.0f, Slot.mOffsetRight, Slot.mOffsetBottom);
        }
        if (auto* Panel{mSelectionPanel.Get()}) {
            Panel->SetVisibility(Visibility);
            const auto& Slot{Panel->GetAnchorData()};
            Panel->SetOffsets(Slot.mOffsetLeft, Slot.mOffsetTop, Slot.mOffsetRight, TitleOnly ? 40.0f : 92.0f);
        }
    }

    bool ATDBattlefieldHUD::IsOverInfoPanel(const FVector2& Position, const FVector2& ViewportSize) const {
        if (!IsHUDVisible()) {
            return false;
        }

        const Engine::FWidgetRect Viewport{0, 0, ViewportSize.x, ViewportSize.y};
        for (auto* Panel : {mConsole.Get(), mCommandDeck.Get(), mSelectionPanel.Get(), mMinimapFrame.Get(),
                            mStatusPanel.Get(), mProductionPanel.Get(), mNoticePanel.Get()}) {
            if (Panel != nullptr && Panel->IsRendered() && Panel->ComputeRect(Viewport).Contains(Position.x, Position.y)) {
                return true;
            }
        }
        return false;
    }

    Engine::FWidgetRect ATDBattlefieldHUD::GetMinimapRect(const FVector2& ViewportSize) const {
        const auto* Slot{mMinimapSlot.Get()};
        if (!IsHUDVisible() || !Slot || !Slot->IsRendered() || mMinimapBounds.z <= mMinimapBounds.x || mMinimapBounds.w <= mMinimapBounds.y) {
            return {};
        }

        // 배경, 표식, 클릭이 같은 UV로 정사각 슬롯 전체를 사용합니다.
        return Slot->ComputeRect({0, 0, ViewportSize.x, ViewportSize.y});
    }

    FVector2 ATDBattlefieldHUD::WorldToMap(const FVector2& WorldXY) const {
        return {(WorldXY.y - mMinimapBounds.y) / (mMinimapBounds.w - mMinimapBounds.y),
                (mMinimapBounds.z - WorldXY.x) / (mMinimapBounds.z - mMinimapBounds.x)};
    }

    bool ATDBattlefieldHUD::SetMinimapBounds(const FVector4& Bounds) {
        mMinimapBounds = Bounds;
        mMinimapTerrain.reset();
        mMinimapImage = nullptr;
        mFootprintView.reset();
        mMapTiles.clear();
        const float SpanX{Bounds.z - Bounds.x}, SpanY{Bounds.w - Bounds.y};
        if (!GetWorld() || SpanX <= 0 || SpanY <= 0) {
            return true;
        }

        // 모든 미니맵의 위는 전방(+X), 오른쪽은 +Y입니다. 클릭과 시야 윤곽도 이 축을 씁니다.
        const auto Scene{Core::FilePath::FromUtf8(GetWorld()->GetScenePath())};
        if (auto* Assets{GetWorld()->GetAssets()}; Assets && !Scene.empty()) {
            auto Name{Scene.filename()};
            Name.replace_extension(".png");
            Core::FString Error;
            mMinimapImage = Assets->LoadTexture(std::filesystem::path{"UI/Minimaps"} / Name, Error);
        }
        if (mMinimapImage.Get()) {
            for (const auto* Level : GetWorld()->GetActiveLevels()) {
                for (const auto& Actor : Level->GetActors()) {
                    if (!Actor->IsVisible() || Actor->IsPendingDestroy()) {
                        continue;
                    }
                    for (const auto& Component : Actor->GetComponents()) {
                        auto* Tile{CoreUObject::Cast<Engine::ULandscapeComponent>(Component.get())};
                        if (Tile && !Tile->IsHiddenInGame()) {
                            mMapTiles.push_back(CoreUObject::MakeObjectRef(Tile));
                        }
                    }
                }
            }
            return true;
        }

        // 별도 배경이 없는 전장은 기존 방식으로 표시합니다.
        // 미니맵의 긴 변을 기준으로 지형을 한 번 굽고, 프레임마다 같은 텍스처를 사용합니다.
        const float Scale{128.0f / std::max(SpanX, SpanY)};
        const int Width{std::max(1, static_cast<int>(std::round(SpanY * Scale)))};
        const int Height{std::max(1, static_cast<int>(std::round(SpanX * Scale)))};
        Core::TArray<float> Heights(Width * Height, -std::numeric_limits<float>::max());
        Core::TArray<Uint8> Pixels(Width * Height * 4, 0);
        auto Paint = [&](int X, int Y, float Z, const FVector4& Color) {
            const int Index{Y * Width + X};
            if (Z < Heights[Index]) {
                return;
            }
            Heights[Index] = Z;
            const auto Channel = [](float Value) { return static_cast<Uint8>(45 + 95 * std::clamp(Value, 0.0f, 1.0f)); };
            Pixels[Index * 4] = Channel(Color.x);
            Pixels[Index * 4 + 1] = Channel(Color.y);
            Pixels[Index * 4 + 2] = Channel(Color.z);
            Pixels[Index * 4 + 3] = 255;
        };
        auto Project = [&](const FVector& P) {
            return FVector{(P.y - Bounds.y) * Width / SpanY, (Bounds.z - P.x) * Height / SpanX, P.z};
        };
        auto Rasterize = [&](const FVector& A, const FVector& B, const FVector& C, const FVector4& Color) {
            const float Area{(B.x - A.x) * (C.y - A.y) - (B.y - A.y) * (C.x - A.x)};
            if (std::abs(Area) < 0.000001f) {
                return;
            }
            const float Left{std::min({A.x, B.x, C.x})}, Right{std::max({A.x, B.x, C.x})};
            const float Top{std::min({A.y, B.y, C.y})}, Bottom{std::max({A.y, B.y, C.y})};
            for (int Y = static_cast<int>(std::max(0.0f, Top)); Y < std::min(float(Height), Bottom); ++Y) {
                for (int X = static_cast<int>(std::max(0.0f, Left)); X < std::min(float(Width), Right); ++X) {
                    // 한 픽셀보다 얇은 전장 선도 삼각형 경계 안에서 표본을 잡습니다.
                    const float PX{std::clamp(X + 0.5f, Left, Right) - A.x};
                    const float PY{std::clamp(Y + 0.5f, Top, Bottom) - A.y};
                    const float U{(PX * (C.y - A.y) - PY * (C.x - A.x)) / Area};
                    const float V{((B.x - A.x) * PY - (B.y - A.y) * PX) / Area};
                    if (U >= 0 && V >= 0 && U + V <= 1) {
                        Paint(X, Y, A.z + U * (B.z - A.z) + V * (C.z - A.z), Color);
                    }
                }
            }
        };

        for (const auto* Level : GetWorld()->GetActiveLevels()) {
            for (const auto& Actor : Level->GetActors()) {
                if (!Actor->IsVisible() || Actor->IsPendingDestroy() || Combat::FindHealth(Actor.get())) {
                    continue;
                }
                for (const auto& Component : Actor->GetComponents()) {
                    if (const auto* Tile{CoreUObject::Cast<Engine::ULandscapeComponent>(Component.get())}) {
                        if (Tile->IsHiddenInGame()) {
                            continue;
                        }
                        const auto Box{Tile->GetWorldBounds()};
                        const auto Low{Project(Box.mMinimum)}, High{Project(Box.mMaximum)};
                        for (int Y = static_cast<int>(std::max(0.0f, High.y)); Y < std::min(float(Height), Low.y); ++Y) {
                            for (int X = static_cast<int>(std::max(0.0f, Low.x)); X < std::min(float(Width), High.x); ++X) {
                                const FVector Origin{Bounds.z - (Y + 0.5f) * SpanX / Height, Bounds.y + (X + 0.5f) * SpanY / Width, Box.mMaximum.z + 1};
                                float Distance{std::numeric_limits<float>::max()};
                                if (Tile->Raycast({Origin, {0, 0, -1}}, Distance)) {
                                    const float Z{Origin.z - Distance};
                                    const float Shade{std::clamp(0.5f + (Z - mMinimapGroundZ) / std::max(SpanX, SpanY), 0.15f, 1.0f)};
                                    Paint(X, Y, Z, {0.65f * Shade, Shade, 0.5f * Shade, 1});
                                }
                            }
                        }
                        continue;
                    }
                    const auto* Mesh{CoreUObject::Cast<Engine::UStaticMeshComponent>(Component.get())};
                    if (!Mesh || Mesh->IsHiddenInGame() || !CoreUObject::Cast<Engine::AStaticMeshActor>(Actor.get())) {
                        continue;
                    }
                    const auto& Data{Mesh->GetMeshData()};
                    const auto& Matrix{Mesh->GetWorldMatrix()};
                    Core::TArray<FVector> Vertices;
                    Vertices.reserve(Data.GetPositions().size());
                    for (const auto& P : Data.GetPositions()) {
                        Vertices.push_back(Project(Matrix.TransformPosition(P)));
                    }
                    const auto* Material{Mesh->GetMaterial()};
                    const auto Color{Material ? Material->GetBaseColor() : FVector4{1, 1, 1, 1}};
                    const auto& Indices{Data.GetIndices()};
                    for (size_t I = 0; I + 2 < Indices.size(); I += 3) {
                        Rasterize(Vertices[Indices[I]], Vertices[Indices[I + 1]], Vertices[Indices[I + 2]], Color);
                    }
                }
            }
        }
        auto Texture{CoreUObject::NewObject<Asset::UTexture2D>()};
        if (Texture && Texture->SetPixels(Width, Height, Asset::ETextureFormat::RGBA8, std::move(Pixels))) {
            mMinimapTerrain = std::move(Texture);
        }
        return true;
    }

    void ATDBattlefieldHUD::DrawMinimap(Engine::FWidgetDrawList& DrawList, const Engine::FSceneView& View) const {
        const auto Rect{GetMinimapRect(View.mSize)};
        if (Rect.mWidth <= 0 || Rect.mHeight <= 0) {
            return;
        }
        const auto Depth{mMinimapSlot.Get()->GetZOrder()};
        DrawList.AddSolidRect(Rect, {0.10f, 0.16f, 0.16f, 1}, Depth);
        if (auto* Image{mMinimapImage.Get() ? mMinimapImage.Get() : mMinimapTerrain.get()}) {
            DrawList.AddTexturedRect(Rect, Image, {0, 0, 1, 1}, {1, 1, 1, 1}, Depth);
        }

        auto ToMinimap = [&](const FVector& WorldPosition) -> FVector2 {
            const auto UV{WorldToMap({WorldPosition.x, WorldPosition.y})};
            return {Rect.mX + UV.x * Rect.mWidth, Rect.mY + UV.y * Rect.mHeight};
        };

        const auto* Mode{ATDGameMode::Get(this)};
        const FVector4 AllyColor{0.49f, 0.87f, 0.58f, 1}, EnemyColor{1.0f, 0.48f, 0.40f, 1};
        if (Mode) {
            for (const auto* Health : Mode->GetCombatants()) {
                const auto* Owner{Health ? Health->GetOwner() : nullptr};
                if (!Owner || Owner->IsPendingDestroy() || Health->IsDead() || Health->GetTeam() == ETeam::Neutral) {
                    continue;
                }
                if (Health == Mode->GetBase(Health->GetTeam()) || Owner == mMinimapAllyBase.Get() || Owner == mMinimapEnemyBase.Get()) {
                    continue;
                }
                const auto Center{ToMinimap(Owner->GetActorLocation())};
                if (!Rect.Contains(Center.x, Center.y)) {
                    continue;
                }
                const auto& Color{Health->GetTeam() == ETeam::Ally ? AllyColor : EnemyColor};
                const auto& Components{Owner->GetComponents()};
                const bool Building{std::any_of(Components.begin(), Components.end(), [](const auto& Item) {
                    return CoreUObject::Cast<UTDBuildingComponent>(Item.get()) != nullptr;
                })};
                if (Building) {
                    const float Left{std::max(Rect.mX, Center.x - 2.5f)}, Top{std::max(Rect.mY, Center.y - 2.5f)};
                    const float Right{std::min(Rect.mX + Rect.mWidth, Center.x + 2.5f)}, Bottom{std::min(Rect.mY + Rect.mHeight, Center.y + 2.5f)};
                    DrawList.AddSolidRect({Left, Top, Right - Left, Bottom - Top}, Color, Depth);
                } else {
                    DrawList.AddLine(Center, Center, 3, Rect, Color, Depth);
                }
            }
        }
        for (const ETeam Team : {ETeam::Ally, ETeam::Enemy}) {
            const bool Allied{Team == ETeam::Ally};
            const auto* Health{Mode ? Mode->GetBase(Team) : nullptr};
            if (!Health) {
                Health = Combat::FindHealth(Allied ? mMinimapAllyBase.Get() : mMinimapEnemyBase.Get());
            }
            const auto* Base{Health ? Health->GetOwner() : nullptr};
            if (!Base || Base->IsPendingDestroy() || Health->IsDead()) {
                continue;
            }

            const FVector2 Center{ToMinimap(Base->GetActorLocation())};
            const auto& Color{Allied ? AllyColor : EnemyColor};
            const FVector2 Square[]{{-4, -4}, {4, -4}, {4, 4}, {-4, 4}};
            const FVector2 Diamond[]{{0, -5}, {5, 0}, {0, 5}, {-5, 0}};
            const auto& Corners{Allied ? Square : Diamond};
            for (int Edge = 0; Edge < 4; ++Edge) {
                DrawList.AddLine(Center + Corners[Edge], Center + Corners[(Edge + 1) % 4], 2, Rect, Color, Depth);
            }
        }

        const FVector2 Pixels[]{{0, 0}, {View.mSize.x, 0}, View.mSize, {0, View.mSize.y}};
        std::array<FVector2, 8> Footprint{};
        size_t Count{};
        if (!mFootprintView || *mFootprintView != View.mViewProjection) {
            size_t Corner{};
            for (const auto& Pixel : Pixels) {
                FRay Ray;
                if (!View.Deproject(Pixel, Ray) || Ray.mDirection.z >= -0.0001f) {
                    return;
                }
                float Distance{std::numeric_limits<float>::max()};
                for (const auto& Ref : mMapTiles) {
                    float Hit{Distance};
                    if (const auto* Tile{Ref.Get()}; Tile && Tile->Raycast(Ray, Hit)) {
                        Distance = std::min(Distance, Hit);
                    }
                }
                if (Distance == std::numeric_limits<float>::max()) {
                    Distance = (mMinimapGroundZ - Ray.mOrigin.z) / Ray.mDirection.z;
                }
                if (Distance < 0) {
                    return;
                }
                const FVector Ground{Ray.mOrigin + Ray.mDirection * Distance};
                mFootprintWorld[Corner++] = Ground;
            }
            mFootprintView = View.mViewProjection;
        }
        for (const auto& Ground : mFootprintWorld) {
            Footprint[Count++] = ToMinimap(Ground);
        }

        const FVector4 Outline{0.85f, 0.94f, 0.88f, 1};
        // 카메라가 맵 끝을 넘으면 전장과 겹치는 시야의 둘레를 표시합니다.
        auto Clip = [&](auto SignedDistance) {
            if (Count == 0) {
                return;
            }
            std::array<FVector2, 8> Clipped{};
            size_t Written{};
            FVector2 Previous{Footprint[Count - 1]};
            float From{SignedDistance(Previous)};
            for (size_t I = 0; I < Count; ++I) {
                const auto Current{Footprint[I]};
                const float To{SignedDistance(Current)};
                if ((From < 0 && To > 0) || (From > 0 && To < 0)) {
                    Clipped[Written++] = Previous + (Current - Previous) * (From / (From - To));
                }
                if (To >= 0) {
                    Clipped[Written++] = Current;
                }
                Previous = Current;
                From = To;
            }
            Footprint = Clipped;
            Count = Written;
        };
        Clip([&](FVector2 P) { return P.x - Rect.mX; });
        Clip([&](FVector2 P) { return Rect.mX + Rect.mWidth - P.x; });
        Clip([&](FVector2 P) { return P.y - Rect.mY; });
        Clip([&](FVector2 P) { return Rect.mY + Rect.mHeight - P.y; });
        for (size_t I = 0; I < Count; ++I) {
            DrawList.AddLine(Footprint[I], Footprint[(I + 1) % Count], 1.5f, Rect, Outline, Depth);
        }
    }

    void ATDBattlefieldHUD::SetMinimapTarget(const FVector2& Position, const Engine::FWidgetRect& Rect) {
        mMinimapU = std::clamp((Position.x - Rect.mX) / Rect.mWidth, 0.0f, 1.0f);
        mMinimapV = std::clamp((Position.y - Rect.mY) / Rect.mHeight, 0.0f, 1.0f);
    }

    void ATDBattlefieldHUD::Tick(float DeltaTime) {
        Engine::AGameHUD::Tick(DeltaTime);
        const auto* Deck{mCommandDeck.Get()};
        float Top{Deck ? Deck->ComputeRect({}).mY : -8.0f};
        auto Stack = [&](Engine::UImage* Panel, std::initializer_list<const char*> Children) {
            if (!Panel || !Panel->IsRendered()) {
                return;
            }
            const float Bottom{Top - 4.0f};
            const auto Slot{Panel->GetAnchorData()};
            const float Delta{Bottom - Slot.mOffsetTop};
            if (Delta != 0) {
                Panel->SetOffsets(Slot.mOffsetLeft, Bottom, Slot.mOffsetRight, Slot.mOffsetBottom);
                for (const char* Name : Children) {
                    if (auto* Child{FindWidget(Name)}) {
                        const auto& Insets{Child->GetAnchorData()};
                        Child->SetOffsets(Insets.mOffsetLeft, Insets.mOffsetTop + Delta, Insets.mOffsetRight, Insets.mOffsetBottom);
                    }
                }
            }
            Top = Bottom - Slot.mOffsetBottom;
        };
        Stack(mProductionPanel.Get(), {"ProductionInfo", "WaitingInfo", "QueueInfantryIcon", "WaitingInfantryIcon", "ProductionBar"});
        Stack(mNoticePanel.Get(), {"ActionNotice"});
        const auto* Button{mHoveredCommand.Get()};
        if (Button && Button->IsRendered() && !Button->IsPressed()) {
            mHoverSeconds += DeltaTime;
        } else {
            mHoverSeconds = 0.0f;
        }
    }

    void ATDBattlefieldHUD::DrawCommandTooltip(Engine::FWidgetDrawList& DrawList, const FVector2& ViewportSize) const {
        const auto* Button{mHoveredCommand.Get()};
        if (!Button || !Button->IsRendered() || Button->IsPressed() || mHoverSeconds < 0.25f) {
            return;
        }

        Core::FString Title, Detail, Key;
        if (Button == mCommandButtons[0].Get()) {
            Title = "공격 이동";
            Detail = "목적지로 이동하며 만난 적을 공격합니다.";
            Key = "A";
        } else if (Button == mCommandButtons[1].Get()) {
            Title = "정지";
            Detail = "선택한 부대의 현재 명령을 중단합니다.";
            Key = "S";
        } else if (Button == mCommandButtons[2].Get()) {
            const auto Line{mActionInfo.find('\n')};
            Title = mActionInfo.substr(0, Line);
            Detail = mActionIcon == "Upgrade" ? "선택한 타워를 강화합니다." : "아군 본진에서 훈련합니다.";
            if (Line != Core::FString::npos) {
                Detail += "  " + mActionInfo.substr(Line + 1);
            }
            if (!mActionEnabled) {
                Detail = "골드가 부족합니다.";
            }
        } else if (Button == mCommandButtons[4].Get()) {
            Title = mHealBuildInfo;
            Detail = mHealBuildEnabled ? "주변 아군 유닛·타워를 치유합니다." : "골드가 부족합니다.";
        } else if (Button == mCommandButtons[5].Get()) {
            Title = mDroneBuildInfo;
            Detail = mDroneBuildEnabled ? "다가온 적에게 자폭 벌레를 보내 범위 피해를 줍니다." : "골드가 부족합니다.";
        } else if (Button == mCommandButtons[6].Get()) {
            Title = mLaserBuildInfo;
            Detail = mLaserBuildEnabled ? "적을 레이저로 따라가며 지집니다. 오래 지질수록 세집니다." : "골드가 부족합니다.";
        } else if (Button == mCommandButtons[7].Get()) {
            Title = mPoolBuildInfo;
            Detail = mPoolBuildEnabled ? "적이 모인 자리에 보라 장판을 깝니다. 장판 위 적은 계속 피해를 입고, 체력이 적을수록 더 아픕니다." : "골드가 부족합니다.";
        } else {
            Title = mBuildInfo;
            Detail = mBuildEnabled ? "지면에 설치합니다. 우클릭하면 취소합니다." : "골드가 부족합니다.";
        }

        const Engine::FWidgetRect Viewport{0, 0, ViewportSize.x, ViewportSize.y};
        const auto Rect{Button->ComputeRect(Viewport)};
        // 버튼의 오른쪽 끝에 맞추되, 명령판 위에 열린 대기열과 알림도 비워 둡니다.
        float Top{Rect.mY};
        for (const auto* Panel : {mCommandDeck.Get(), mProductionPanel.Get(), mNoticePanel.Get()}) {
            if (Panel && Panel->IsRendered()) {
                Top = std::min(Top, Panel->ComputeRect(Viewport).mY);
            }
        }
        constexpr float Width{264.0f}, Height{62.0f}, Gap{6.0f};
        const float X{std::max(Gap, Rect.mX + Rect.mWidth - Width)};
        const float Y{std::max(Gap, Top - Gap - Height)};
        constexpr int Layer{20};
        DrawList.AddSolidRect({X, Y, Width, Height}, {0.46f, 0.51f, 0.49f, 1.0f}, Layer);
        DrawList.AddSolidRect({X + 1, Y + 1, Width - 2, Height - 2}, {0.075f, 0.105f, 0.115f, 1.0f}, Layer);
        using H = Engine::EWidgetHorizontalAlignment;
        using V = Engine::EWidgetVerticalAlignment;
        DrawList.AddText({X + 12, Y + 7, Width - 52, 21}, Title, 16, {0.98f, 0.96f, 0.89f, 1}, H::Left, V::Center, Layer);
        DrawList.AddText({X + 12, Y + 31, Width - 24, 23}, Detail, 14, {0.86f, 0.89f, 0.88f, 1}, H::Left, V::Center, Layer);
        if (!Key.empty()) {
            const Engine::FWidgetRect KeyRect{X + Width - 32, Y + 8, 20, 18};
            DrawList.AddSolidRect(KeyRect, {0.20f, 0.26f, 0.27f, 1}, Layer);
            DrawList.AddText(KeyRect, Key, 13, {0.92f, 0.93f, 0.89f, 1}, H::Center, V::Center, Layer);
        }
    }

    bool ATDBattlefieldHUD::HandlePointerMove(const FVector2& Pixel, const FVector2& PixelSize) {
        const float Scale{GetHUDScale(PixelSize)};
        const FVector2 Position{Pixel / Scale}, ViewportSize{PixelSize / Scale};
        if (mDraggingMinimap) {
            const auto Rect{GetMinimapRect(ViewportSize)};
            // 창 밖이거나 포커스를 잃으면 마지막으로 받은 위치를 유지합니다.
            if (Rect.mWidth > 0 && Rect.mHeight > 0 && Position.x >= 0 && Position.y >= 0 && mResultTitle.empty()) {
                SetMinimapTarget(Position, Rect);
            }
            return true;
        }
        const bool Handled{Engine::AGameHUD::HandlePointerMove(Position, ViewportSize)};
        Engine::UButton* Hovered{};
        for (const auto& Ref : mCommandButtons) {
            if (auto* Button{Ref.Get()}; Button && Button->IsRendered() && Button->IsHovered()) {
                Hovered = Button;
                break;
            }
        }
        if (mHoveredCommand.Get() != Hovered) {
            mHoveredCommand = CoreUObject::MakeObjectRef(Hovered);
            mHoverSeconds = 0.0f;
        }
        return Handled || IsOverInfoPanel(Position, ViewportSize);
    }

    bool ATDBattlefieldHUD::HandlePointerDown(const FVector2& Pixel, const FVector2& PixelSize) {
        const float Scale{GetHUDScale(PixelSize)};
        const FVector2 Position{Pixel / Scale}, ViewportSize{PixelSize / Scale};
        mPressedCardUnit.Reset();
        if (Engine::AGameHUD::HandlePointerDown(Position, ViewportSize)) {
            // 누르는 동안 칸이 재배치돼도 다른 유닛에 클릭이 전달되지 않게 합니다.
            const Engine::FWidgetRect Viewport{0, 0, ViewportSize.x, ViewportSize.y};
            for (const auto& [Name, Unit] : {std::pair{"UnitCard1", &mUnitCard1}, {"UnitCard2", &mUnitCard2}, {"UnitCard3", &mUnitCard3},
                                              {"TypeFilter1", &mUnitCard1}, {"TypeFilter2", &mUnitCard2}, {"TypeFilter3", &mUnitCard3}}) {
                auto* Button{FindWidget(Name)};
                if (Button && Button->IsRendered() && Button->ComputeRect(Viewport).Contains(Position.x, Position.y)) {
                    mPressedCardUnit = *Unit;
                    break;
                }
            }
            return true;
        }
        const auto Rect{GetMinimapRect(ViewportSize)};
        if (mResultTitle.empty() && Rect.mWidth > 0 && Rect.mHeight > 0 && Rect.Contains(Position.x, Position.y)) {
            mDraggingMinimap = true;
            SetMinimapTarget(Position, Rect);
            return true;
        }
        return IsOverInfoPanel(Position, ViewportSize);
    }

    bool ATDBattlefieldHUD::HandlePointerUp(const FVector2& Position, const FVector2& ViewportSize) {
        if (mDraggingMinimap) {
            mDraggingMinimap = false;
            return true;
        }
        const float Scale{GetHUDScale(ViewportSize)};
        return Engine::AGameHUD::HandlePointerUp(Position / Scale, ViewportSize / Scale);
    }

}
