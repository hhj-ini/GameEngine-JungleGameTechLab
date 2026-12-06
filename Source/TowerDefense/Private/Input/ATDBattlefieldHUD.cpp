#include "TowerDefense/Input/ATDBattlefieldHUD.h"
#include "TowerDefense/Input/TDHUDPalette.h"
#include "TowerDefense/Units/ATDUnit.h"
#include "TowerDefense/Units/ATDAllStarUnits.h"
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
#include "Engine/Component/UCapsuleComponent.h"
#include "Engine/ACharacter.h"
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
#include "TowerDefense/Combat/ATDTower.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Economy/ATDBase.h"
#include "TowerDefense/Economy/TowerDefenseBalance.h"
#include "TowerDefense/Input/UCommandableComponent.h"
#include "TowerDefense/Input/UTDBuildingComponent.h"

#include <algorithm>
#include "TowerDefense/Economy/TowerDefenseTech.h"

#include <array>
#include <cmath>
#include <format>
#include <limits>
#include <vector>

namespace TowerDefense {

    DEFINE_LOG_CATEGORY_STATIC(LogBattlefieldHUD, Log, All);

    namespace {
        constexpr float WarningHealthFraction{0.25f};
        constexpr float ArmyRowPitch{63.f};
        constexpr float ArmyInset{12.f};
        constexpr float TierLabelWidth{52.f};

        void DrawCoachQuestions(Engine::FWidgetDrawList& List, const Engine::FWidgetRect& Viewport,
                                const std::vector<FVector2>& Heads, std::vector<Engine::FWidgetRect>& Occupied) {
            using Rect = Engine::FWidgetRect;
            constexpr float W{65.f}, H{27.f};
            for (const auto& Head : Heads) {
                const float Y{Head.y - H - 8.f};
                if (Y < 2 || Head.y >= Viewport.mHeight || Head.x < 0 || Head.x >= Viewport.mWidth || Viewport.mWidth < W + 4.f) continue;
                // Slide the body around the speaker while the tail stays at the projected head.
                for (const float TailPosition : {.30f, .70f, .50f}) {
                    const float X{std::clamp(Head.x - W * TailPosition, 2.f, Viewport.mWidth - W - 2.f)};
                    const Rect Bounds{X, Y, W, H + 7};
                    if (std::any_of(Occupied.begin(), Occupied.end(), [&](const Rect& R) {
                        return X < R.mX + R.mWidth + 2 && X + W + 2 > R.mX &&
                               Y < R.mY + R.mHeight + 2 && Y + Bounds.mHeight + 2 > R.mY;
                    })) continue;
                    const float TailX{std::clamp(Head.x, X + 6, X + W - 6)};
                    const auto& Edge{HUDPalette::Mint};
                    const auto& Face{HUDPalette::FrameDeep};
                    const auto Box = [&](float Inset, const FVector4& Color) {
                        List.AddSolidRect({X + Inset + 2, Y + Inset, W - 2 * Inset - 4, H - 2 * Inset}, Color, -1);
                        List.AddSolidRect({X + Inset, Y + Inset + 2, W - 2 * Inset, H - 2 * Inset - 4}, Color, -1);
                    };
                    Box(0, Edge);
                    Box(2.f, Face);
                    for (int I{}; I < 3; ++I) {
                        const float Half{5.f - 1.5f * I};
                        List.AddSolidRect({TailX - Half, Y + H - 1 + 2 * I, 2 * Half, 2}, Edge, -1);
                        List.AddSolidRect({TailX - Half + 1, Y + H - 2 + 2 * I, 2 * Half - 2, 2}, Face, -1);
                    }
                    List.AddText({X, Y, W, H}, "왜요?", 16.f, HUDPalette::Key,
                                 Engine::EWidgetHorizontalAlignment::Center, Engine::EWidgetVerticalAlignment::Center, -1);
                    Occupied.push_back(Bounds);
                    break;
                }
            }
        }

        void SetAvailability(Engine::UButton* Button, bool Enabled) {
            if (!Button) return;
            Button->SetNormalColor(Enabled ? HUDPalette::Key : HUDPalette::Slot);
            Button->SetHoveredColor(Enabled ? HUDPalette::KeyHover : HUDPalette::Slot);
            Button->SetPressedColor(Enabled ? HUDPalette::Mint : HUDPalette::Slot);
            if (auto* Label{CoreUObject::Cast<Engine::UTextBlock>(Button->GetContent())})
                Label->SetColorAndOpacity(Enabled ? HUDPalette::Ink : HUDPalette::Sub);
        }

        void TintCommandPart(Engine::UWidget* Widget, const FVector4& Color) {
            if (auto* Label{CoreUObject::Cast<Engine::UTextBlock>(Widget)})
                Label->SetColorAndOpacity(Color);
            else if (auto* Icon{CoreUObject::Cast<Engine::UImage>(Widget)})
                Icon->SetColorAndOpacity(Color);
        }
    }

    float ATDBattlefieldHUD::GetHUDScale(const FVector2& Size) const {
        if (Size.x <= 0 || Size.y <= 0) {
            return 1.0f;
        }
        return std::min(Size.x / 1280.0f, Size.y / 720.0f) * (IsGameMenuOpen() ? 1.f : mPreferences.HUD / 100.f);
    }

    void ATDBattlefieldHUD::CollectHUDDrawCommands(Engine::FWidgetDrawList& OutDrawList, const FVector2& ViewportSize, const Engine::FSceneView* View) const {
        if (!IsHUDVisible()) {
            return;
        }
        const float Scale{GetHUDScale(ViewportSize)};
        const FVector2 LayoutSize{ViewportSize / Scale};
        if (!IsGameMenuOpen()) LayoutArmyGrid(LayoutSize);
        const auto First{OutDrawList.GetCommands().size()};
        Engine::AGameHUD::CollectHUDDrawCommands(OutDrawList, LayoutSize, View);
        if (IsGameMenuOpen()) {
            DrawSettingsPreview(OutDrawList, LayoutSize);
            OutDrawList.ScaleCommandsFrom(First, Scale);
            return;
        }
        if (View != nullptr) {
            if (mCommandSounds) mCommandSounds->SetView(View->mViewProjection, View->mSize);
            auto LayoutView{*View};
            LayoutView.mSize = LayoutSize;
            DrawDeploymentGrid(OutDrawList, LayoutView);
            DrawCombatantHUD(OutDrawList, LayoutView);
            DrawMinimap(OutDrawList, LayoutView);
            DrawPointerHint(OutDrawList, LayoutView);
        }
        if (const auto* Button{mHoveredCommand.Get()}; Button && Button->IsRendered()) {
            const auto Rect{Button->ComputeRect({0, 0, LayoutSize.x, LayoutSize.y})};
            constexpr float Width{2};
            const int Layer{Button->GetZOrder() + 4};
            OutDrawList.AddSolidRect({Rect.mX, Rect.mY, Rect.mWidth, Width}, HUDPalette::Mint, Layer);
            OutDrawList.AddSolidRect({Rect.mX, Rect.mY + Rect.mHeight - Width, Rect.mWidth, Width}, HUDPalette::Mint, Layer);
            OutDrawList.AddSolidRect({Rect.mX, Rect.mY, Width, Rect.mHeight}, HUDPalette::Mint, Layer);
            OutDrawList.AddSolidRect({Rect.mX + Rect.mWidth - Width, Rect.mY, Width, Rect.mHeight}, HUDPalette::Mint, Layer);
        }
        DrawArmySlotAccents(OutDrawList, LayoutSize);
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
        const FVector4 Edge{HUDPalette::Mint};
        OutDrawList.AddSolidRect({X, Y, Width, Height}, {HUDPalette::Mint.x, HUDPalette::Mint.y, HUDPalette::Mint.z, 0.17f}, -1);
        const float Horizontal{std::min(Thickness, Height)}, Vertical{std::min(Thickness, Width)};
        OutDrawList.AddSolidRect({X, Y, Width, Horizontal}, Edge, -1);
        OutDrawList.AddSolidRect({X, Y + Height - Horizontal, Width, Horizontal}, Edge, -1);
        OutDrawList.AddSolidRect({X, Y, Vertical, Height}, Edge, -1);
        OutDrawList.AddSolidRect({X + Width - Vertical, Y, Vertical, Height}, Edge, -1);
    }

