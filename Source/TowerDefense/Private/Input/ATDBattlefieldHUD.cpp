#include "TowerDefense/Input/ATDBattlefieldHUD.h"
#include "Core/Log/Log.h"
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
#include "TowerDefense/Input/UCommandableComponent.h"

#include <algorithm>

namespace TowerDefense {

    DEFINE_LOG_CATEGORY_STATIC(LogBattlefieldHUD, Log, All);

    void ATDBattlefieldHUD::CollectHUDDrawCommands(Engine::FWidgetDrawList& OutDrawList, const FVector2& ViewportSize) const {
        Engine::AGameHUD::CollectHUDDrawCommands(OutDrawList, ViewportSize);

        if (!IsHUDVisible()) {
            return;
        }
        DrawOrderCursor(OutDrawList, ViewportSize);

        const float X{mSelectionRect.x}, Y{mSelectionRect.y};
        const float Width{mSelectionRect.z}, Height{mSelectionRect.w};
        if (Width <= 0.0f || Height <= 0.0f) {
            return;
        }

        constexpr float Thickness{2.0f};
        const FVector4 Edge{0.475f, 0.784f, 0.439f, 1.0f};
        const float Horizontal{std::min(Thickness, Height)}, Vertical{std::min(Thickness, Width)};
        OutDrawList.AddSolidRect({X, Y, Width, Horizontal}, Edge, -1);
        OutDrawList.AddSolidRect({X, Y + Height - Horizontal, Width, Horizontal}, Edge, -1);
        OutDrawList.AddSolidRect({X, Y, Vertical, Height}, Edge, -1);
        OutDrawList.AddSolidRect({X + Width - Vertical, Y, Vertical, Height}, Edge, -1);
    }

