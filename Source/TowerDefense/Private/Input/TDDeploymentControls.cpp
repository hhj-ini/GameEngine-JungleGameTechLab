#include "TowerDefense/Input/ATDBattlefieldHUD.h"
#include "TowerDefense/Input/TDHUDPalette.h"
#include "TowerDefense/Input/ATDPlayerController.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Economy/ATDBase.h"
#include "TowerDefense/Economy/UProductionComponent.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Combat/CombatLibrary.h"
#include "TowerDefense/Combat/UAttackComponent.h"
#include "TowerDefense/Units/ATDAllStarUnits.h"
#include <format>
#include <utility>
#include "Asset/FAssetManager.h"
#include "Asset/UTexture2D.h"
#include "Core/FilePath.h"
#include "Core/Input.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/UI/UButton.h"
#include "Engine/UI/UTextBlock.h"
#include "Engine/UI/UImage.h"
#include "Engine/UI/FWidgetDrawList.h"
#include "Core/Math/MathUtility.h"
#include "Engine/FSceneView.h"
#include "Engine/UWorld.h"

namespace TowerDefense {

    void ATDBattlefieldHUD::DrawDeploymentGrid(Engine::FWidgetDrawList& DrawList, const Engine::FSceneView& View) const {
        const auto* Controller{CoreUObject::Cast<ATDPlayerController>(GetWorld()->GetFirstPlayerController())};
        if (!Controller || !Controller->IsPlacementActive()) return;
        // 시야 기준으로 지을 때는 고정 배치 구역이 의미가 없으므로 테두리를 그리지 않고 격자도 구역으로 자르지 않습니다.
        const bool VisionPlacement{Controller->UsesVisionPlacement()};
        constexpr float Unbounded{1.0e6f};
        const FVector4 Zone{VisionPlacement ? FVector4{-Unbounded, -Unbounded, Unbounded, Unbounded} : Controller->GetDeploymentZone()};
        const float Size{Controller->GetGridCellSize()};
        if (Size <= 0 || Zone.x >= Zone.z || Zone.y >= Zone.w) return;
        const auto* Mode{ATDGameMode::Get(this)};
        const auto* Base{Mode ? Mode->GetBase(ETeam::Ally) : nullptr};
        const float Z{mPlacementHint.w != 0 ? mPlacementHint.z : (Base ? Base->GetOwner()->GetActorLocation().z : mMinimapGroundZ)};
        const Engine::FWidgetRect Clip{0,0,View.mSize.x,View.mSize.y};
        const FVector4 Border{HUDPalette::Mint.x, HUDPalette::Mint.y, HUDPalette::Mint.z, 0.52f};
        const auto Line = [&](float X0, float Y0, float X1, float Y1, const FVector4& Color, float Width) {
            FVector2 A, B;
            if (Core::Math::Project({X0,Y0,Z + 0.06f}, View.mViewProjection, View.mSize, A)
                && Core::Math::Project({X1,Y1,Z + 0.06f}, View.mViewProjection, View.mSize, B)) {
                DrawList.AddLine(A,B,Width,Clip,Color,-2);
            }
        };
        if (!VisionPlacement) {
            Line(Zone.x,Zone.y,Zone.z,Zone.y,Border,2);
            Line(Zone.z,Zone.y,Zone.z,Zone.w,Border,2);
            Line(Zone.z,Zone.w,Zone.x,Zone.w,Border,2);
            Line(Zone.x,Zone.w,Zone.x,Zone.y,Border,2);
        }
        if (mPlacementHint.w == 0) return;
        const float Width{std::abs(mPlacementHint.w)};
        const float Left{mPlacementHint.x - Width * 0.5f}, Bottom{mPlacementHint.y - Width * 0.5f};
        const float Right{Left + Width}, Top{Bottom + Width};
        const float MinX{std::max(Zone.x,Left - Size * 2)}, MaxX{std::min(Zone.z,Right + Size * 2)};
        const float MinY{std::max(Zone.y,Bottom - Size * 2)}, MaxY{std::min(Zone.w,Top + Size * 2)};
        const FVector4 Grid{HUDPalette::Mint.x, HUDPalette::Mint.y, HUDPalette::Mint.z, 0.27f};
        if (MinX < MaxX && MinY < MaxY) {
            for (float X{MinX}; X <= MaxX; X += Size) Line(X,MinY,X,MaxY,Grid,1);
            for (float Y{MinY}; Y <= MaxY; Y += Size) Line(MinX,Y,MaxX,Y,Grid,1);
        }
        const bool blocked = mPlacementHint.w < 0;
        const auto& accent = blocked ? HUDPalette::Alert : HUDPalette::MintHover;
        const float arm = Width * .27f;
        for (float sx : {-1.f, 1.f}) {
            for (float sy : {-1.f, 1.f}) {
                const float x = sx > 0 ? Left : Right, y = sy > 0 ? Bottom : Top;
                Line(x, y, x + sx * arm, y, accent, 3);
                Line(x, y, x, y + sy * arm, accent, 3);
            }
        }
        // 미리보기와 색이 겹쳐도 기호가 읽히도록 화면 좌표에서 외곽선부터 그린다.
        FVector2 center{};
        if (!Core::Math::Project({mPlacementHint.x, mPlacementHint.y, Z + .06f}, View.mViewProjection, View.mSize, center))
            return;
        for (bool shadow : {true, false}) {
            const float stroke = shadow ? 4.4f : 2.5f;
            const auto color = shadow ? FVector4{.035f, .068f, .075f, .86f} : accent;
            if (blocked) {
                DrawList.AddLine(center - FVector2{6, 6}, center + FVector2{6, 6}, stroke, Clip, color, -2);
                DrawList.AddLine(center - FVector2{6, -6}, center + FVector2{6, -6}, stroke, Clip, color, -2);
            } else {
                const auto joint = center + FVector2{-2, 5};
                DrawList.AddLine(center + FVector2{-7, 0}, joint, stroke, Clip, color, -2);
                DrawList.AddLine(joint, center + FVector2{8, -5}, stroke, Clip, color, -2);
            }
        }
    }