    void ATDBattlefieldHUD::DrawCombatantHUD(Engine::FWidgetDrawList& DrawList, const Engine::FSceneView& View) const {
        const auto* Mode{ATDGameMode::Get(this)};
        if (!Mode || Mode->IsGameOver()) return;

        const Engine::FWidgetRect Viewport{0, 0, View.mSize.x, View.mSize.y};
        std::vector<FVector2> coachHeads;
        std::vector<Engine::FWidgetRect> Occupied;
        const auto DrawBar = [&](const Engine::FWidgetRect& Rect, const UHealthComponent& Health, int Layer) {
            const bool Enemy{Health.GetTeam() == ETeam::Enemy};
            const float Fraction{std::clamp(Health.GetHP() / Health.GetMaxHP(), 0.f, 1.f)};
            const float Fill{(Rect.mWidth - 2) * Fraction};
            DrawList.AddSolidRect(Rect, HUDPalette::Slot, Layer);
            const Engine::FWidgetRect Inside{Rect.mX + 1, Rect.mY + 1, Fill, Rect.mHeight - 2};
            DrawList.AddSolidRect(Inside, Enemy ? HUDPalette::Enemy : (Fraction <= WarningHealthFraction ? HUDPalette::Alert : HUDPalette::Mint), Layer);
            if (Enemy) {
                const float Step{Inside.mHeight + 4};
                for (float X{Inside.mX}; X < Inside.mX + Fill; X += Step) {
                    DrawList.AddLine({X, Inside.mY + Inside.mHeight}, {X + Inside.mHeight, Inside.mY}, 1, Inside, HUDPalette::Ink, Layer);
                }
            }
        };
        for (const auto* Health : Mode->GetCombatants()) {
            const auto* Owner{Health ? Health->GetOwner() : nullptr};
            if (!Owner || !Owner->IsVisible() || Owner->IsPendingDestroy() || Health->IsDead() || Health->GetMaxHP() <= 0 || Health->GetTeam() == ETeam::Neutral) continue;
            const bool Inspected{Owner == mHealthCardTarget.Get()};
            if (Inspected) {
                const auto* Name{mSelectionLabel.Get()};
                if (Name && Name->IsRendered()) {
                    const auto Card{Name->ComputeRect(Viewport)};
                    DrawBar({Card.mX, Card.mY + Card.mHeight + 10.f, Card.mWidth, 8.f}, *Health, 3);
                    const auto HP{std::format("HP  {} / {}", static_cast<int>(std::ceil(Health->GetHP())), static_cast<int>(std::ceil(Health->GetMaxHP())))};
                    DrawList.AddText({Card.mX, Card.mY + Card.mHeight + 23.f, Card.mWidth, 21.f}, HP, 16, HUDPalette::Key,
                                     Engine::EWidgetHorizontalAlignment::Left, Engine::EWidgetVerticalAlignment::Center, 3);
                }
            }

            FVector Feet{Owner->GetActorLocation()};
            const auto* Character{CoreUObject::Cast<Engine::ACharacter>(Owner)};
            if (Character && Character->GetCapsuleComponent()) Feet.z -= Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight().GetBase();
            const FVector4 Clip{FVector4{Feet, 1} * View.mViewProjection};
            if (Clip.w <= 0.00001f || Clip.z < 0 || Clip.z > Clip.w || std::abs(Clip.x) > Clip.w || std::abs(Clip.y) > Clip.w) continue;
            FVector2 Pixel{(1 + Clip.x / Clip.w) * View.mSize.x * 0.5f, (1 - Clip.y / Clip.w) * View.mSize.y * 0.5f};
            bool Building{};
            float SelectedRadius{};
            for (const auto& Part : Owner->GetComponents()) {
                if (CoreUObject::Cast<UTDBuildingComponent>(Part.get())) Building = true;
                if (const auto* Command{CoreUObject::Cast<UCommandableComponent>(Part.get())}; Command && Command->IsSelected()) {
                    SelectedRadius = Command->GetSelectRadius();
                }
            }
            const auto* Unit{CoreUObject::Cast<ATDUnit>(Owner)};
            if (const auto* coach = CoreUObject::Cast<ATDCoach>(Owner);
                coach && coach->IsAsking() && coach->GetCapsuleComponent() && Health->GetTeam() == ETeam::Ally) {
                FVector2 head;
                if (Core::Math::Project(coach->GetActorLocation() + FVector{0, 0, coach->GetCapsuleComponent()->GetScaledCapsuleHalfHeight().GetBase()},
                                        View.mViewProjection, View.mSize, head)) coachHeads.push_back(head);
            }
            if (Unit && Unit->GetCoachEntryTimeRemaining() > 0) {
                FVector2 Head;
                if (Core::Math::Project(Owner->GetActorLocation() + FVector{0, 0, 1.2f}, View.mViewProjection, View.mSize, Head)) {
                    Head.y += 12 * Unit->GetCoachEntryTimeRemaining();
                    const FVector2 Tip{Head.x, Head.y - 12};
                    for (const bool Outline : {true, false}) {
                        const float Width{Outline ? 4.5f : 2.5f};
                        const auto Color{Outline ? HUDPalette::Ink : HUDPalette::MintHover};
                        DrawList.AddLine(Head, Tip, Width, Viewport, Color, -1);
                        DrawList.AddLine(Tip, Tip + FVector2{-4, 4}, Width, Viewport, Color, -1);
                        DrawList.AddLine(Tip, Tip + FVector2{4, 4}, Width, Viewport, Color, -1);
                    }
                }
            }
            const bool Stunned{Unit && Unit->IsQuestionStunned()};
            if (!Building && SelectedRadius <= 0 && !Inspected && !Stunned && Owner != mPointerHintTarget.Get() && Health->GetHP() >= Health->GetMaxHP()) continue;
            if (SelectedRadius > 0) {
                const FVector Facing{View.mForward.x, View.mForward.y, 0};
                FVector2 Edge;
                if (Core::Math::Project(Feet - Facing.Normalized() * SelectedRadius, View.mViewProjection, View.mSize, Edge)) {
                    Pixel.y = std::max(Pixel.y, Edge.y);
                }
            }
            if (Building) {
                // Attach at the front edge of the projected footprint, below the visible model.
                for (const auto& Part : Owner->GetComponents()) {
                    const auto* Geometry{CoreUObject::Cast<Engine::UStaticMeshComponent>(Part.get())};
                    if (!Geometry || Geometry->IsHiddenInGame()) continue;
                    const auto Box{Geometry->GetWorldBounds()};
                    for (float X : {Box.mMinimum.x, Box.mMaximum.x}) {
                        for (float Y : {Box.mMinimum.y, Box.mMaximum.y}) {
                            FVector2 Corner;
                            if (Core::Math::Project({X,Y,Feet.z}, View.mViewProjection, View.mSize, Corner)) Pixel.y = std::max(Pixel.y,Corner.y);
                        }
                    }
                }
            }
            const bool Tower{CoreUObject::Cast<ATDTower>(Owner) != nullptr};
            const float Width{Tower ? 40.f : (Building ? 60.f : 36.f)};
            const Engine::FWidgetRect Bar{Pixel.x - Width * 0.5f, Pixel.y + 3, Width, Building && !Tower ? 7.f : 5.f};
            if (!Viewport.Contains(Bar.mX,Bar.mY) || !Viewport.Contains(Bar.mX + Bar.mWidth,Bar.mY + Bar.mHeight)) continue;
            DrawBar(Bar, *Health, -2);
            Occupied.push_back(Bar);
            if (Stunned) {
                const Engine::FWidgetRect Badge{Bar.mX + Width + 2, Bar.mY - 5, 15, 15};
                Occupied.push_back(Badge);
                DrawList.AddSolidRect(Badge, HUDPalette::Slot, -2);
                DrawList.AddText(Badge, "?", 14, HUDPalette::Mint, Engine::EWidgetHorizontalAlignment::Center,
                                 Engine::EWidgetVerticalAlignment::Center, -1);
            }
        }
        if (coachHeads.empty()) return;
        for (auto* Panel : {mConsole.Get(), mCommandDeck.Get(), mSelectionPanel.Get(), mArmyPanel.Get(), mMinimapFrame.Get(),
                            mStatusPanel.Get(), mProductionPanel.Get(), mNoticePanel.Get()}) {
            if (Panel && Panel->IsRendered()) Occupied.push_back(Panel->ComputeRect(Viewport));
        }
        DrawCoachQuestions(DrawList, Viewport, coachHeads, Occupied);
    }

    const char* ATDBattlefieldHUD::FindCombatPortrait(const Engine::AActor& Actor) {
        const auto& type = Actor.GetClass()->GetName();
        if (type == "ATDClaude") return "UI/Portraits/Claude.png";
        if (type == "ATDGemini") return "UI/Portraits/Gemini.png";
        if (type == "ATDGPT") return "UI/Portraits/GPT.png";
        if (type == "ATDChromeDino") return "UI/Portraits/ChromeDino.png";
        if (type == "ATDBase") return "UI/Icons/Headquarters.png";
        for (const auto& kind : Balance::BuildableTowers) {
            if (type == kind.ClassName) return kind.Icon;
        }
        return nullptr;
    }

    Asset::UTexture2D* ATDBattlefieldHUD::LoadPortrait(const Core::FString& Path) {
        auto* assets = GetWorld()->GetAssets();
        if (!assets || Path.empty()) return nullptr;

        Core::FString error;
        // GameUI는 샘플 색을 그대로 출력하므로 sRGB 디코딩을 끈 초상화 에셋을 우선한다.
        if (Path.starts_with("UI/Portraits/") && Path.ends_with(".png")) {
            if (auto* texture = assets->LoadTexture(Core::FilePath::FromUtf8(Path + ".masset"), error))
                return texture;
        }
        return assets->LoadTexture(Core::FilePath::FromUtf8(Path), error);
    }

