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
#include "Asset/FAssetManager.h"
#include "Asset/UTexture2D.h"
#include "Core/FilePath.h"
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
        auto* Assets{GetWorld()->GetAssets()};
        if (Icon && Assets) {
            Core::FString Error;
            Icon->SetTexture(Assets->LoadTexture(Core::FilePath::FromUtf8(Path), Error));
            // Source-alpha centroids and square UV spans keep interchangeable silhouettes at the
            // same optical center and approximately 88% of the assigned image slot.
            struct FIconFrame { const char* Path; float CenterX, CenterY, Span; };
            static constexpr FIconFrame Frames[]{
                {"UI/Icons/Tower.png", .521f, .497f, 1.039f},
                {"UI/Icons/Deploy.png", .497f, .494f, .977f},
                {"UI/Icons/Back.png", .518f, .465f, .852f},
                {"UI/Icons/Cancel.png", .502f, .508f, .888f}
            };
            FVector4 UV{0, 0, 1, 1};
            for (const auto& Frame : Frames) {
                if (Path == Frame.Path) {
                    const float Half{Frame.Span * .5f};
                    UV = {Frame.CenterX - Half, Frame.CenterY - Half, Frame.CenterX + Half, Frame.CenterY + Half};
                    break;
                }
            }
            Icon->SetUVRect(UV);
        }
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
                if (I < Queue.size() && Queue[I].Id == mPressedOrder && Production->CancelOrder(static_cast<Int32>(I))) {
                    mPendingAction = "QueueChanged";
                }
                mPressedOrder = 0;
            });
        }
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
                const bool Full{Production && Count >= Production->GetMaxQueueSize()};
                Core::FString Text{std::to_string(Stats.Cost)};
                const bool Unavailable{Full || Gold < Stats.Cost};
                if (Unavailable && !Full) {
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
        for (size_t I{}; I < mDisplayedOrders.size(); ++I) {
            const auto* Order{Queue && I < Queue->size() ? &(*Queue)[I] : nullptr};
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
                    if (I == 0) SetCommandTexture("QueueInfantryIcon", Stats->Icon);
                    if (I == 1) SetCommandTexture("WaitingInfantryIcon", Stats->Icon);
                }
            }
            ShowDecoration("QueueIcon" + Number, Order != nullptr);
        }
    }

    bool ATDBattlefieldHUD::GetDeploymentTooltip(const Engine::UButton* Button, Core::FString& Title, Core::FString& Detail) const {
        for (Int32 I{}; I < Balance::ProducibleUnitCount; ++I) {
            if (mCommandButtons[FirstTrainButton + I].Get() == Button) {
                const auto& Stats{Balance::ProducibleUnits[I]};
                Title = Stats.DisplayName;
                Detail = std::format("{}골드   생산 {:g}초\n{}", Stats.Cost, Stats.BuildTime, Stats.Role);
                const auto* Unit{GetWorld()->FindActor(Stats.TemplateName)};
                if (CoreUObject::Cast<ATDCoach>(Unit)) {
                    Detail += std::format("\n{:g}m 안 아군 공격 속도 +{:.0f}%", Balance::CoachAuraRadius, (Balance::CoachAuraAttackRate - 1.f) * 100);
                } else if (const auto* Attack{Combat::FindAttack(Unit)}) {
                    Detail += std::format("\n기본 사거리 {:g}m   피해 {:g}", Attack->GetRange(), Attack->GetDamage());
                }
                const auto* Mode{ATDGameMode::Get(this)};
                const auto* Production{HUDProduction(Mode)};
                if (Production && static_cast<Int32>(Production->GetQueue().size()) >= Production->GetMaxQueueSize()) {
                    Detail += "\n대기열 가득 참 / 주문을 눌러 취소";
                } else if (Mode && Mode->GetGold() < Stats.Cost) {
                    Detail += std::format("\n{}골드 부족", Stats.Cost - Mode->GetGold());
                }
                return true;
            }
        }
        for (size_t I{}; I < mDisplayedOrders.size(); ++I) {
            if (mCommandButtons[FirstQueueButton + I].Get() != Button) continue;
            const auto* Production{HUDProduction(ATDGameMode::Get(this))};
            if (Production && I < Production->GetQueue().size()) {
                const auto& Order{Production->GetQueue()[I]};
                const auto* Stats{Balance::FindProducibleUnit(Order.UnitIndex)};
                Title = std::to_string(I + 1) + ". " + (Stats ? Stats->DisplayName : "");
                if (I == 0 && Order.Remaining <= 0) Detail = "출격 대기 / 본진 앞을 비워 주세요.\n";
                Detail += std::format("클릭하면 취소 / {}골드 전액 환불", Order.Cost);
                return true;
            }
        }
        return false;
    }
}
