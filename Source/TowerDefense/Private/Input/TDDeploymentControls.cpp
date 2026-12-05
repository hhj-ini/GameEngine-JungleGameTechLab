#include "TowerDefense/Input/ATDBattlefieldHUD.h"
#include "TowerDefense/Input/TDHUDPalette.h"
#include "TowerDefense/Input/ATDPlayerController.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Economy/ATDBase.h"
#include "TowerDefense/Economy/UProductionComponent.h"
#include "TowerDefense/Combat/UHealthComponent.h"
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
        const auto& Zone{Controller->GetDeploymentZone()};
        const float Size{Controller->GetGridCellSize()};
        if (Size <= 0 || Zone.x >= Zone.z || Zone.y >= Zone.w) return;
        const auto* Mode{ATDGameMode::Get(this)};
        const auto* Base{Mode ? Mode->GetBase(ETeam::Ally) : nullptr};
        const float Z{mPlacementHint.w != 0 ? mPlacementHint.z : (Base ? Base->GetOwner()->GetActorLocation().z : mMinimapGroundZ)};
        const Engine::FWidgetRect Clip{0,0,View.mSize.x,View.mSize.y};
        const FVector4 Border{HUDPalette::Mint.x, HUDPalette::Mint.y, HUDPalette::Mint.z, 0.95f};
        const auto Line = [&](float X0, float Y0, float X1, float Y1, const FVector4& Color, float Width) {
            FVector2 A, B;
            if (Core::Math::Project({X0,Y0,Z + 0.06f}, View.mViewProjection, View.mSize, A)
                && Core::Math::Project({X1,Y1,Z + 0.06f}, View.mViewProjection, View.mSize, B)) {
                DrawList.AddLine(A,B,Width,Clip,Color,-2);
            }
        };
        Line(Zone.x,Zone.y,Zone.z,Zone.y,Border,2);
        Line(Zone.z,Zone.y,Zone.z,Zone.w,Border,2);
        Line(Zone.z,Zone.w,Zone.x,Zone.w,Border,2);
        Line(Zone.x,Zone.w,Zone.x,Zone.y,Border,2);
        if (mPlacementHint.w == 0) return;
        const float Width{std::abs(mPlacementHint.w)};
        const float Left{mPlacementHint.x - Width * 0.5f}, Bottom{mPlacementHint.y - Width * 0.5f};
        const float Right{Left + Width}, Top{Bottom + Width};
        const float MinX{std::max(Zone.x,Left - Size * 2)}, MaxX{std::min(Zone.z,Right + Size * 2)};
        const float MinY{std::max(Zone.y,Bottom - Size * 2)}, MaxY{std::min(Zone.w,Top + Size * 2)};
        const FVector4 Grid{HUDPalette::Mint.x, HUDPalette::Mint.y, HUDPalette::Mint.z, 0.50f};
        if (MinX < MaxX && MinY < MaxY) {
            for (float X{MinX}; X <= MaxX; X += Size) Line(X,MinY,X,MaxY,Grid,1);
            for (float Y{MinY}; Y <= MaxY; Y += Size) Line(MinX,Y,MaxX,Y,Grid,1);
        }
        if (mPlacementHint.w < 0) {
            Line(Left,Bottom,Right,Top,HUDPalette::Alert,3);
            Line(Left,Top,Right,Bottom,HUDPalette::Alert,3);
            for (float T{Size * 0.25f}; T < Width; T += Size * 0.25f) {
                Line(Left,Bottom + T,Right - T,Top,HUDPalette::Alert,1);
                Line(Left + T,Bottom,Right,Top - T,HUDPalette::Alert,1);
            }
        } else {
            const float CX{mPlacementHint.x}, CY{mPlacementHint.y};
            Line(Left,Bottom,Right,Bottom,Border,2);
            Line(Right,Bottom,Right,Top,Border,2);
            Line(Right,Top,Left,Top,Border,2);
            Line(Left,Top,Left,Bottom,Border,2);
            if (Controller->GetTrainingIndex() >= 0) {
                Line(CX, CY - Width * 0.23f, CX + Width * 0.29f, CY, Border,3);
                Line(CX + Width * 0.29f, CY, CX, CY + Width * 0.23f, Border,3);
            } else {
                Line(CX - Width * 0.25f,CY,CX - Width * 0.10f,CY - Width * 0.15f,Border,3);
                Line(CX - Width * 0.10f,CY - Width * 0.15f,CX + Width * 0.25f,CY + Width * 0.18f,Border,3);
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
                {"UI/Icons/Infantry.png", .503f, .482f, 1.072f},
                {"UI/Icons/HeavyInfantry.png", .476f, .499f, .994f},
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
        for (Int32 I{}; I < TrainSlots; ++I) {
            auto* Button{CoreUObject::Cast<Engine::UButton>(FindWidget("TrainItem" + std::to_string(I + 1)))};
            if (!Button) continue;
            mCommandButtons[FirstTrainButton + I] = CoreUObject::MakeObjectRef(Button);
            if (auto* Label{CoreUObject::Cast<Engine::UTextBlock>(Button->GetContent())}) {
                Label->SetVerticalAlignment(Engine::EWidgetVerticalAlignment::Bottom);
            }
            Button->GetOnClicked().Add([this, I]() {
                if (mTrainMenu) mPendingAction = "Train/" + std::to_string(mTrainPage * TrainSlots + I);
            });
        }
        for (Int32 Direction : {-1, 1}) {
            auto* Button{CoreUObject::Cast<Engine::UButton>(FindWidget(Direction < 0 ? "TrainPrevious" : "TrainNext"))};
            if (!Button) continue;
            Button->GetOnClicked().Add([this, Direction]() {
                const Int32 Page{mTrainPage + Direction};
                if (mTrainMenu && Page >= 0 && Page * TrainSlots < Balance::ProducibleUnitCount) {
                    mTrainPage = Page;
                    mRosterMask = -1;
                }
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
        const auto* Production{HUDProduction(Mode)};
        const auto* Controller{CoreUObject::Cast<ATDPlayerController>(GetWorld()->GetFirstPlayerController())};
        const auto* Queue{Production && !Mode->IsGameOver() ? &Production->GetQueue() : nullptr};
        const Int32 Count{Queue ? static_cast<Int32>(Queue->size()) : 0};
        const Int32 Training{Controller && Controller->IsPlacementActive() ? Controller->GetTrainingIndex() : -1};
        if (!mTrainMenu) mTrainPage = Training >= 0 ? Training / TrainSlots : 0;
        const Int32 OnPage{std::min(TrainSlots, Balance::ProducibleUnitCount - mTrainPage * TrainSlots)};
        const Int32 Mask{!Mode || Mode->IsGameOver() ? 0 : (Training >= 0 ? 1 << (Training % TrainSlots) : (mTrainMenu ? (1 << OnPage) - 1 : 0))};
        const auto* Base{Production ? CoreUObject::Cast<ATDBase>(Production->GetOwner()) : nullptr};
        const Int32 Selected{Training < 0 && mTrainMenu && Base ? Base->GetUnitIndex() : Training};
        const Int32 RosterState{Mask | ((Selected + 1) << TrainSlots)};
        const Int32 Gold{Mode ? Mode->GetGold() : 0};
        if (RosterState != mRosterMask || Gold != mRosterGold || Count != mRosterQueueCount) {
            mRosterGold = Gold;
            mRosterMask = RosterState;
            mRosterQueueCount = Count;
            SetWidgetText("TrainPrevious", mTrainMenu && mTrainPage > 0 ? "<" : "");
            SetWidgetText("TrainNext", mTrainMenu && (mTrainPage + 1) * TrainSlots < Balance::ProducibleUnitCount ? ">" : "");
            for (Int32 I{}; I < TrainSlots; ++I) {
                const Int32 Index{mTrainPage * TrainSlots + I};
                const auto Number{std::to_string(I + 1)};
                const bool Visible{(Mask & (1 << I)) != 0};
                ShowDecoration("TrainIcon" + Number, Visible);
                if (!Visible) {
                    SetWidgetText("TrainItem" + Number, "");
                    continue;
                }
                const auto& Stats{Balance::ProducibleUnits[Index]};
                const bool Full{Production && Count >= Production->GetMaxQueueSize()};
                Core::FString Text{std::to_string(Stats.Cost) + "G"};
                const bool Unavailable{Training < 0 && (Full || Gold < Stats.Cost)};
                if (Unavailable) {
                    Text = Full ? "FULL" : "NEED " + std::to_string(Stats.Cost - Gold);
                }
                SetWidgetText("TrainItem" + Number, Text);
                SetCommandTexture("TrainIcon" + Number, Stats.Icon);
                if (auto* Button{mCommandButtons[FirstTrainButton + I].Get()}) {
                    const bool Active{Selected == Index};
                    Button->SetNormalColor(Unavailable ? HUDPalette::Slot : (Active ? HUDPalette::Mint : HUDPalette::Key));
                    Button->SetHoveredColor(Unavailable ? HUDPalette::Slot : (Active ? HUDPalette::MintHover : HUDPalette::KeyHover));
                    Button->SetPressedColor(Unavailable ? HUDPalette::Slot : HUDPalette::Mint);
                    if (auto* Label{CoreUObject::Cast<Engine::UTextBlock>(Button->GetContent())})
                        Label->SetColorAndOpacity(Unavailable ? (Full ? HUDPalette::Sub : HUDPalette::Alert) : HUDPalette::Ink);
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
        for (Int32 I{}; I < TrainSlots && mTrainPage * TrainSlots + I < Balance::ProducibleUnitCount; ++I) {
            if (mCommandButtons[FirstTrainButton + I].Get() == Button) {
                const auto& Stats{Balance::ProducibleUnits[mTrainPage * TrainSlots + I]};
                Title = Stats.DisplayName;
                Detail = std::to_string(Stats.Cost) + "골드   훈련 " + std::to_string(static_cast<int>(Stats.BuildTime)) + "초   "
                    + std::to_string(Stats.Footprint) + "x" + std::to_string(Stats.Footprint) + "칸";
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
                Detail = "클릭하면 훈련 취소 (" + std::to_string(Order.Cost) + "골드 환불)";
                return true;
            }
        }
        return false;
    }
}