    bool ATDBattlefieldHUD::SetHealthCardTarget(const CoreUObject::TObjectRef<Engine::AActor>& Target) {
        if (mHealthCardTarget.Get() != Target.Get()) mArmyLayoutCount = static_cast<size_t>(-1);
        mHealthCardTarget = Target;
        if (auto* Portrait{mSelectionPortrait.Get()}) {
            Asset::UTexture2D* Texture{};
            const auto* Actor{Target.Get()};
            const auto* Health{Combat::FindHealth(Actor)};
            const char* art = Actor ? FindCombatPortrait(*Actor) : nullptr;
            const bool allied = Health && Health->GetTeam() == ETeam::Ally;
            const bool alliedTower = allied && CoreUObject::Cast<ATDTower>(Actor);
            if (auto* frame = CoreUObject::Cast<Engine::UImage>(FindWidget("PortraitFrame"))) {
                const bool enemyUnit = Health && Health->GetTeam() == ETeam::Enemy && CoreUObject::Cast<ATDUnit>(Actor);
                frame->SetColorAndOpacity(enemyUnit ? HUDPalette::Enemy : HUDPalette::Slot);
            }
            if (alliedTower && art)
                SetCommandTexture("SelectedTowerIcon", art);
            if (Actor && !alliedTower && !(allied && CoreUObject::Cast<ATDBase>(Actor))) {
                Core::FString path{art ? art : ""};
                if (path.empty()) {
                    for (const auto& Part : Actor->GetComponents()) {
                        if (const auto* Command{CoreUObject::Cast<UCommandableComponent>(Part.get())}) {
                            path = Command->GetHudIconPath();
                            break;
                        }
                    }
                }
                Texture = LoadPortrait(path);
            }
            Portrait->SetTexture(Texture);
            ShowDecoration("SelectionPortrait", Texture != nullptr);
        }
        RefreshSelection();
        return true;
    }

    void ATDBattlefieldHUD::DrawPointerHint(Engine::FWidgetDrawList& DrawList, const Engine::FSceneView& View) const {
        const bool Placing{mPlacementHint.w != 0};
        const bool Blocked{mPlacementHint.w < 0};
        const bool Attack{!Placing && mOrderCursor.z == 2.0f};
        const bool Question{Attack && mQuestionTargeting};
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
            if (const auto* Capsule{CoreUObject::Cast<Engine::UCapsuleComponent>(Target->GetRootComponent())}) {
                const auto Box{Capsule->GetWorldBounds()};
                Low = Box.mMinimum;
                High = Box.mMaximum;
            }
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

        const float Width{Attack || Blocked ? 100.0f : 83.0f};
        constexpr float Height{24.0f};
        const float X{Anchor.x - Width * 0.5f}, Y{Anchor.y + (Placing ? 5.f : 14.f)};
        if (X < 0 || Y < 0 || X + Width > View.mSize.x || Y + Height > View.mSize.y
            || IsOverInfoPanel({X, Y}, View.mSize) || IsOverInfoPanel({X + Width, Y + Height}, View.mSize)) {
            return;
        }

        constexpr int Layer{-1};
        const FVector4 Accent{Blocked ? HUDPalette::Alert : HUDPalette::Mint};
        DrawList.AddSolidRect({X, Y, Width, Height}, {HUDPalette::Ink.x, HUDPalette::Ink.y, HUDPalette::Ink.z, 0.94f}, Layer);
        if (Blocked) {
            const Engine::FWidgetRect Clip{X, Y, Width, Height};
            DrawList.AddLine({X + 9, Y + 7}, {X + 19, Y + 17}, 2, Clip, Accent, Layer);
            DrawList.AddLine({X + 19, Y + 7}, {X + 9, Y + 17}, 2, Clip, Accent, Layer);
        } else {
            // 마우스 윤곽 안에서 해당 버튼 쪽만 채웁니다.
            DrawList.AddSolidRect({X + 8, Y + 4, 12, 16}, Accent, Layer);
            DrawList.AddSolidRect({X + 9, Y + 5, 10, 14}, HUDPalette::Ink, Layer);
            DrawList.AddSolidRect({X + (Attack && !Question ? 15 : 9), Y + 5, 4, 6}, Accent, Layer);
        }
        const char* Text{Placing ? (Blocked ? "BLOCKED" : "PLACE") : (Question ? "왜요?" : Attack ? "ATTACK" : "SELECT")};
        DrawList.AddText({X + 26, Y, Width - 30, Height}, Text, 14,
            HUDPalette::Key, Engine::EWidgetHorizontalAlignment::Left, Engine::EWidgetVerticalAlignment::Center, Layer);
    }