    static UProductionComponent* HUDProduction(const ATDGameMode* Mode) {
        const auto* Health{Mode ? Mode->GetBase(ETeam::Ally) : nullptr};
        auto* Base{Health && !Health->IsDead() ? CoreUObject::Cast<ATDBase>(Health->GetOwner()) : nullptr};
        return Base ? Base->GetProductionComponent() : nullptr;
    }

    void ATDBattlefieldHUD::SetCommandTexture(const Core::FString& Widget, const Core::FString& Path) {
        auto* Icon{CoreUObject::Cast<Engine::UImage>(FindWidget(Widget))};
        if (Icon) Icon->SetTexture(LoadPortrait(Path));
    }

    void ATDBattlefieldHUD::BindDeploymentControls() {
        for (Int32 I{}; I < Balance::ProducibleUnitCount; ++I) {
            auto* Button{CoreUObject::Cast<Engine::UButton>(FindWidget("TrainItem" + std::to_string(I + 1)))};
            if (!Button) continue;
            mCommandButtons[FirstTrainButton + I] = CoreUObject::MakeObjectRef(Button);
            Button->GetOnClicked().Add([this, I]() {
                if (mTrainMenu) mPendingAction = "Train/" + std::to_string(I);
            });
        }
        for (size_t I{}; I < mDisplayedOrders.size(); ++I) {
            auto* Button{CoreUObject::Cast<Engine::UButton>(FindWidget("QueueOrder" + std::to_string(I + 1)))};
            if (!Button) continue;
            mCommandButtons[FirstQueueButton + I] = CoreUObject::MakeObjectRef(Button);
            Button->GetOnClicked().Add([this, I]() {
                const auto* Mode{ATDGameMode::Get(this)};
                auto* Production{HUDProduction(Mode)};
                if (!mPressedOrder || !Production || Mode->IsGameOver()) return;
                const auto& Queue{Production->GetQueue()};
                const size_t Index{mQueuePage * mDisplayedOrders.size() + I};
                if (Index < Queue.size() && Queue[Index].Id == mPressedOrder && Production->CancelOrder(static_cast<Int32>(Index))) {
                    mPendingAction = "QueueChanged";
                }
                mPressedOrder = 0;
            });
        }
    }

    bool ATDBattlefieldHUD::HandleTrainingHotkey(const Core::FInput& Input) {
        using K = Core::EKey;
        if (!mTrainMenu || !mPendingAction.empty() || mRightPressed || Input.IsDown(K::Control)
            || Input.IsDown(K::Shift) || Input.IsDown(K::Alt)) {
            return false;
        }

        for (Int32 I{}; I < Balance::ProducibleUnitCount; ++I) {
            const auto Key{static_cast<K>(Balance::ProducibleUnits[I].TrainingKey)};
            if (Input.WasPressed(Key, Core::EInputRoute::Game)) {
                mPendingAction = "Train/" + std::to_string(I);
                return true;
            }
        }
        return false;
    }