    void ATDBattlefieldHUD::DrawOrderCursor(Engine::FWidgetDrawList& DrawList, const FVector2& ViewportSize) const {
        if (mOrderCursor.z == 0.0f) {
            return;
        }
        const bool Attack{mOrderCursor.z == 2.0f};
        const auto* Icon{Attack ? mAttackCursorIcon.Get() : mMoveCursorIcon.Get()};
        if (Icon == nullptr) {
            return;
        }

        // 가장자리에서는 표시를 포인터 반대편으로 옮겨 모양 전체가 보이게 합니다.
        auto Rect{Icon->ComputeRect({0, 0, ViewportSize.x, ViewportSize.y})};
        const float Right{mOrderCursor.x + Rect.mX}, Bottom{mOrderCursor.y + Rect.mY};
        Rect.mX = Right + Rect.mWidth <= ViewportSize.x ? Right : std::max(0.0f, mOrderCursor.x - Rect.mX - Rect.mWidth);
        Rect.mY = Bottom + Rect.mHeight <= ViewportSize.y ? Bottom : std::max(0.0f, mOrderCursor.y - Rect.mY - Rect.mHeight);

        const auto& Color{Icon->GetColorAndOpacity()};
        const auto Depth{Icon->GetZOrder()};
        if (auto* Texture{Icon->GetTexture()}) {
            DrawList.AddTexturedRect(Rect, Texture, Icon->GetUVRect(), Color, Depth);
            return;
        }

        // 커서 텍스처가 비어 있으면 14칸 기준으로 화살표와 열린 조준점을 그립니다.
        auto Stroke = [&](float X, float Y, float Width, float Height) {
            const float SX{Rect.mWidth / 14.0f}, SY{Rect.mHeight / 14.0f};
            DrawList.AddSolidRect({Rect.mX + X * SX, Rect.mY + Y * SY, Width * SX, Height * SY}, Color, Depth);
        };
        if (Attack) {
            Stroke(6, 0, 2, 4);
            Stroke(6, 10, 2, 4);
            Stroke(0, 6, 4, 2);
            Stroke(10, 6, 4, 2);
        } else {
            Stroke(0, 6, 12, 2);
            for (int Step = 0; Step < 4; ++Step) {
                Stroke(6.0f + 2 * Step, 2.0f + Step, 2, 2);
                Stroke(6.0f + 2 * Step, 10.0f - Step, 2, 2);
            }
        }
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
        mProductionPanel = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("ProductionPanel")));
        mUpgradePanel = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("UpgradePanel")));
        mProductionBar = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UProgressBar>(FindWidget("ProductionBar")));
        mMoveCursorIcon = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("MoveCursor")));
        mAttackCursorIcon = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("AttackCursor")));
        mSelectionLabel = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UTextBlock>(FindWidget("SelectionInfo")));
        mSelectionPanel = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("SelectionPanel")));
        mSelectionIcon = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("SelectionIcon")));

        mControlsPanel = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("ControlsPanel")));
        mCommandConsole = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("CommandConsole")));
        mStatusPanel = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("StatusPanel")));
        mNoticePanel = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("NoticePanel")));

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
        if (auto* Panel{mUpgradePanel.Get()}) {
            Panel->SetVisibility(Text.empty() ? Engine::ESlateVisibility::Collapsed : Engine::ESlateVisibility::HitTestInvisible);
        }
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
        return true;
    }

    bool ATDBattlefieldHUD::SetActionInfo(const Core::FString& Text) {
        mActionInfo = Text;
        SetWidgetText("BuildingAction", Text);
        return true;
    }

    bool ATDBattlefieldHUD::SetBuildEnabled(bool Enabled) {
        mBuildEnabled = Enabled;
        if (auto* Button{FindWidget("BuildButton")}) {
            Button->SetRenderOpacity(Enabled ? 1.0f : 0.55f);
        }
        return true;
    }

    bool ATDBattlefieldHUD::SetActionEnabled(bool Enabled) {
        mActionEnabled = Enabled;
        if (auto* Button{FindWidget("BuildingAction")}) {
            Button->SetRenderOpacity(Enabled ? 1.0f : 0.55f);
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
        if (auto* Panel{mProductionPanel.Get()}) {
            Panel->SetVisibility(Text.empty() ? Engine::ESlateVisibility::Collapsed : Engine::ESlateVisibility::HitTestInvisible);
        }
        return true;
    }

    bool ATDBattlefieldHUD::SetWaitingInfo(const Core::FString& Text) {
        mWaitingInfo = Text;
        SetWidgetText("WaitingInfo", Text);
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
        return RefreshUnitCard("UnitCard1", Unit);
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
        if (auto* Label{mSelectionLabel.Get()}) {
            Label->SetText(Text);
            Label->SetVisibility(mTypeFilter1.empty() ? Visibility : ESlateVisibility::Collapsed);
        }
        if (auto* Panel{mSelectionPanel.Get()}) {
            Panel->SetVisibility(Visibility);
        }
        if (auto* Icon{mSelectionIcon.Get()}) {
            Icon->SetVisibility(mTypeFilter1.empty() && Icon->GetTexture() != nullptr ? Visibility : ESlateVisibility::Collapsed);
        }
    }

    bool ATDBattlefieldHUD::IsOverInfoPanel(const FVector2& Position, const FVector2& ViewportSize) const {
        if (!IsHUDVisible()) {
            return false;
        }

        const Engine::FWidgetRect Viewport{0, 0, ViewportSize.x, ViewportSize.y};
        for (auto* Panel : {mCommandConsole.Get(), mControlsPanel.Get(), mStatusPanel.Get(), mNoticePanel.Get()}) {
            if (Panel != nullptr && Panel->IsRendered() && Panel->ComputeRect(Viewport).Contains(Position.x, Position.y)) {
                return true;
            }
        }
        return false;
    }

    bool ATDBattlefieldHUD::HandlePointerMove(const FVector2& Position, const FVector2& ViewportSize) {
        return Engine::AGameHUD::HandlePointerMove(Position, ViewportSize) || IsOverInfoPanel(Position, ViewportSize);
    }

    bool ATDBattlefieldHUD::HandlePointerDown(const FVector2& Position, const FVector2& ViewportSize) {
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
        return IsOverInfoPanel(Position, ViewportSize);
    }

}