    bool ATDBattlefieldHUD::DrawsMouseCursor() const {
        return IsHUDVisible() && !IsGameMenuOpen() && mOrderCursor.z == 2.0f && mAttackCursorIcon.Get() != nullptr;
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
        for (const auto& Child : Panel->GetChildren()) {
            auto* Button{CoreUObject::Cast<Engine::UButton>(Child.get())};
            if (!Button) {
                continue;
            }
            Button->SetHoveredColor(HUDPalette::KeyHover);
            Button->SetPressedColor(HUDPalette::Mint);
            if (auto* Label{CoreUObject::Cast<Engine::UTextBlock>(Button->GetContent())}) {
                Label->SetColorAndOpacity(HUDPalette::Ink);
            }
        }
        mMinimapSlot = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("MinimapSlot")));
        mMinimapFrame = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("MinimapFrame")));
        mProductionPanel = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("ProductionPanel")));
        mProductionBar = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UProgressBar>(FindWidget("ProductionBar")));
        mAttackCursorIcon = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("AttackCursor")));
        mSelectionLabel = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UTextBlock>(FindWidget("SelectionInfo")));
        mSelectionPanel = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("SelectionPanel")));
        mSelectionPortrait = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("SelectionPortrait")));
        mConsole = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("Console")));
        if (auto* Console{mConsole.Get()}) {
            Console->SetOffsets(0, 0, 0, 198.f);
            Console->SetVisibility(Engine::ESlateVisibility::HitTestInvisible);
        }
        mCommandDeck = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("CommandDeck")));

        mStatusPanel = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("StatusPanel")));
        mNoticePanel = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("NoticePanel")));

        constexpr std::array Names{"AttackMove", "Stop", "BuildingAction", "BuildButton", "HealBuildButton", "DroneBuildButton", "LaserBuildButton", "PoolBuildButton", "TankBuildButton", "BuffBuildButton"};
        for (size_t Index{}; Index < Names.size(); ++Index) {
            auto* Button{CoreUObject::Cast<Engine::UButton>(FindWidget(Names[Index]))};
            mCommandButtons[Index] = CoreUObject::MakeObjectRef(Button);
        }

        if (auto* Restart{CoreUObject::Cast<Engine::UButton>(FindWidget("RestartButton"))}) {
            Restart->GetOnClicked().Add([this]() { mPendingAction = "Restart"; });
        }
        if (auto* Home{CoreUObject::Cast<Engine::UButton>(FindWidget("HomeBaseButton"))}) {
            Home->GetOnClicked().Add([this]() { mPendingAction = "HomeBase"; });
        }
        if (auto* Army{CoreUObject::Cast<Engine::UButton>(FindWidget("SelectArmyButton"))}) {
            Army->GetOnClicked().Add([this]() { mPendingAction = "SelectArmy"; });
        }
        if (auto* Build{CoreUObject::Cast<Engine::UButton>(FindWidget("BuildButton"))}) {
            Build->GetOnClicked().Add([this]() {
                mPendingAction = mBuildEnabled ? "Build" : "Denied";
            });
        }
        if (auto* Build{CoreUObject::Cast<Engine::UButton>(FindWidget("HealBuildButton"))}) {
            Build->GetOnClicked().Add([this]() {
                mPendingAction = mHealBuildEnabled ? "BuildHeal" : "Denied";
            });
        }
        if (auto* Build{CoreUObject::Cast<Engine::UButton>(FindWidget("DroneBuildButton"))}) {
            Build->GetOnClicked().Add([this]() {
                mPendingAction = mDroneBuildEnabled ? "BuildDrone" : "Denied";
            });
        }
        if (auto* Build{CoreUObject::Cast<Engine::UButton>(FindWidget("LaserBuildButton"))}) {
            Build->GetOnClicked().Add([this]() {
                mPendingAction = mLaserBuildEnabled ? "BuildLaser" : "Denied";
            });
        }
        if (auto* Build{CoreUObject::Cast<Engine::UButton>(FindWidget("PoolBuildButton"))}) {
            Build->GetOnClicked().Add([this]() {
                mPendingAction = mPoolBuildEnabled ? "BuildPool" : "Denied";
            });
        }
        if (auto* Build{CoreUObject::Cast<Engine::UButton>(FindWidget("TankBuildButton"))}) {
            Build->GetOnClicked().Add([this]() {
                mPendingAction = mTankBuildEnabled ? "BuildTank" : "Denied";
            });
        }
        if (auto* Build{CoreUObject::Cast<Engine::UButton>(FindWidget("BuffBuildButton"))}) {
            Build->GetOnClicked().Add([this]() {
                mPendingAction = mBuffBuildEnabled ? "BuildBuff" : "Denied";
            });
        }

        if (auto* Action{CoreUObject::Cast<Engine::UButton>(FindWidget("BuildingAction"))}) {
            Action->GetOnClicked().Add([this]() {
                mPendingAction = mActionEnabled ? "Building" : "Denied";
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
        if (auto* Button{CoreUObject::Cast<Engine::UButton>(FindWidget("CoachQuestion"))}) {
            mCommandButtons[QuestionButtonIndex] = CoreUObject::MakeObjectRef(Button);
            Button->GetOnClicked().Add([this]() { mPendingAction = "CoachQuestion"; });
        }
        mArmyPanel = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("ArmyPanel")));
        mArmyReserve = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UImage>(FindWidget("ArmyReserve")));
        RefreshSelection();
        BindDeploymentControls();
        InitializeMenu(Widget);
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
        if (mMenuWidget.IsValid() && !Text.empty()) {
            OpenMenu(EMenu::Result);
            return true;
        }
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
        if (Text != mStatusInfo && Text.starts_with("WAVE ") && Text.size() > 5 && Text.back() >= '0' && Text.back() <= '9') {
            PlayCue(L"Wave.wav");
        }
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
        LayoutCommandCost("Build", Text);
        return true;
    }

    bool ATDBattlefieldHUD::SetActionPrice(const Core::FString& Text) {
        mActionPrice = Text;
        LayoutCommandCost("Action", Text);
        return true;
    }

    void ATDBattlefieldHUD::LayoutCommandCost(const Core::FString& Prefix, const Core::FString& Price) {
        const auto* Button{FindWidget(Prefix == "Action" ? "BuildingAction" : Prefix + "Button")};
        SetCommandPriceRow(Prefix, Price, Button, Price == "LOCK");
        if (!Button) return;
        const bool HasPrice{!Price.empty()};
        const auto Rect{Button->ComputeRect({})};
        const float CenterX{Rect.mX + Rect.mWidth * .5f};
        const float ArtSize{HasPrice ? 22.f : 25.f};
        const float ArtTop{Rect.mY + (HasPrice ? 2.f : 7.f)};
        auto placeArt = [&](const char* Name, float VerticalCorrection) {
            if (auto* Image{FindWidget(Name)})
                Image->SetOffsets(CenterX - ArtSize * .5f, ArtTop + VerticalCorrection, ArtSize, ArtSize);
        };
        if (Prefix != "Action") {
            placeArt(Prefix == "HealBuild" ? "HealTowerIcon" : Prefix == "DroneBuild" ? "DroneTowerIcon"
                    : Prefix == "LaserBuild" ? "LaserTowerIcon" : Prefix == "PoolBuild" ? "PoolTowerIcon" : Prefix == "TankBuild" ? "TankTowerIcon" : Prefix == "BuffBuild" ? "BuffTowerIcon" : "TowerIcon", 0.f);
        } else {
            placeArt("InfantryActionIcon", 0.f);
            placeArt("UpgradeActionIcon", ArtSize * .04f);
        }
        if (auto* Label{FindWidget(Prefix + "Caption")})
            Label->SetOffsets(Rect.mX, Rect.mY + (HasPrice ? 24.f : 33.f), Rect.mWidth, 12.f);
    }

    void ATDBattlefieldHUD::SetCommandPriceRow(const Core::FString& Prefix, const Core::FString& Price, const Engine::UWidget* Button, bool Muted) {
        SetWidgetText(Prefix + "Price", Price);
        const bool Shortfall{Price.starts_with("NEED ")};
        const bool HasCoin{!Price.empty() && Price.front() >= '0' && Price.front() <= '9'};
        ShowDecoration(Prefix + "Coin", HasCoin);
        if (Price.empty() || !Button) return;
        const auto Rect{Button->ComputeRect({})};
        const float CenterX{Rect.mX + Rect.mWidth * .5f};
        if (auto* Label{FindWidget(Prefix + "Price")}) {
            TintCommandPart(Label, Shortfall ? HUDPalette::Alert : (Muted ? HUDPalette::Sub : HUDPalette::Ink));
            // Bebas Neue digits share a 0.4 em advance in the bundled atlas.
            const float Advance{5.6f * static_cast<float>(Price.size())};
            constexpr float CoinSize{11.f}, Gap{2.f};
            const float GroupLeft{CenterX - (CoinSize + Gap + Advance) * .5f};
            Label->SetOffsets(HasCoin ? GroupLeft + CoinSize + Gap : Rect.mX, Rect.mY + 36.f,
                              HasCoin ? Advance : Rect.mWidth, 14.f);
            if (HasCoin) {
                if (auto* Coin{FindWidget(Prefix + "Coin")})
                    Coin->SetOffsets(GroupLeft, Rect.mY + 37.8f, CoinSize, CoinSize);
            }
        }
    }

    bool ATDBattlefieldHUD::SetActionIcon(const Core::FString& Name) {
        if (mActionIcon != Name && mHoveredCommand.Get() == mCommandButtons[2].Get()) {
            mHoverSeconds = 0.0f;
        }
        mActionIcon = Name;
        if (Name == "Train" || Name == "Infantry")
            SetCommandTexture("InfantryActionIcon", Name == "Train" ? "UI/Icons/Deploy.png" : "UI/Icons/Trainee.png");
        ShowDecoration("InfantryActionIcon", Name == "Infantry" || Name == "Train");
        ShowDecoration("UpgradeActionIcon", Name == "Upgrade");
        return true;
    }

    bool ATDBattlefieldHUD::SetTowerSelected(bool Selected) {
        mTowerSelected = Selected;
        ShowDecoration("SelectedTowerIcon", Selected);
        RefreshSelection();
        return true;
    }

    bool ATDBattlefieldHUD::SetBaseSelected(bool Selected) {
        mBaseSelected = Selected;
        ShowDecoration("SelectedBasePortrait", Selected);
        RefreshSelection();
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
        const bool Navigation{Text == "BACK" || Text == "CANCEL"};
        if (!Navigation) {
            auto* Button{mCommandButtons[3].Get()};
            if (const auto* Slot{FindWidget("CommandSlot4")}; Button && Slot) {
                const auto Cell{Slot->ComputeRect({})};
                Button->SetOffsets(Cell.mX + Cell.mWidth - 2.f, Cell.mY + Cell.mHeight - 2.f, Cell.mWidth - 4.f, Cell.mHeight - 4.f);
            }
            LayoutCommandCost("Build", mBuildPrice);
        }
        if (!Text.empty()) SetCommandTexture("TowerIcon", Text == "CANCEL" ? "UI/Icons/Cancel.png" : Text == "BACK" ? "UI/Icons/Back.png" : "UI/Icons/Tower.png");
        SetWidgetText("BuildButton", Text);
        SetWidgetText("BuildCaption", Text == "BACK" ? "뒤로" : Text == "CANCEL" ? "취소" : Text);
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
        SetAvailability(mCommandButtons[3].Get(), Enabled);
        for (const auto* Name : {"BuildCaption", "TowerIcon"})
            TintCommandPart(FindWidget(Name), Enabled ? HUDPalette::Ink : HUDPalette::Sub);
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
        LayoutCommandCost("HealBuild", Text);
        return true;
    }

    bool ATDBattlefieldHUD::SetHealBuildEnabled(bool Enabled) {
        mHealBuildEnabled = Enabled;
        SetAvailability(mCommandButtons[4].Get(), Enabled);
        for (const auto* Name : {"HealBuildCaption", "HealTowerIcon"})
            TintCommandPart(FindWidget(Name), Enabled ? HUDPalette::Ink : HUDPalette::Sub);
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
        LayoutCommandCost("DroneBuild", Text);
        return true;
    }

    bool ATDBattlefieldHUD::SetDroneBuildEnabled(bool Enabled) {
        mDroneBuildEnabled = Enabled;
        SetAvailability(mCommandButtons[5].Get(), Enabled);
        for (const auto* Name : {"DroneBuildCaption", "DroneTowerIcon"})
            TintCommandPart(FindWidget(Name), Enabled ? HUDPalette::Ink : HUDPalette::Sub);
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
        LayoutCommandCost("LaserBuild", Text);
        return true;
    }

    bool ATDBattlefieldHUD::SetLaserBuildEnabled(bool Enabled) {
        mLaserBuildEnabled = Enabled;
        SetAvailability(mCommandButtons[6].Get(), Enabled);
        for (const auto* Name : {"LaserBuildCaption", "LaserTowerIcon"})
            TintCommandPart(FindWidget(Name), Enabled ? HUDPalette::Ink : HUDPalette::Sub);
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
        LayoutCommandCost("PoolBuild", Text);
        return true;
    }

    bool ATDBattlefieldHUD::SetPoolBuildEnabled(bool Enabled) {
        mPoolBuildEnabled = Enabled;
        SetAvailability(mCommandButtons[7].Get(), Enabled);
        for (const auto* Name : {"PoolBuildCaption", "PoolTowerIcon"})
            TintCommandPart(FindWidget(Name), Enabled ? HUDPalette::Ink : HUDPalette::Sub);
        return true;
    }

    bool ATDBattlefieldHUD::SetTankBuildInfo(const Core::FString& Text) {
        mTankBuildInfo = Text;
        SetWidgetText("TankBuildButton", Text);
        SetWidgetText("TankBuildCaption", Text);
        ShowDecoration("TankTowerIcon", !Text.empty());
        return true;
    }

    bool ATDBattlefieldHUD::SetTankBuildPrice(const Core::FString& Text) {
        mTankBuildPrice = Text;
        LayoutCommandCost("TankBuild", Text);
        return true;
    }

    bool ATDBattlefieldHUD::SetTankBuildEnabled(bool Enabled) {
        mTankBuildEnabled = Enabled;
        SetAvailability(mCommandButtons[8].Get(), Enabled);
        for (const auto* Name : {"TankBuildCaption", "TankTowerIcon"})
            TintCommandPart(FindWidget(Name), Enabled ? HUDPalette::Ink : HUDPalette::Sub);
        return true;
    }

    bool ATDBattlefieldHUD::SetBuffBuildInfo(const Core::FString& Text) {
        mBuffBuildInfo = Text;
        SetWidgetText("BuffBuildButton", Text);
        SetWidgetText("BuffBuildCaption", Text);
        ShowDecoration("BuffTowerIcon", !Text.empty());
        return true;
    }

    bool ATDBattlefieldHUD::SetBuffBuildPrice(const Core::FString& Text) {
        mBuffBuildPrice = Text;
        LayoutCommandCost("BuffBuild", Text);
        return true;
    }

    bool ATDBattlefieldHUD::SetBuffBuildEnabled(bool Enabled) {
        mBuffBuildEnabled = Enabled;
        SetAvailability(mCommandButtons[9].Get(), Enabled);
        for (const auto* Name : {"BuffBuildCaption", "BuffTowerIcon"})
            TintCommandPart(FindWidget(Name), Enabled ? HUDPalette::Ink : HUDPalette::Sub);
        return true;
    }

    bool ATDBattlefieldHUD::SetActionEnabled(bool Enabled) {
        mActionEnabled = Enabled;
        SetAvailability(mCommandButtons[2].Get(), Enabled);
        for (const auto* Name : {"ActionCaption", "InfantryActionIcon", "UpgradeActionIcon"})
            TintCommandPart(FindWidget(Name), Enabled ? HUDPalette::Ink : HUDPalette::Sub);
        return true;
    }

    bool ATDBattlefieldHUD::SetQuestionTargeting(bool Targeting) {
        mQuestionTargeting = Targeting;
        return SetQuestionCooldown(mQuestionCooldown);
    }

    bool ATDBattlefieldHUD::SetQuestionCooldown(float Seconds) {
        auto* Button{mCommandButtons[QuestionButtonIndex].Get()};
        if (!Button) return false;
        const bool Visible{Seconds >= 0};
        // 기본 명령판 맨 왼쪽 위 칸은 코치의 질문 명령이다.
        mQuestionCooldown = Seconds;
        Button->SetVisibility(Visible ? Engine::ESlateVisibility::Visible : Engine::ESlateVisibility::Collapsed);
        SetAvailability(Button, Seconds <= 0);
        if (mQuestionTargeting && Seconds == 0) {
            Button->SetNormalColor(HUDPalette::Mint);
            Button->SetHoveredColor(HUDPalette::MintHover);
        }
        SetWidgetText("CoachQuestionCaption", !Visible ? "" : Seconds > 0 ? std::format("{}초", static_cast<int>(Seconds)) : "왜요?");
        for (const auto* Name : {"CoachQuestionCaption", "CoachQuestionIcon"})
            TintCommandPart(FindWidget(Name), Seconds > 0 ? HUDPalette::Key : HUDPalette::Ink);
        ShowDecoration("CoachQuestionSlot", Visible);
        ShowDecoration("CoachQuestionIcon", Visible);
        ShowDecoration("CoachQuestionKeyPlate", Visible && mPreferences.Keys);
        ShowDecoration("CoachQuestionKey", Visible && mPreferences.Keys);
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
        ShowDecoration("AttackMoveKey", Visible && mPreferences.Keys);
        ShowDecoration("AttackMoveKeyPlate", Visible && mPreferences.Keys);
        ShowDecoration("HomeKeyPlate", mPreferences.Keys);
        ShowDecoration("HomeBaseKey", mPreferences.Keys);
        ShowDecoration("SelectArmyKeyPlate", mPreferences.Keys);
        ShowDecoration("SelectArmyKey", mPreferences.Keys);
        ShowDecoration("StopKey", Visible && mPreferences.Keys);
        ShowDecoration("StopKeyPlate", Visible && mPreferences.Keys);
        for (const auto* Name : {"AttackMove", "Stop"}) {
            const Core::FString IconName{Core::FString{Name} + "Icon"};
            ShowDecoration(IconName, Visible);
            const auto* Button{FindWidget(Name)};
            auto* Icon{FindWidget(IconName)};
            if (Button && Icon) {
                const auto Rect{Button->ComputeRect({})};
                const auto& Slot{Icon->GetAnchorData()};
                const bool Attack{IconName == "AttackMoveIcon"};
                // The arrow on the target shifts the weighted center of its artwork.
                const float CenterX{Rect.mX + (Attack && mPreferences.Keys ? 21.f : Rect.mWidth * .5f)};
                Icon->SetOffsets(CenterX - Slot.mOffsetRight * (Attack ? .589f : .5f),
                    Rect.mY + Rect.mHeight * .5f - Slot.mOffsetBottom * (Attack ? .577f : .5f),
                    Slot.mOffsetRight, Slot.mOffsetBottom);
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

    void ATDBattlefieldHUD::AddArmySlot() {
        auto* Panel{mRootPanel.Get()};
        auto Button{CoreUObject::NewObject<Engine::UButton>()};
        auto Icon{CoreUObject::NewObject<Engine::UImage>()};
        auto HealthBar{CoreUObject::NewObject<Engine::UProgressBar>()};
        const size_t Index{mArmySlots.size()};
        const auto Name{"ArmySlot" + std::to_string(Index + 1)};
        auto configure = [&](Engine::UWidget* Widget, const Core::FString& Suffix, int Layer) {
            Widget->SetName(Name + Suffix);
            Widget->SetAnchors({0, 1}, {0, 1});
            Widget->SetVisibility(Engine::ESlateVisibility::Collapsed);
            Widget->SetZOrder(Layer);
        };
        configure(Button.get(), "", 2);
        configure(Icon.get(), "Icon", 3);
        configure(HealthBar.get(), "Health", 3);
        HealthBar->SetBackgroundColor(HUDPalette::Slot);
        HealthBar->SetBorderColor(HUDPalette::Ink);
        Button->GetOnClicked().Add([this, Index]() {
            const auto& Unit{mArmySlots[Index].Unit};
            if (Unit.IsValid() && Unit.Get() == mPressedCardUnit.Get()) {
                mArmyClickTarget = Unit;
                mPendingAction = "ArmySlot";
            }
        });
        FArmySlot Slot{};
        Slot.Button = CoreUObject::MakeObjectRef(Button.get());
        Slot.Icon = CoreUObject::MakeObjectRef(Icon.get());
        Slot.HealthBar = CoreUObject::MakeObjectRef(HealthBar.get());
        Panel->AddChild(std::move(Button));
        Panel->AddChild(std::move(Icon));
        Panel->AddChild(std::move(HealthBar));
        mArmySlots.push_back(std::move(Slot));
    }

    void ATDBattlefieldHUD::RefreshArmyGrid() {
        const auto* Mode{ATDGameMode::Get(this)};
        if (!Mode || !mArmyPanel.IsValid() || IsGameMenuOpen()) return;
        using Engine::ESlateVisibility;
        size_t Count{}, SelectedCount{};
        for (auto* Health : Mode->GetCombatants()) {
            if (!Health || Health->GetTeam() != ETeam::Ally || Health->IsDead()) continue;
            auto* Owner{Health->GetOwner()};
            if (!Owner || Owner->IsPendingDestroy() || !Owner->IsVisible()) continue;
            for (const auto& Part : Owner->GetComponents()) {
                auto* Command{CoreUObject::Cast<UCommandableComponent>(Part.get())};
                if (!Command) continue;
                if (Count == mArmySlots.size()) AddArmySlot();
                auto& Slot{mArmySlots[Count++]};
                Slot.Unit = CoreUObject::MakeObjectRef(Owner);
                Slot.Selected = Command->IsSelected();
                if (Slot.Selected) ++SelectedCount;
                const auto& LabColor{Command->GetLabStripeColor()};
                auto* Button{Slot.Button.Get()};
                auto* Icon{Slot.Icon.Get()};
                auto* Bar{Slot.HealthBar.Get()};
                Button->SetVisibility(ESlateVisibility::Visible);
                Button->SetNormalColor(Slot.Selected ? HUDPalette::Mint : HUDPalette::Sub);
                Button->SetHoveredColor(Slot.Selected ? HUDPalette::MintHover : HUDPalette::KeyHover);
                Button->SetPressedColor(HUDPalette::Mint);
                Icon->SetVisibility(ESlateVisibility::HitTestInvisible);
                Bar->SetVisibility(ESlateVisibility::HitTestInvisible);
                Core::FString Path{Command->GetHudIconPath()};
                bool usePortraitColor{};
                size_t Tier{};
                for (const auto& Kind : Balance::ProducibleUnits) {
                    if (Command->GetUnitName() == Kind.DisplayName) {
                        usePortraitColor = LabColor.w == 0 && !Path.empty() && Path != Kind.Portrait && Path != Kind.Icon;
                        if (!usePortraitColor) Path = Kind.Icon;
                        Tier = static_cast<size_t>(Kind.Tier);
                        break;
                    }
                }
                if (Slot.Tier != Tier || (Slot.LabStripeColor.w > 0) != (LabColor.w > 0)) {
                    mArmyLayoutCount = static_cast<size_t>(-1);
                }
                Slot.Tier = Tier;
                Slot.LabStripeColor = LabColor;
                if (Slot.IconPath != Path || !Icon->GetTexture()) {
                    auto* Assets{GetWorld()->GetAssets()};
                    Core::FString Error;
                    auto* Texture{Assets && !Path.empty() ? Assets->LoadTexture(Core::FilePath::FromUtf8(Path), Error) : nullptr};
                    Icon->SetColorAndOpacity(Texture && usePortraitColor ? FVector4{1, 1, 1, 1} : HUDPalette::Ink);
                    if (!Texture && Assets) Texture = Assets->LoadTexture("UI/Portraits/Trainee.png", Error);
                    Icon->SetTexture(Texture);
                    Slot.IconPath = Path;
                }
                const float Fraction{Health->GetMaxHP() > 0 ? Health->GetHP() / Health->GetMaxHP() : 0};
                Bar->SetFillColor(Fraction <= WarningHealthFraction ? HUDPalette::Alert : HUDPalette::Mint);
                Bar->SetPercentImmediate(Fraction);
                break;
            }
        }
        for (size_t I{Count}; I < mArmyCount; ++I) {
            auto& Slot{mArmySlots[I]};
            Slot.Selected = false;
            Slot.Unit.Reset();
            Slot.Button.Get()->SetVisibility(ESlateVisibility::Collapsed);
            Slot.Icon.Get()->SetVisibility(ESlateVisibility::Collapsed);
            Slot.HealthBar.Get()->SetVisibility(ESlateVisibility::Collapsed);
        }
        if (mArmyCount != Count || mSelectedArmyCount != SelectedCount) {
            mArmyCount = Count;
            mSelectedArmyCount = SelectedCount;
            RefreshSelection();
        }
    }

    void ATDBattlefieldHUD::LayoutArmyGrid(const FVector2& Size) const {
        auto* Panel{mArmyPanel.Get()};
        const auto* Map{mMinimapFrame.Get()};
        const auto* Deck{mCommandDeck.Get()};
        auto* Details{mSelectionPanel.Get()};
        if (!Panel || !Map || !Deck || !Details) return;
        const auto* Portrait{mSelectionPortrait.Get()};
        const bool HasPortrait{mBaseSelected || mTowerSelected || (Portrait && Portrait->IsRendered())};
        if (mArmyLayoutSize == Size && mArmyLayoutCount == mArmyCount && mArmyLayoutPortrait == HasPortrait) return;
        mArmyLayoutSize = Size;
        mArmyLayoutCount = mArmyCount;
        mArmyLayoutPortrait = HasPortrait;
        const Engine::FWidgetRect Viewport{0, 0, Size.x, Size.y};
        const auto MapRect{Map->ComputeRect(Viewport)};
        const auto DeckRect{Deck->ComputeRect(Viewport)};
        const float Left{MapRect.mX + MapRect.mWidth + 10.f}, Right{DeckRect.mX - 10.f};
        const float Bottom{std::min(MapRect.mY + MapRect.mHeight, DeckRect.mY + DeckRect.mHeight) - Size.y};
        std::array<size_t, 3> Counts{};
        for (size_t I{}; I < mArmyCount; ++I) ++Counts[mArmySlots[I].Tier];
        // 미니맵부터 명령판까지 한 판을 유지한다. 선택을 바꿔도 병력 칸과 초상 위치는 같다.
        const float Width{Right - Left}, Height{MapRect.mHeight}, Top{Bottom - Height};
        Panel->SetOffsets(Left, Top, Width, Height);
        constexpr float DetailWidth{424.f}, PortraitSize{168.f};
        const float DetailX{Right - DetailWidth - 6.f};
        const float Start{Left + ArmyInset + TierLabelWidth};
        const float Available{std::max(1.f, DetailX - ArmyInset - Start)};
        const float GridTop{Top + (Height - 3.f * ArmyRowPitch) * .5f};
        Details->SetOffsets(DetailX, Top + 6.f, DetailWidth, Height - 12.f);

        const float PortraitX{Right - 6.f - ArmyInset - PortraitSize};
        const float PortraitY{Top + (Height - PortraitSize) * .5f};
        if (auto* Frame{FindWidget("PortraitFrame")}) Frame->SetOffsets(PortraitX, PortraitY, PortraitSize, PortraitSize);
        for (const auto* Name : {"SelectedBasePortrait", "SelectedTowerIcon", "SelectionPortrait"}) {
            if (auto* Image{FindWidget(Name)})
                Image->SetOffsets(PortraitX + 3.f, PortraitY + 3.f, PortraitSize - 6.f, PortraitSize - 6.f);
        }
        const float TextX{DetailX + 18.f}, TextWidth{PortraitX - 16.f - TextX};
        if (auto* Label{mSelectionLabel.Get()}) {
            Label->SetFontSize(20.f);
            Label->SetOffsets(TextX, PortraitY + 10.f, TextWidth, 28.f);
        }
        if (auto* Upgrade{CoreUObject::Cast<Engine::UTextBlock>(FindWidget("UpgradeInfo"))}) {
            Upgrade->SetFontSize(15.f);
            Upgrade->SetOffsets(TextX, PortraitY + 91.f, TextWidth, 66.f);
        }

        // Each tier keeps its own band, even when empty. Only a crowded band packs more tightly.
        std::array<size_t, 3> Columns{};
        std::array<float, 3> Pitches{};
        for (size_t T{}; T < Counts.size(); ++T) {
            const size_t Count{std::max<size_t>(Counts[T], 1)};
            for (size_t Rows{1}; ArmyRowPitch / Rows > Pitches[T]; ++Rows) {
                const size_t Cols{1 + (Count - 1) / Rows};
                const float Fit{std::min(ArmyRowPitch / Rows, Available / Cols)};
                if (Fit > Pitches[T]) {
                    Columns[T] = Cols;
                    Pitches[T] = Fit;
                }
                if (Rows == Count) break;
            }
        }
        const auto Middle{static_cast<size_t>(Balance::EArmyTier::Medium)};
        if (auto* Reserve{mArmyReserve.Get()}) {
            Reserve->SetVisibility(Engine::ESlateVisibility::Collapsed);
            const float Cell{Pitches[Middle] * .93f};
            Reserve->SetOffsets(Start, GridTop + Middle * ArmyRowPitch, Cell, Cell);
        }
        std::array<size_t, 3> Placed{};
        for (size_t I{}; I < mArmyCount; ++I) {
            const auto& Slot{mArmySlots[I]};
            const auto T{Slot.Tier}, Index{Placed[T]++};
            const float Pitch{Pitches[T]}, Cell{Pitch * .93f};
            const float X{Start + (Index % Columns[T]) * Pitch};
            const float Y{GridTop + T * ArmyRowPitch + (Index / Columns[T]) * Pitch};
            Slot.Button.Get()->SetOffsets(X, Y, Cell, Cell);
            const bool HasStripe{Slot.LabStripeColor.w > 0};
            const float Art{Cell * (HasStripe ? .78f : .66f)};
            const float IconCenterX{X + Cell * (HasStripe ? .55f : .5f)};
            Slot.Icon.Get()->SetOffsets(IconCenterX - Art * .5f, Y + .055f * Cell, Art, Art);
            auto* Bar{Slot.HealthBar.Get()};
            Bar->SetBorderThickness(Cell * .025f);
            Bar->SetOffsets(X + .1f * Cell, Y + .78f * Cell, .8f * Cell, .135f * Cell);
        }
    }

    void ATDBattlefieldHUD::DrawArmySlotAccents(Engine::FWidgetDrawList& List, const FVector2& Size) const {
        const Engine::FWidgetRect Viewport{0, 0, Size.x, Size.y};
        const auto* Panel{mArmyPanel.Get()};
        const auto* Reserve{mArmyReserve.Get()};
        if (Panel && Reserve && mSelectionPanel.IsValid() && mSelectionLabel.IsValid() && Panel->IsRendered()) {
            const auto Frame{Panel->ComputeRect(Viewport)}, Middle{Reserve->ComputeRect(Viewport)};
            using H = Engine::EWidgetHorizontalAlignment;
            using V = Engine::EWidgetVerticalAlignment;
            const int Layer{Panel->GetZOrder() + 1};
            const auto Details{mSelectionPanel.Get()->ComputeRect(Viewport)};
            const float Left{Frame.mX + ArmyInset}, Width{Details.mX - ArmyInset - Left};
            const float FirstRow{Middle.mY - ArmyRowPitch};
            constexpr std::array TierNames{"초급", "중급", "상급"};
            std::array<size_t, 3> Counts{}, Selected{};
            for (size_t I{}; I < mArmyCount; ++I) {
                const auto& Slot{mArmySlots[I]};
                ++Counts[Slot.Tier];
                if (Slot.Selected) ++Selected[Slot.Tier];
            }
            for (size_t I{}; I < TierNames.size(); ++I) {
                const float Y{FirstRow + I * ArmyRowPitch};
                const auto& Color{Selected[I] ? HUDPalette::Mint : HUDPalette::Sub};
                List.AddText({Left, Y + 7.f, TierLabelWidth - 8.f, 21.f}, TierNames[I], 15, Color, H::Center, V::Center, Layer);
                List.AddText({Left, Y + 28.f, TierLabelWidth - 8.f, 24.f}, std::to_string(Counts[I]), 18,
                             Counts[I] ? HUDPalette::Key : HUDPalette::Sub, H::Center, V::Center, Layer);
            }
            for (float Y : {Middle.mY - 2.f, Middle.mY + ArmyRowPitch - 2.f})
                List.AddSolidRect({Left, Y, Width, 1.f}, HUDPalette::Slot, Layer);

            // 여러 기를 선택했을 때는 특정 유닛의 초상 대신 부대 아이콘과 등급별 구성을 보여 준다.
            if (!mArmyLayoutPortrait && !mHealthCardTarget.IsValid()) {
                const auto Card{mSelectionLabel.Get()->ComputeRect(Viewport)};
                const auto* Icon{CoreUObject::Cast<Engine::UImage>(FindWidget("SelectArmyIcon"))};
                if (Icon && Icon->GetTexture()) {
                    List.AddTexturedRect({Details.mX + Details.mWidth - 152.f, Details.mY + 45.f, 112.f, 112.f},
                                         Icon->GetTexture(), {0, 0, 1, 1}, HUDPalette::Sub, 2);
                }
                const auto& Group{mSelectedArmyCount ? Selected : Counts};
                for (size_t I{}; I < Group.size(); ++I) {
                    const float Y{Card.mY + 42.f + I * 32.f};
                    List.AddText({Card.mX, Y, 42.f, 22.f}, TierNames[I], 14, HUDPalette::Sub, H::Left, V::Center, 2);
                    List.AddText({Card.mX + Card.mWidth - 46.f, Y, 46.f, 22.f}, std::format("{}기", Group[I]), 15,
                                 HUDPalette::Key, H::Right, V::Center, 2);
                    const float Track{Card.mWidth - 94.f};
                    List.AddSolidRect({Card.mX + 44.f, Y + 8.f, Track, 6.f}, HUDPalette::Slot, 2);
                    const auto Total{mSelectedArmyCount ? mSelectedArmyCount : mArmyCount};
                    if (Total && Group[I])
                        List.AddSolidRect({Card.mX + 44.f, Y + 8.f, Track * Group[I] / Total, 6.f}, HUDPalette::Mint, 3);
                }
            }
        }
        for (size_t I{}; I < mArmyCount; ++I) {
            const auto& Slot{mArmySlots[I]};
            const auto* Button{Slot.Button.Get()};
            if (!Button || !Button->IsRendered()) continue;
            const auto R{Button->ComputeRect({0, 0, Size.x, Size.y})};
            const int Layer{Button->GetZOrder() + 4};
            if (Slot.LabStripeColor.w > 0) {
                List.AddSolidRect({R.mX + R.mWidth * .10f, R.mY + R.mHeight * .18f,
                                   R.mWidth * .065f, R.mHeight * .42f}, Slot.LabStripeColor, Layer);
            }
            if (!Slot.Selected) continue;
            const float W{std::min(2.f, R.mWidth * .06f)};
            List.AddSolidRect({R.mX, R.mY, R.mWidth, W}, HUDPalette::Mint, Layer);
            List.AddSolidRect({R.mX, R.mY + R.mHeight - W, R.mWidth, W}, HUDPalette::Mint, Layer);
            List.AddSolidRect({R.mX, R.mY, W, R.mHeight}, HUDPalette::Mint, Layer);
            List.AddSolidRect({R.mX + R.mWidth - W, R.mY, W, R.mHeight}, HUDPalette::Mint, Layer);
        }
    }

    void ATDBattlefieldHUD::RefreshSelection() {
        const auto* Portrait{mSelectionPortrait.Get()};
        ShowDecoration("PortraitFrame", mTowerSelected || mBaseSelected || (Portrait && Portrait->IsRendered()));
        Core::FString Text{mBuildingInfo.empty() ? mSelectionInfo : mBuildingInfo};
        if (Text.empty()) {
            Text = mSelectedArmyCount ? std::format("선택 병력  {}기", mSelectedArmyCount)
                                      : std::format("보유 병력  {}기", mArmyCount);
        }
        if (auto* Label{mSelectionLabel.Get()}) {
            Label->SetText(Text);
            Label->SetVisibility(Engine::ESlateVisibility::HitTestInvisible);
        }
        if (auto* Panel{mSelectionPanel.Get()}) Panel->SetVisibility(Engine::ESlateVisibility::HitTestInvisible);
    }

    bool ATDBattlefieldHUD::IsOverInfoPanel(const FVector2& Position, const FVector2& ViewportSize) const {
        if (!IsHUDVisible()) {
            return false;
        }

        const Engine::FWidgetRect Viewport{0, 0, ViewportSize.x, ViewportSize.y};
        for (auto* Panel : {mConsole.Get(), mCommandDeck.Get(), mSelectionPanel.Get(), mArmyPanel.Get(), mMinimapFrame.Get(),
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
        DrawList.AddSolidRect(Rect, HUDPalette::FrameDeep, Depth);
        if (auto* Image{mMinimapImage.Get() ? mMinimapImage.Get() : mMinimapTerrain.get()}) {
            DrawList.AddTexturedRect(Rect, Image, {0, 0, 1, 1}, {1, 1, 1, 1}, Depth);
        }

        auto ToMinimap = [&](const FVector& WorldPosition) -> FVector2 {
            const auto UV{WorldToMap({WorldPosition.x, WorldPosition.y})};
            return {Rect.mX + UV.x * Rect.mWidth, Rect.mY + UV.y * Rect.mHeight};
        };

        const auto* Mode{ATDGameMode::Get(this)};
        const FVector4 AllyColor{HUDPalette::Mint}, EnemyColor{HUDPalette::Enemy};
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
                const bool Allied{Health->GetTeam() == ETeam::Ally};
                const auto& Components{Owner->GetComponents()};
                const bool Building{std::any_of(Components.begin(), Components.end(), [](const auto& Item) {
                    return CoreUObject::Cast<UTDBuildingComponent>(Item.get()) != nullptr;
                })};
                if (Allied) {
                    const float Half{Building ? 2.5f : 1.5f};
                    const float Left{std::max(Rect.mX, Center.x - Half)}, Top{std::max(Rect.mY, Center.y - Half)};
                    const float Right{std::min(Rect.mX + Rect.mWidth, Center.x + Half)}, Bottom{std::min(Rect.mY + Rect.mHeight, Center.y + Half)};
                    DrawList.AddSolidRect({Left, Top, Right - Left, Bottom - Top}, AllyColor, Depth);
                } else {
                    const int Radius{Building ? 3 : 2};
                    for (int Row{-Radius}; Row <= Radius; ++Row) {
                        const float Span{static_cast<float>(Radius - std::abs(Row))};
                        DrawList.AddLine({Center.x - Span, Center.y + Row}, {Center.x + Span, Center.y + Row},
                            1, Rect, EnemyColor, Depth);
                    }
                    if (Building)
                        DrawList.AddLine({Center.x - 1, Center.y + 1}, {Center.x + 1, Center.y - 1}, 1, Rect, HUDPalette::Ink, Depth);
                    if (const auto* Dino{CoreUObject::Cast<ATDChromeDino>(Owner)}; Dino && Dino->IsWindingUp()) {
                        const auto& Path{Dino->GetChargePath()};
                        const FVector2 Start{ToMinimap(Path.front())}, Tip{ToMinimap(Path.back())};
                        const FVector2 Forward{(Tip - Start).Normalized()}, Side{-Forward.y, Forward.x};
                        for (const float Width : {4.f, 2.f}) {
                            const auto Color{Width == 4.f ? HUDPalette::Ink : HUDPalette::Alert};
                            DrawList.AddLine(Start, Tip, Width, Rect, Color, Depth);
                            DrawList.AddLine(Tip - Forward * 3 + Side * 2.5f, Tip, Width, Rect, Color, Depth);
                            DrawList.AddLine(Tip - Forward * 3 - Side * 2.5f, Tip, Width, Rect, Color, Depth);
                        }
                    }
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
                DrawList.AddLine(Center + Corners[Edge], Center + Corners[(Edge + 1) % 4], 4, Rect, HUDPalette::Ink, Depth);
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

        const FVector4 Outline{HUDPalette::Key};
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
        UpdateFighterBanner(mAllyBanner, DeltaTime, -480.f);
        UpdateFighterBanner(mEnemyBanner, DeltaTime, 480.f);
        const auto* Mode{ATDGameMode::Get(this)};
        if (Mode && !Mode->IsGameOver() && !IsGameMenuOpen() && mSecondsToLunchBell > 0.f) {
            mSecondsToLunchBell -= DeltaTime;
            if (mSecondsToLunchBell <= 0.f) {
                PlayCue(L"LunchBell.wav");
            }
        }
        const auto* Base{Mode ? Mode->GetBase(ETeam::Ally) : nullptr};
        const int Percent{Base && Base->GetMaxHP() > 0.f
            ? std::clamp(static_cast<int>(std::lround(100. * Base->GetHP() / Base->GetMaxHP())), Base->GetHP() > 0.f ? 1 : 0, 100) : -1};
        if (Percent != mHomeHealthPercent) {
            SetWidgetText("HomeBaseStrength", Percent < 0 ? "" : std::to_string(Percent) + "%");
            mHomeHealthPercent = Percent;
        }
        RefreshDeploymentControls();
        RefreshArmyGrid();
        const auto* Deck{mCommandDeck.Get()};
        float Top{Deck ? Deck->ComputeRect({}).mY : -8.0f};
        if (const auto* Queue{FindWidget("QueueOrder1")}; Queue && Queue->IsRendered()) {
            Top = Queue->ComputeRect({}).mY;
        }
        if (const auto* Army{mArmyPanel.Get()}) Top = std::min(Top, Army->ComputeRect({}).mY);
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
        // 생산 목록의 아홉 칸은 그대로 두고 뒤로·취소는 대기열 위 안내문 옆에 둔다.
        const bool Navigation{mBuildInfo == "BACK" || mBuildInfo == "CANCEL"};
        auto* Notice{mNoticePanel.Get()};
        if (auto* Label{FindWidget("ActionNotice")}; Notice && Label && (Notice->IsRendered() || Navigation)) {
            constexpr float Right{-16.f}, Width{72.f}, Gap{4.f};
            const float Bottom{Top - Gap};
            const float Edge{Navigation ? Right - Width - Gap : Right};
            const auto& Slot{Notice->GetAnchorData()};
            Notice->SetOffsets(Edge, Bottom, Slot.mOffsetRight, Slot.mOffsetBottom);
            const auto& TextSlot{Label->GetAnchorData()};
            Label->SetOffsets(Edge - 9.f, Bottom, TextSlot.mOffsetRight, TextSlot.mOffsetBottom);
            if (Navigation) {
                if (auto* Button{mCommandButtons[3].Get()}) Button->SetOffsets(Right, Bottom, Width, Slot.mOffsetBottom);
                if (auto* Icon{FindWidget("TowerIcon")}) Icon->SetOffsets(Right - Width + 10.f, Bottom - 22.f, 17.f, 17.f);
                if (auto* Caption{FindWidget("BuildCaption")}) Caption->SetOffsets(Right - 45.f, Bottom - 27.f, 40.f, 27.f);
            }
        }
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
        Core::FString Requirement;
        // 잠긴 타워도 효과를 비교할 수 있도록 조건은 설명 아래에 표시합니다.
        const auto BuildTooltip = [&](const Core::FString& Info, const Core::FString& Lock, bool Enabled, const char* Description) {
            Title = Info;
            if (const auto* Tech{Tech::FindTowerTechByDisplayName(Info)}) {
                Title += "  " + Tech::GetTierLabel(*Tech);
            }
            Detail = Description;
            if (!Lock.empty()) Requirement = Lock;
            else if (!Enabled) Requirement = "골드가 부족합니다.";
        };
        if (Button == mCommandButtons[0].Get()) {
            Title = "ATK MOVE";
            Detail = "땅을 클릭하면 가는 길의 적을 공격합니다.";
            Key = "A";
        } else if (Button == mCommandButtons[1].Get()) {
            Title = "STOP";
            Detail = "선택한 부대가 하던 명령을 멈춥니다.";
            Key = "S";
        } else if (Button == mCommandButtons[2].Get()) {
            const auto Line{mActionInfo.find('\n')};
            Title = mActionInfo.substr(0, Line);
            Detail = mActionIcon == "Upgrade" ? "타워를 한 단계 강화합니다." : "유닛을 누르면 본진에서 생산합니다.";
            if (mActionIcon == "Train") Key = "X";
            if (Line != Core::FString::npos) {
                Detail += "\n" + mActionInfo.substr(Line + 1);
            }
            if (!mActionEnabled) {
                Detail = mActionInfo == "MAX" ? "이 타워는 최고 단계입니다." : "강화에 필요한 골드가 부족합니다.";
            }
        } else if (Button == mCommandButtons[4].Get()) {
            BuildTooltip(mHealBuildInfo, mHealBuildLock, mHealBuildEnabled, "주변 아군 유닛과 타워를 치유합니다.");
        } else if (Button == mCommandButtons[5].Get()) {
            BuildTooltip(mDroneBuildInfo, mDroneBuildLock, mDroneBuildEnabled, "다가오는 적에게 자폭 벌레를 보냅니다.\n폭발하면 주변 적도 피해를 받습니다.");
        } else if (Button == mCommandButtons[6].Get()) {
            BuildTooltip(mLaserBuildInfo, mLaserBuildLock, mLaserBuildEnabled, "레이저로 적 하나를 추적합니다.\n오래 맞힐수록 피해가 커집니다.");
        } else if (Button == mCommandButtons[7].Get()) {
            BuildTooltip(mPoolBuildInfo, mPoolBuildLock, mPoolBuildEnabled, "장판 위의 적에게 계속 피해를 줍니다.\n적의 체력이 낮을수록 더 강해집니다.");
        } else if (Button == mCommandButtons[8].Get()) {
            BuildTooltip(mTankBuildInfo, mTankBuildLock, mTankBuildEnabled, "높은 체력으로 적의 공격을 버팁니다.\n직접 공격하지는 않습니다.");
        } else if (Button == mCommandButtons[9].Get()) {
            BuildTooltip(mBuffBuildInfo, mBuffBuildLock, mBuffBuildEnabled, "주변 아군 유닛과 타워의 공격력을 높입니다.\n강화하면 효과와 범위가 커집니다.");
        } else if (Button == mCommandButtons[QuestionButtonIndex].Get()) {
            Title = "왜요?";
            Detail = "적 유닛을 클릭해 1초간 기절시킵니다.\n사거리 7m / 재사용 4초";
            Key = "Q";
        } else if (!GetDeploymentTooltip(Button, Title, Detail)) {
            Title = mBuildInfo;
            if (mBuildInfo == "CANCEL") {
                Title = "배치 취소";
                Detail = "배치할 위치 선택을 취소합니다.";
            } else if (mBuildInfo == "BACK") {
                Title = "뒤로";
                Detail = "생산 목록을 닫습니다.";
            } else
                BuildTooltip(mBuildInfo, mBuildLock, mBuildEnabled, "빈칸을 클릭하면 타워를 세웁니다.");
        }

        const Engine::FWidgetRect Viewport{0, 0, ViewportSize.x, ViewportSize.y};
        const auto Rect{Button->ComputeRect(Viewport)};
        // 버튼의 오른쪽 끝에 맞추되, 명령판 위에 열린 대기열과 알림도 비워 둡니다.
        float Top{Rect.mY};
        for (const auto* Panel : {mCommandDeck.Get(), mArmyPanel.Get(), mProductionPanel.Get(), mNoticePanel.Get()}) {
            if (Panel && Panel->IsRendered()) {
                Top = std::min(Top, Panel->ComputeRect(Viewport).mY);
            }
        }
        constexpr float Width{280.0f}, Gap{6.0f};
        const float DetailHeight{23.f + 18.f * static_cast<float>(std::count(Detail.begin(), Detail.end(), '\n'))};
        const float Height{31.f + DetailHeight + (Requirement.empty() ? 0.f : 22.f) + 8.f};
        const float X{std::max(Gap, Rect.mX + Rect.mWidth - Width)};
        const float Y{std::max(Gap, Top - Gap - Height)};
        constexpr int Layer{20};
        DrawList.AddSolidRect({X, Y, Width, Height}, HUDPalette::Frame, Layer);
        DrawList.AddSolidRect({X, Y, 3, Height}, HUDPalette::Line, Layer);
        using H = Engine::EWidgetHorizontalAlignment;
        using V = Engine::EWidgetVerticalAlignment;
        DrawList.AddText({X + 12, Y + 7, Width - 52, 21}, Title, 16, HUDPalette::Key, H::Left, V::Center, Layer);
        DrawList.AddText({X + 12, Y + 31, Width - 24, DetailHeight}, Detail, 14, HUDPalette::Sub, H::Left, V::Center, Layer);
        if (!Requirement.empty()) {
            DrawList.AddText({X + 12, Y + 31 + DetailHeight, Width - 24, 22}, Requirement, 14, HUDPalette::Gold, H::Left, V::Center, Layer);
        }
        if (!Key.empty()) {
            const Engine::FWidgetRect KeyRect{X + Width - 32, Y + 8, 20, 18};
            DrawList.AddSolidRect(KeyRect, HUDPalette::Key, Layer);
            DrawList.AddText(KeyRect, Key, 13, HUDPalette::Ink, H::Center, V::Center, Layer);
        }
    }

    bool ATDBattlefieldHUD::HandlePointerMove(const FVector2& Pixel, const FVector2& PixelSize) {
        const float Scale{GetHUDScale(PixelSize)};
        const FVector2 Position{Pixel / Scale}, ViewportSize{PixelSize / Scale};
        if (IsGameMenuOpen()) {
            Engine::AGameHUD::HandlePointerMove(Position, ViewportSize);
            return true;
        }
        LayoutArmyGrid(ViewportSize);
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
        if (IsGameMenuOpen()) {
            Engine::AGameHUD::HandlePointerDown(Position, ViewportSize);
            return true;
        }
        LayoutArmyGrid(ViewportSize);
        if (Engine::AGameHUD::HandlePointerDown(Position, ViewportSize)) {
            // 누르는 동안 칸이 재배치돼도 다른 유닛에 클릭이 전달되지 않게 합니다.
            const Engine::FWidgetRect Viewport{0, 0, ViewportSize.x, ViewportSize.y};
            mPressedOrder = 0;
            for (size_t I{}; I < mDisplayedOrders.size(); ++I) {
                const auto* Order{mCommandButtons[FirstQueueButton + I].Get()};
                if (Order && Order->IsRendered() && Order->ComputeRect(Viewport).Contains(Position.x, Position.y)) {
                    mPressedOrder = mDisplayedOrders[I];
                    break;
                }
            }
            for (const auto& Slot : mArmySlots) {
                auto* Button{Slot.Button.Get()};
                if (Button && Button->IsRendered() && Button->ComputeRect(Viewport).Contains(Position.x, Position.y)) {
                    mPressedCardUnit = Slot.Unit;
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
        if (!IsGameMenuOpen()) LayoutArmyGrid(ViewportSize / Scale);
        return Engine::AGameHUD::HandlePointerUp(Position / Scale, ViewportSize / Scale);
    }

}