    void ATDBattlefieldHUD::DrawTrainingHotkeys(Engine::FWidgetDrawList& DrawList, const FVector2& ViewportSize) const {
        if (!mTrainMenu) return;
        using H = Engine::EWidgetHorizontalAlignment;
        using V = Engine::EWidgetVerticalAlignment;
        const Engine::FWidgetRect Viewport{0, 0, ViewportSize.x, ViewportSize.y};
        for (Int32 I{}; I < Balance::ProducibleUnitCount; ++I) {
            const auto* Button{mCommandButtons[FirstTrainButton + I].Get()};
            if (!Button || !Button->IsRendered()) continue;
            const auto Rect{Button->ComputeRect(Viewport)};
            const Engine::FWidgetRect KeyRect{Rect.mX + 4.f, Rect.mY + 4.f, 14.f, 14.f};
            const int Layer{Button->GetZOrder() + 4};
            DrawList.AddSolidRect(KeyRect, HUDPalette::FrameDeep, Layer);
            DrawList.AddText(KeyRect, Core::FString(1, Balance::ProducibleUnits[I].TrainingKey),
                12.f, HUDPalette::Key, H::Center, V::Center, Layer + 1);
        }
    }

    bool ATDBattlefieldHUD::ScrollQueue(const FVector2& Position, const FVector2& ViewportSize) {
        const float Wheel{std::exchange(mQueueWheel, 0.f)};
        const size_t Slots{mDisplayedOrders.size()};
        if (Wheel == 0.f || mPressedOrder || mRosterQueueCount <= static_cast<Int32>(Slots)) return false;

        const auto* First{mCommandButtons[FirstQueueButton].Get()};
        const auto* Last{mCommandButtons[FirstQueueButton + Slots - 1].Get()};
        if (!First || !Last || !First->IsRendered()) return false;
        const Engine::FWidgetRect Viewport{0, 0, ViewportSize.x, ViewportSize.y};
        const auto Left{First->ComputeRect(Viewport)};
        const auto Right{Last->ComputeRect(Viewport)};
        const Engine::FWidgetRect Row{Left.mX, Left.mY, Right.mX + Right.mWidth - Left.mX, Left.mHeight};
        if (!Row.Contains(Position.x, Position.y)) return false;

        const size_t LastPage{(static_cast<size_t>(mRosterQueueCount) - 1) / Slots};
        mQueuePage = Wheel < 0.f ? std::min(mQueuePage + 1, LastPage) : mQueuePage - (mQueuePage > 0 ? 1 : 0);
        RefreshDeploymentControls();
        return true;
    }

    void ATDBattlefieldHUD::DrawQueuePage(Engine::FWidgetDrawList& DrawList, const FVector2& ViewportSize) const {
        const size_t Slots{mDisplayedOrders.size()};
        if (mRosterQueueCount <= static_cast<Int32>(Slots)) return;
        const auto* Last{mCommandButtons[FirstQueueButton + Slots - 1].Get()};
        if (!Last) return;
        const auto Rect{Last->ComputeRect({0, 0, ViewportSize.x, ViewportSize.y})};
        const size_t LastPage{(static_cast<size_t>(mRosterQueueCount) - 1) / Slots};
        DrawList.AddText({Rect.mX + Rect.mWidth + 4.f, Rect.mY, 44.f, Rect.mHeight},
            std::format("{}/{}", mQueuePage + 1, LastPage + 1), 13.f, HUDPalette::Key,
            Engine::EWidgetHorizontalAlignment::Center, Engine::EWidgetVerticalAlignment::Center, Last->GetZOrder() + 2);
    }

    void ATDBattlefieldHUD::RefreshDeploymentControls() {
        const auto* Mode{ATDGameMode::Get(this)};
        auto* Production{HUDProduction(Mode)};
        // HUD가 먼저 시작된 경우에도 본진이 등록되면 생산 완료 알림을 한 번만 연결합니다.
        if (mBannerProduction.Get() != Production) {
            if (auto* Previous{mBannerProduction.Get()}) Previous->GetOnUnitProduced().RemoveAll(this);
            mBannerProduction = CoreUObject::MakeObjectRef(Production);
            if (Production) Production->GetOnUnitProduced().AddDynamic(this, &ATDBattlefieldHUD::OnAllyProduced);
        }
        const auto* Queue{Production && !Mode->IsGameOver() ? &Production->GetQueue() : nullptr};
        const Int32 Count{Queue ? static_cast<Int32>(Queue->size()) : 0};
        const size_t Slots{mDisplayedOrders.size()};
        mQueuePage = Count > 0 ? std::min(mQueuePage, (static_cast<size_t>(Count) - 1) / Slots) : 0;
        static_assert(Balance::ProducibleUnitCount <= TrainSlots);
        const bool ShowRoster{mTrainMenu && Mode && !Mode->IsGameOver()};
        const Int32 Gold{Mode ? Mode->GetGold() : 0};
        if (ShowRoster != mRosterVisible) {
            // 생산 목록은 오른쪽 3열을 그대로 쓴다.
            for (const auto* Name : {"CommandSlot10", "CommandSlot11", "CommandSlot12", "BuffBuildSlot"})
                ShowDecoration(Name, !ShowRoster);
            for (const auto* Name : {"CommandSlot6", "CommandSlot9"})
                ShowDecoration(Name, ShowRoster);
            if (auto* Deck{mCommandDeck.Get()}) {
                const auto& Anchor{Deck->GetAnchorData()};
                Deck->SetOffsets(Anchor.mOffsetLeft, Anchor.mOffsetTop, ShowRoster ? 214.f : 283.f, Anchor.mOffsetBottom);
                mArmyLayoutCount = static_cast<size_t>(-1);
            }
        }
        if (ShowRoster != mRosterVisible || Gold != mRosterGold || Count != mRosterQueueCount) {
            if (Count > 0) QueueBattleTip("TD.Hint.Queue", "주문 클릭으로 취소 / 전액 환불");
            if (Count > static_cast<Int32>(Slots)) QueueBattleTip("TD.Hint.QueuePages", "대기열 위에서 휠로 주문 목록 넘기기");
            mRosterGold = Gold;
            mRosterVisible = ShowRoster;
            mRosterQueueCount = Count;
            // 생산 데이터가 들어오기 전에는 마카우 칸을 표시만 하고 입력은 받지 않는다.
            if constexpr (Balance::ProducibleUnitCount < TrainSlots) {
                for (const char* Name : {"TrainItem9", "TrainIcon9", "TrainItem9Caption", "MacawPending"})
                    ShowDecoration(Name, ShowRoster);
            }
            for (Int32 I{}; I < Balance::ProducibleUnitCount; ++I) {
                const auto Number{std::to_string(I + 1)};
                const auto Item{"TrainItem" + Number};
                auto* Button{mCommandButtons[FirstTrainButton + I].Get()};
                ShowDecoration("TrainIcon" + Number, ShowRoster);
                if (Button) Button->SetVisibility(ShowRoster ? Engine::ESlateVisibility::Visible : Engine::ESlateVisibility::Collapsed);
                if (!ShowRoster) {
                    SetWidgetText(Item + "Caption", "");
                    SetCommandPriceRow(Item, "", Button);
                    continue;
                }
                const auto& Stats{Balance::ProducibleUnits[I]};
                Core::FString Text{std::to_string(Stats.Cost)};
                const bool Unavailable{Gold < Stats.Cost};
                if (Unavailable) {
                    Text = "NEED " + std::to_string(Stats.Cost - Gold);
                }
                SetWidgetText(Item + "Caption", Stats.ShortName ? Stats.ShortName : Stats.DisplayName);
                SetCommandPriceRow(Item, Text, Button, Unavailable);
                SetCommandTexture("TrainIcon" + Number, Stats.Icon);
                if (Button) {
                    Button->SetNormalColor(Unavailable ? HUDPalette::Slot : HUDPalette::Key);
                    Button->SetHoveredColor(Unavailable ? HUDPalette::Slot : HUDPalette::KeyHover);
                    Button->SetPressedColor(Unavailable ? HUDPalette::Slot : HUDPalette::Mint);
                    if (auto* Label{CoreUObject::Cast<Engine::UTextBlock>(FindWidget(Item + "Caption"))})
                        Label->SetColorAndOpacity(Unavailable ? HUDPalette::Sub : HUDPalette::Ink);
                    if (auto* Icon{CoreUObject::Cast<Engine::UImage>(FindWidget("TrainIcon" + Number))})
                        Icon->SetColorAndOpacity(Unavailable ? HUDPalette::Sub : HUDPalette::Ink);
                }
            }
        }
        for (size_t I{}; I < mPreviewOrders.size(); ++I) {
            const auto* Order{Queue && I < Queue->size() ? &(*Queue)[I] : nullptr};
            const Uint32 Id{Order ? Order->Id : 0};
            if (mPreviewOrders[I] == Id) continue;
            mPreviewOrders[I] = Id;
            if (Order) {
                if (const auto* Stats{Balance::FindProducibleUnit(Order->UnitIndex)}) {
                    SetCommandTexture(I == 0 ? "QueueInfantryIcon" : "WaitingInfantryIcon", Stats->Icon);
                }
            }
        }
        for (size_t I{}; I < mDisplayedOrders.size(); ++I) {
            const size_t Index{mQueuePage * Slots + I};
            const auto* Order{Queue && Index < Queue->size() ? &(*Queue)[Index] : nullptr};
            const Uint32 Id{Order ? Order->Id : 0};
            if (mDisplayedOrders[I] == Id) continue;
            mDisplayedOrders[I] = Id;
            const auto Number{std::to_string(I + 1)};
            if (auto* Button{mCommandButtons[FirstQueueButton + I].Get()}) {
                Button->SetVisibility(Order ? Engine::ESlateVisibility::Visible : Engine::ESlateVisibility::Collapsed);
            }
            if (Order) {
                if (const auto* Stats{Balance::FindProducibleUnit(Order->UnitIndex)}) {
                    SetCommandTexture("QueueIcon" + Number, Stats->Icon);
                }
            }
            ShowDecoration("QueueIcon" + Number, Order != nullptr);
        }
    }

    bool ATDBattlefieldHUD::GetDeploymentTooltip(const Engine::UButton* Button, Core::FString& Title, Core::FString& Detail) const {
        for (Int32 I{}; I < Balance::ProducibleUnitCount; ++I) {
            if (mCommandButtons[FirstTrainButton + I].Get() == Button) {
                const auto& Stats{Balance::ProducibleUnits[I]};
                const auto* Mode{ATDGameMode::Get(this)};
                const float BuildTime{Mode ? Mode->GetScaledUnitBuildTime(Stats.BuildTime) : Stats.BuildTime};
                Title = Stats.DisplayName;
                Detail = std::format("{}골드   생산 {:.1f}초\n{}", Stats.Cost, BuildTime, Stats.Role);
                const auto* Unit{GetWorld()->FindActor(Stats.TemplateName)};
                if (const auto* Attack{Combat::FindAttack(Unit)}) {
                    Detail += std::format("\n기본 사거리 {:g}m   피해 {:g}", Attack->GetRange(), Attack->GetDamage());
                }
                if (CoreUObject::Cast<ATDCoach>(Unit)) {
                    Detail += std::format("\n{:g}m 안 아군 공격 속도 +{:.0f}%", Balance::CoachAuraRadius, (Balance::CoachAuraAttackRate - 1.f) * 100);
                }
                if (Mode && Mode->GetGold() < Stats.Cost) {
                    Detail += std::format("\n{}골드 부족", Stats.Cost - Mode->GetGold());
                }
                return true;
            }
        }
        for (size_t I{}; I < mDisplayedOrders.size(); ++I) {
            if (mCommandButtons[FirstQueueButton + I].Get() != Button) continue;
            const auto* Production{HUDProduction(ATDGameMode::Get(this))};
            const size_t Index{mQueuePage * mDisplayedOrders.size() + I};
            if (Production && Index < Production->GetQueue().size()) {
                const auto& Order{Production->GetQueue()[Index]};
                const auto* Stats{Balance::FindProducibleUnit(Order.UnitIndex)};
                Title = std::to_string(Index + 1) + ". " + (Stats ? Stats->DisplayName : "");
                if (Index == 0 && Order.Remaining <= 0) Detail = "출격 대기 / 본진 앞을 비워 주세요.\n";
                Detail += std::format("클릭하면 취소 / {}골드 전액 환불", Order.Cost);
                if (Production->GetQueue().size() > mDisplayedOrders.size()) Detail += "\n휠로 대기열 페이지 넘기기";
                return true;
            }
        }
        return false;
    }
}
