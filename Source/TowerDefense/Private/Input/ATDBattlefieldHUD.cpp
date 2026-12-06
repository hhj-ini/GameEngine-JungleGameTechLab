#include "TowerDefense/Input/ATDBattlefieldHUD.h"
#include "TowerDefense/Input/ATDPlayerController.h"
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
#include "Engine/Component/UCameraComponent.h"
#include "Engine/Component/UStaticMeshComponent.h"
#include "Engine/Component/USkeletalMeshComponent.h"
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
#include "Engine/UGameInstance.h"
#include "TowerDefense/Combat/CombatLibrary.h"
#include "TowerDefense/Combat/ATDTower.h"
#include "TowerDefense/Combat/UHealthComponent.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Economy/ATDBase.h"
#include "TowerDefense/Fog/AFogOfWar.h"
#include "TowerDefense/Economy/UProductionComponent.h"
#include "TowerDefense/Waves/AWaveRunner.h"
#include "TowerDefense/Economy/TowerDefenseBalance.h"
#include "TowerDefense/Input/UCommandableComponent.h"
#include "TowerDefense/Input/UTDBuildingComponent.h"

#include <algorithm>
#include "TowerDefense/Economy/TowerDefenseTech.h"

#include <array>
#include <cmath>
#include <cstring>
#include <format>
#include <limits>
#include <span>

namespace TowerDefense {

    DEFINE_LOG_CATEGORY_STATIC(LogBattlefieldHUD, Log, All);

    namespace {
        /**
         * @brief 미리 구운 미니맵 텍스처의 첫 밉을 CPU 픽셀로 꺼냅니다.
         * @details 임포트한 PNG는 DDS(DX10 헤더)로 저장됩니다. 압축하지 않은 8비트 RGBA·BGRA만 읽습니다.
         */
        bool ReadMinimapPixels(const Asset::UTexture2D& Texture, Asset::ETextureFormat& Format, std::span<const Uint8>& Pixels) {
            const size_t Size{static_cast<size_t>(Texture.GetSizeX()) * Texture.GetSizeY() * 4u};
            Format = Texture.GetFormat();
            if ((Format == Asset::ETextureFormat::RGBA8 || Format == Asset::ETextureFormat::BGRA8) && Texture.GetPixels().size() >= Size) {
                Pixels = {Texture.GetPixels().data(), Size};
                return true;
            }
            const auto& DDS{Texture.GetDDSData()};
            constexpr size_t HeaderSize{4u + 124u + 20u}; // 매직, DDS_HEADER, DDS_HEADER_DXT10
            if (DDS.size() < HeaderSize + Size || std::memcmp(DDS.data(), "DDS ", 4) != 0 || std::memcmp(DDS.data() + 84, "DX10", 4) != 0) {
                return false;
            }
            Uint32 Height{}, Width{}, Dxgi{};
            std::memcpy(&Height, DDS.data() + 12, 4);
            std::memcpy(&Width, DDS.data() + 16, 4);
            std::memcpy(&Dxgi, DDS.data() + 128, 4);
            if (Width != Texture.GetSizeX() || Height != Texture.GetSizeY()) {
                return false;
            }
            switch (Dxgi) {
                case 28: case 29: Format = Asset::ETextureFormat::RGBA8; break; // R8G8B8A8_UNORM(_SRGB)
                case 87: case 91: Format = Asset::ETextureFormat::BGRA8; break; // B8G8R8A8_UNORM(_SRGB)
                default: return false;
            }
            Pixels = {DDS.data() + HeaderSize, Size};
            return true;
        }

        constexpr const char* CoachSkillName{"질문 스턴"};
        constexpr float WarningHealthFraction{0.25f};
        constexpr float ArmyRowPitch{63.f};
        constexpr float ArmyInset{12.f};
        constexpr float TierLabelWidth{52.f};

        // 한 번 만든 무채색 마스크를 명령과 미니맵이 공유한다. 선분마다 그리기 호출을 내지 않는다.
        std::shared_ptr<Asset::UTexture2D> MakeCommandRing() {
            constexpr int side = 96;
            Core::TArray<Uint8> pixels(side * side * 4);
            for (int y = 0; y < side; ++y) {
                for (int x = 0; x < side; ++x) {
                    const float u = std::abs(x + .5f - side / 2.f);
                    const float v = std::abs(y + .5f - side / 2.f);
                    const float radius = std::sqrt(u * u + v * v);
                    // 대각선 네 곳을 끊고 안쪽에 짧은 눈금을 둔다. 얇은 음영은 밝은 모래에서도 남는다.
                    const float arc = std::max(std::abs(radius - 40.f) - 2.6f, 3.5f - std::abs(u - v));
                    const float tick = std::max(std::min(u, v) - 2.3f, std::abs(std::max(u, v) - 33.f) - 5.f);
                    const float d = std::min(arc, tick);
                    const auto ink = static_cast<Uint8>(255 * std::clamp(.55f - d * .48f, .045f, 1.f));
                    const auto alpha = static_cast<Uint8>(255 * std::clamp(1.f - std::max(0.f, d) * .37f, 0.f, 1.f));
                    const int offset = (y * side + x) * 4;
                    pixels[offset] = pixels[offset + 1] = pixels[offset + 2] = ink;
                    pixels[offset + 3] = alpha;
                }
            }
            auto ring = CoreUObject::NewObject<Asset::UTexture2D>();
            if (!ring || !ring->SetPixels(side, side, Asset::ETextureFormat::RGBA8, std::move(pixels))) return {};
            ring->SetSRGB(false);
            return ring;
        }

        void DrawChevron(Engine::FWidgetDrawList& list, const Engine::FWidgetRect& clip, FVector2 tip,
                         float width, const FVector4& color, int layer) {
            // 양수는 지면을, 음수는 상승 효과를 가리킨다.
            const float weight = std::max(1.8f, std::abs(width) * .19f);
            for (bool shadow : {true, false}) {
                const float stroke = weight + (shadow ? 1.8f : 0.f);
                const auto tint = shadow ? FVector4{.035f, .068f, .075f, color.w * .86f} : color;
                for (float side : {-1.f, 1.f})
                    list.AddLine(tip + FVector2{side * width * .5f, -width * .32f}, tip, stroke, clip, tint, layer);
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
        const float MenuScale{std::min(Size.x / 1280.0f, Size.y / 720.0f)};
        return IsGameMenuOpen() ? MenuScale : GetBattleScale(MenuScale) * ToHUDScale(mPreferences.HUD);
    }

    float ATDBattlefieldHUD::GetBattleScale(float MenuScale) {
        // 화면이 커져도 하단 콘솔이 전장을 덜 가리도록 720p 크기를 지키다가, 화면 대비 75%부터 함께 커집니다.
        // 예: 720p 1 → 1, 1080p 1.5 → 1.125, 1440p 2 → 1.5. 콘솔 높이는 화면의 31%에서 24%로 줄어듭니다.
        return std::max(std::min(MenuScale, 1.f), MenuScale * .75f);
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
            DrawSettingsPreview(OutDrawList, LayoutSize, GetBattleScale(Scale) / Scale);
            if (mMenu == EMenu::Result) DrawCombatRecords(OutDrawList, LayoutSize);
            if (mMenu == EMenu::Leaderboard) DrawLeaderboard(OutDrawList, LayoutSize);
            OutDrawList.ScaleCommandsFrom(First, Scale);
            return;
        }
        if (View != nullptr) {
            if (mCommandSounds) mCommandSounds->SetView(View->mViewProjection, View->mSize);
            auto LayoutView{*View};
            LayoutView.mSize = LayoutSize;
            DrawDeploymentGrid(OutDrawList, LayoutView);
            DrawCombatantHUD(OutDrawList, LayoutView);
            DrawOrderMarkers(OutDrawList, LayoutView);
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
        DrawBattleUpdates(OutDrawList, LayoutSize);
        DrawTrainingHotkeys(OutDrawList, LayoutSize);
        DrawQueuePage(OutDrawList, LayoutSize);
        DrawCommandTooltip(OutDrawList, LayoutSize);
        OutDrawList.ScaleCommandsFrom(First, Scale);

        // The cursor hotspot and drag rectangle come from the viewport in physical pixels.
        DrawOrderCursor(OutDrawList, ViewportSize);

        const float X{mSelectionRect.x}, Y{mSelectionRect.y};
        const float Width{mSelectionRect.z}, Height{mSelectionRect.w};
        if (Width <= 0.0f || Height <= 0.0f) {
            return;
        }

        const Engine::FWidgetRect box{X, Y, Width, Height};
        OutDrawList.AddSolidRect(box, {.02f, .82f, .51f, .09f}, -1);
        const float length = std::min({12.f, Width * .4f, Height * .4f});
        for (float sx : {-1.f, 1.f}) {
            const float x = sx > 0 ? X : X + Width;
            const float y = sx > 0 ? Y : Y + Height;
            OutDrawList.AddLine({X, y}, {X + Width, y}, 2, box, HUDPalette::Mint, -1);
            OutDrawList.AddLine({x, Y}, {x, Y + Height}, 2, box, HUDPalette::Mint, -1);
            for (float sy : {-1.f, 1.f}) {
                const FVector2 corner{x, sy > 0 ? Y : Y + Height};
                OutDrawList.AddLine(corner, corner + FVector2{length * sx, 0}, 5, box, HUDPalette::MintHover, -1);
                OutDrawList.AddLine(corner, corner + FVector2{0, length * sy}, 5, box, HUDPalette::MintHover, -1);
            }
        }
    }

    void ATDBattlefieldHUD::DrawCombatantHUD(Engine::FWidgetDrawList& DrawList, const Engine::FSceneView& View) const {
        const auto* Mode{ATDGameMode::Get(this)};
        if (!Mode || Mode->IsGameOver()) return;

        const Engine::FWidgetRect Viewport{0, 0, View.mSize.x, View.mSize.y};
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
            if (mQuestionTargeting && SelectedRadius > 0) {
                const auto* Coach{CoreUObject::Cast<ATDCoach>(Owner)};
                if (Coach && Coach->GetQuestionCooldown() <= 0 && !Coach->IsQuestionStunned()) {
                    // 오라의 민트색 점선 바깥에 조준 중인 코치의 사거리를 흰 실선으로 그린다.
                    // 밝은 모래 위에서도 읽히도록 어두운 테두리를 먼저 깐다. 금색은 골드 전용이다.
                    const FVector4 RangeShadow{HUDPalette::Ink.x, HUDPalette::Ink.y, HUDPalette::Ink.z, .55f};
                    FVector2 previous{};
                    bool visible{};
                    for (int i = 0; i <= 64; ++i) {
                        const float angle = i * (6.2831853f / 64);
                        const auto point = Feet + FVector{std::cos(angle), std::sin(angle), 0} * ATDCoach::QuestionRange;
                        FVector2 pixel{};
                        const bool projected = Core::Math::Project(point, View.mViewProjection, View.mSize, pixel);
                        if (visible && projected) {
                            DrawList.AddLine(previous, pixel, 4, Viewport, RangeShadow, -3);
                            DrawList.AddLine(previous, pixel, 2, Viewport, HUDPalette::Key, -2);
                        }
                        previous = pixel;
                        visible = projected;
                    }
                }
            }
            if (Unit && Unit->GetCoachEntryTimeRemaining() > 0) {
                FVector2 Head;
                if (Core::Math::Project(Owner->GetActorLocation() + FVector{0, 0, 1.2f}, View.mViewProjection, View.mSize, Head)) {
                    if (mPreferences.Motion) Head.y += 10 * Unit->GetCoachEntryTimeRemaining();
                    DrawChevron(DrawList, Viewport, Head - FVector2{0, 11}, -12, HUDPalette::MintHover, -1);
                    DrawChevron(DrawList, Viewport, Head - FVector2{0, 5}, -12, HUDPalette::MintHover, -1);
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
            if (Stunned) {
                const Engine::FWidgetRect Badge{Bar.mX + Width + 2, Bar.mY - 5, 15, 15};
                DrawList.AddSolidRect(Badge, HUDPalette::Slot, -2);
                DrawList.AddText(Badge, Unit->GetStunMark() == ECoachMark::Question ? "?" : "!", 14, HUDPalette::Mint, Engine::EWidgetHorizontalAlignment::Center,
                                 Engine::EWidgetVerticalAlignment::Center, -1);
            }
        }
    }

    const char* ATDBattlefieldHUD::FindCombatPortrait(const Engine::AActor& Actor) {
        const auto& type = Actor.GetClass()->GetName();
        if (type == "ATDClaude") return "UI/Portraits/Claude.png";
        if (type == "ATDGemini") return "UI/Portraits/Gemini.png";
        if (type == "ATDGPT") return "UI/Portraits/GPT.png";
        if (type == "ATDChromeDino") return "UI/Portraits/ChromeDino.png";
        if (CoreUObject::Cast<ATDUnit>(&Actor)) {
            for (const auto& Part : Actor.GetComponents()) {
                if (const auto* Mesh{CoreUObject::Cast<Engine::USkeletalMeshComponent>(Part.get())}) {
                    const auto& Path{Mesh->GetMeshPath()};
                    if (Path == "Characters/Neon/SK_Neon.masset") return "UI/Portraits/Neon.png";
                    if (Path == "Characters/Opus/SK_Opus.masset") return "UI/Portraits/Opus.png";
                    if (Path == "Characters/Astra/SK_Astra.masset") return "UI/Portraits/Astra.png";
                    if (Path == "Characters/Enemies/Argon/SK_Argon.masset") return "UI/Portraits/Argon.png";
                } else if (const auto* Hull{CoreUObject::Cast<Engine::UStaticMeshComponent>(Part.get())}) {
                    const auto& Path{Hull->GetMeshPath()};
                    if (Path == "Characters/Enemies/MechaKit/SM_MechaKit_Sol.masset") return "UI/Portraits/Sol.png";
                    if (Path == "Characters/Enemies/MechaKit/SM_MechaKit_Sonnet.masset") return "UI/Portraits/Sonnet.png";
                }
            }
        }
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
            if (alliedTower && art) {
                const bool guard = Actor->GetClass()->GetName() == "ATDTower";
                SetCommandTexture("SelectedTowerIcon", guard ? "UI/Portraits/Tower.png" : art);
            }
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

        const float Width{Blocked || Attack ? 93.f : 66.f};
        constexpr float Height{24.0f};
        const float X{Anchor.x - Width * 0.5f}, Y{Anchor.y + (Placing ? 5.f : 14.f)};
        if (X < 0 || Y < 0 || X + Width > View.mSize.x || Y + Height > View.mSize.y
            || IsOverInfoPanel({X, Y}, View.mSize) || IsOverInfoPanel({X + Width, Y + Height}, View.mSize)) {
            return;
        }

        constexpr int Layer{-1};
        const auto& accent = Blocked || (Attack && !Question) ? HUDPalette::Alert : HUDPalette::MintHover;
        const Engine::FWidgetRect clip{X, Y, Width, Height};
        DrawList.AddSolidRect(clip, {.045f, .061f, .078f, .93f}, Layer);
        if (Blocked) {
            DrawList.AddLine({X + 9, Y + 7}, {X + 19, Y + 17}, 2, clip, accent, Layer);
            DrawList.AddLine({X + 19, Y + 7}, {X + 9, Y + 17}, 2, clip, accent, Layer);
        } else {
            // 마우스에서 눌러야 할 쪽만 강조한다.
            const float x = X + 14;
            DrawList.AddLine({x, Y + 9}, {x, Y + 15}, 12, clip, HUDPalette::Key, Layer);
            DrawList.AddLine({x, Y + 9}, {x, Y + 15}, 9, clip, HUDPalette::Ink, Layer);
            const float key = x + (Attack && !Question ? 2.5f : -2.5f);
            DrawList.AddLine({key, Y + 7}, {key, Y + 10}, 4, clip, accent, Layer);
        }
        const char* text = Placing ? (Blocked ? "건설 불가" : "건설") : (Question ? CoachSkillName : Attack ? "집중 공격" : "선택");
        DrawList.AddText({X + 26, Y, Width - 30, Height}, text, 14, HUDPalette::Key,
                         Engine::EWidgetHorizontalAlignment::Left, Engine::EWidgetVerticalAlignment::Center, Layer);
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
        // 타이틀 등장 연출은 메뉴로 월드가 정지한 동안 진행된다.
        GetPrimaryActorTick().SetTickEvenWhenPaused(true);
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
        mCommandRing = MakeCommandRing();
        if (const auto* level = GetWorld()->GetPersistentLevel()) {
            for (const auto& actor : level->GetActors()) {
                if (auto* runner = CoreUObject::Cast<AWaveRunner>(actor.get())) {
                    mWaveRunner = CoreUObject::MakeObjectRef(runner);
                    break;
                }
            }
        }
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
        if (!mPreviewWave) SetWidgetText("BattleStatus", Text);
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
        const float ArtSize{HasPrice ? 22.f : 26.f};
        const float ArtTop{Rect.mY + (HasPrice ? 5.f : 8.f)};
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
            Label->SetOffsets(Rect.mX + 2.f, Rect.mY + (HasPrice ? 29.f : 38.f), Rect.mWidth - 4.f, 14.f);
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
            constexpr float CoinSize{11.f}, Gap{3.f};
            const float PriceTop{Rect.mY + Rect.mHeight - 18.f};
            const float GroupLeft{CenterX - (CoinSize + Gap + Advance) * .5f};
            Label->SetOffsets(HasCoin ? GroupLeft + CoinSize + Gap : Rect.mX, PriceTop,
                              HasCoin ? Advance : Rect.mWidth, 14.f);
            if (HasCoin) {
                if (auto* Coin{FindWidget(Prefix + "Coin")})
                    Coin->SetOffsets(GroupLeft, PriceTop + 1.5f, CoinSize, CoinSize);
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

    void ATDBattlefieldHUD::QueueBattleTip(const char* Key, const char* Text) {
        if (!mSeenTips.insert(Key).second) return;
        if (auto* Session{GetWorld()->GetGameInstance()}) {
            Core::FString Seen;
            if (Session->TryGetSessionValue(Key, Seen)) return;
            Session->SetSessionValue(Key, "1");
        }
        mBattleTips.emplace_back(Text);
    }

    void ATDBattlefieldHUD::UpdateBattleTip(float DeltaTime) {
        const auto* Mode{ATDGameMode::Get(this)};
        if (!Mode || Mode->IsGameOver() || IsGameMenuOpen()) return;
        const bool blocked = !mNotice.empty() || GetWorld()->GetTimeSeconds() - Mode->GetLastBaseHitTime() < 4.f;
        if (mTipRemaining > 0) {
            mTipRemaining -= DeltaTime;
            if (mTipRemaining <= 0 || blocked) {
                mTipRemaining = 0;
                SetNotice(mNotice);
            }
        } else if (!blocked && !mBattleTips.empty()) {
            SetWidgetText("ActionNotice", mBattleTips.front());
            if (auto* Panel{mNoticePanel.Get()}) Panel->SetVisibility(Engine::ESlateVisibility::HitTestInvisible);
            mBattleTips.pop_front();
            mTipRemaining = 3.5f;
        }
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
        // 설치 버튼은 테크 트리 순서입니다: 가운데 줄 공격 계열, 아래 줄 방어 계열, 왼쪽부터 1·2·3단계.
        // 경비탑은 공격 계열 1단계라 가운데 줄 왼쪽 끝(CommandSlot11) 칸입니다.
        const bool Navigation{Text == "BACK" || Text == "CANCEL"};
        if (!Navigation) {
            auto* Button{mCommandButtons[3].Get()};
            if (const auto* Slot{FindWidget("CommandSlot11")}; Button && Slot) {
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
        // 기본 명령판 맨 왼쪽 위 칸은 코치의 질문 스턴 명령이다.
        mQuestionCooldown = Seconds;
        Button->SetVisibility(Visible ? Engine::ESlateVisibility::Visible : Engine::ESlateVisibility::Collapsed);
        SetAvailability(Button, Seconds <= 0);
        if (mQuestionTargeting && Seconds == 0) {
            Button->SetNormalColor(HUDPalette::Mint);
            Button->SetHoveredColor(HUDPalette::MintHover);
        }
        SetWidgetText("CoachQuestionCaption", !Visible ? "" : Seconds > 0 ? std::format("{}초", static_cast<int>(Seconds)) : CoachSkillName);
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
                const float CenterX{Rect.mX + Rect.mWidth * .5f};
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
                    if (!Texture && Assets) Texture = Assets->LoadTexture("UI/Icons/Unknown.png", Error);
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
            if (SelectedCount > 1) QueueBattleTip("TD.Hint.Group", "Ctrl+숫자 지정 / 두 번 눌러 보기");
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
            const auto arrival = std::find_if(mNewArrivals.begin(), mNewArrivals.end(),
                [&](const auto& entry) { return entry.Unit.Get() == Slot.Unit.Get(); });
            if (!Slot.Selected && arrival == mNewArrivals.end()) continue;
            const bool fresh = arrival != mNewArrivals.end();
            auto edge = fresh ? HUDPalette::Gold : HUDPalette::Mint;
            if (fresh) {
                const float remaining = arrival->Until - GetWorld()->GetTimeSeconds();
                if (mPreferences.Motion && !Slot.Selected) edge.w = std::clamp(remaining * 2.f, 0.f, 1.f);
                if (R.mWidth >= 36)
                    DrawChevron(List, R, {R.mX + R.mWidth - 9, R.mY + 6}, -10, edge, Layer);
            }
            const float W{std::min(2.f, R.mWidth * .06f)};
            List.AddSolidRect({R.mX, R.mY, R.mWidth, W}, edge, Layer);
            List.AddSolidRect({R.mX, R.mY + R.mHeight - W, R.mWidth, W}, edge, Layer);
            List.AddSolidRect({R.mX, R.mY, W, R.mHeight}, edge, Layer);
            List.AddSolidRect({R.mX + R.mWidth - W, R.mY, W, R.mHeight}, edge, Layer);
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
        if (const auto* Status = mStatusPanel.Get(); Status && Status->IsRendered()) {
            const auto box = Status->ComputeRect(Viewport);
            const auto* mode = ATDGameMode::Get(this);
            const float extra = mode && mode->GetRecentBounty() > 0 ? 123.f : 0.f;
            if (Engine::FWidgetRect{box.mX - extra, box.mY + box.mHeight, box.mWidth + extra, 29}.Contains(Position.x, Position.y))
                return true;
        }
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
        const float U{(WorldXY.y - mMinimapBounds.y) / (mMinimapBounds.w - mMinimapBounds.y)};
        const float V{(mMinimapBounds.z - WorldXY.x) / (mMinimapBounds.z - mMinimapBounds.x)};
        switch (mMinimapQuarterTurns & 3) {
            case 1: return {1.0f - V, U};
            case 2: return {1.0f - U, 1.0f - V};
            case 3: return {V, 1.0f - U};
            default: return {U, V};
        }
    }

    bool ATDBattlefieldHUD::SetMinimapBounds(const FVector4& Bounds) {
        mMinimapBounds = Bounds;
        mMinimapTerrain.reset();
        mMinimapFog.reset();
        mMinimapFogRevision = ~0u;
        mMinimapImage = nullptr;
        mMinimapQuarterTurns = 0;
        mFootprintView.reset();
        mMapTiles.clear();
        const float SpanX{Bounds.z - Bounds.x}, SpanY{Bounds.w - Bounds.y};
        if (!GetWorld() || SpanX <= 0 || SpanY <= 0) {
            return true;
        }

        // 미니맵의 위가 카메라 정면이 되도록 카메라 Yaw를 90도 단위로 맞춥니다. 클릭과 시야 윤곽도 이 축을 씁니다.
        const auto* Camera{GetWorld()->GetActiveCamera()};
        const auto* CameraOwner{Camera ? Camera->GetOwner() : GetWorld()->FindActor("Command Camera")};
        if (CameraOwner) {
            const int Steps{static_cast<int>(std::llround(-CameraOwner->GetActorTransform().GetRotator().yaw / 90.0f))};
            mMinimapQuarterTurns = ((Steps % 4) + 4) % 4;
        }

        // 미리 구운 PNG 미니맵의 위는 전방(+X), 오른쪽은 +Y입니다. 카메라가 돌아 있으면 같은 각도로 돌린 사본을 씁니다.
        const auto Scene{Core::FilePath::FromUtf8(GetWorld()->GetScenePath())};
        if (auto* Assets{GetWorld()->GetAssets()}; Assets && !Scene.empty()) {
            auto Name{Scene.filename()};
            Name.replace_extension(".png");
            Core::FString Error;
            mMinimapImage = Assets->LoadTexture(std::filesystem::path{"UI/Minimaps"} / Name, Error);
        }
        if (const auto* Source{mMinimapImage.Get()}; Source && (mMinimapQuarterTurns & 3) != 0) {
            const Uint32 SourceWidth{Source->GetSizeX()}, SourceHeight{Source->GetSizeY()};
            Asset::ETextureFormat Format{};
            std::span<const Uint8> SourcePixels{};
            const bool Readable{ReadMinimapPixels(*Source, Format, SourcePixels)};
            auto Rotated{Readable ? CoreUObject::NewObject<Asset::UTexture2D>() : nullptr};
            if (Rotated) {
                const bool SwapAxes{(mMinimapQuarterTurns & 1) != 0};
                const Uint32 Width{SwapAxes ? SourceHeight : SourceWidth}, Height{SwapAxes ? SourceWidth : SourceHeight};
                Core::TArray<Uint8> Pixels(static_cast<size_t>(Width) * Height * 4u);
                for (Uint32 Y{}; Y < Height; ++Y) {
                    for (Uint32 X{}; X < Width; ++X) {
                        // WorldToMap의 회전을 거꾸로 따라가 표시 픽셀이 가리키는 원본 픽셀을 찾습니다.
                        Uint32 SourceX{X}, SourceY{Y};
                        switch (mMinimapQuarterTurns & 3) {
                            case 1: SourceX = Y; SourceY = SourceHeight - 1u - X; break;
                            case 2: SourceX = SourceWidth - 1u - X; SourceY = SourceHeight - 1u - Y; break;
                            default: SourceX = SourceWidth - 1u - Y; SourceY = X; break;
                        }
                        const size_t From{(static_cast<size_t>(SourceY) * SourceWidth + SourceX) * 4u};
                        const size_t To{(static_cast<size_t>(Y) * Width + X) * 4u};
                        std::copy_n(SourcePixels.begin() + From, 4, Pixels.begin() + To);
                    }
                }
                Rotated->SetSRGB(Source->IsSRGB());
                if (!Rotated->SetPixels(Width, Height, Format, std::move(Pixels))) {
                    Rotated.reset();
                }
            }
            // 픽셀을 읽을 수 없는 형식이면 아래에서 지형을 직접 굽습니다.
            mMinimapImage = nullptr;
            if (Rotated) {
                mMinimapTerrain = std::move(Rotated);
            }
        }
        if (mMinimapImage.Get() || mMinimapTerrain) {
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

        // 별도 PNG가 없는 전장은 위에서 정한 회전에 맞춰 지형을 굽습니다.
        const bool SwapAxes{(mMinimapQuarterTurns & 1) != 0};
        const float Scale{128.0f / std::max(SpanX, SpanY)};
        const int Width{std::max(1, static_cast<int>(std::round((SwapAxes ? SpanX : SpanY) * Scale)))};
        const int Height{std::max(1, static_cast<int>(std::round((SwapAxes ? SpanY : SpanX) * Scale)))};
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
            const auto UV{WorldToMap({P.x, P.y})};
            return FVector{UV.x * Width, UV.y * Height, P.z};
        };
        auto PixelToWorld = [&](int X, int Y) -> FVector2 {
            const float U{(X + 0.5f) / Width}, V{(Y + 0.5f) / Height};
            switch (mMinimapQuarterTurns & 3) {
                case 1: return {Bounds.x + U * SpanX, Bounds.y + V * SpanY};
                case 2: return {Bounds.x + V * SpanX, Bounds.w - U * SpanY};
                case 3: return {Bounds.z - U * SpanX, Bounds.w - V * SpanY};
                default: return {Bounds.z - V * SpanX, Bounds.y + U * SpanY};
            }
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
                        mMapTiles.push_back(CoreUObject::MakeObjectRef(const_cast<Engine::ULandscapeComponent*>(Tile)));
                        const auto Box{Tile->GetWorldBounds()};
                        const auto Low{Project(Box.mMinimum)}, High{Project(Box.mMaximum)};
                        const int Y0{std::max(0, static_cast<int>(std::floor(std::min(Low.y, High.y))))};
                        const int Y1{std::min(Height, static_cast<int>(std::ceil(std::max(Low.y, High.y))))};
                        const int X0{std::max(0, static_cast<int>(std::floor(std::min(Low.x, High.x))))};
                        const int X1{std::min(Width, static_cast<int>(std::ceil(std::max(Low.x, High.x))))};
                        for (int Y = Y0; Y < Y1; ++Y) {
                            for (int X = X0; X < X1; ++X) {
                                const auto XY{PixelToWorld(X, Y)};
                                const FVector Origin{XY.x, XY.y, Box.mMaximum.z + 1};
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

    bool ATDBattlefieldHUD::SetControlGroup(const FVector4& Value) {
        const int key = static_cast<int>(Value.x);
        if (key < 0 || key > 9 || Value.y < 0) return false;
        mGroupSizes[key] = static_cast<int>(Value.y);
        mBuildingGroups[key] = Value.z > 0;
        return true;
    }

    void ATDBattlefieldHUD::RefreshWavePreview() {
        const auto* runner = mWaveRunner.Get();
        const int wave = runner ? runner->GetPendingWave() : 0;
        if (wave == mPreviewWave) return;
        mPreviewWave = wave;
        SetWidgetText("BattleStatus", wave ? std::format("WAVE {}", wave) : mStatusInfo);
        mWavePortraits.clear();
        if (!wave) return;
        // 같은 병종은 첫 등장 순서를 유지하며 한 번만 그린다.
        Core::TArray<Core::FString> names;
        for (const auto& name : runner->GetPendingTemplates()) {
            auto it = std::find(names.begin(), names.end(), name);
            if (it != names.end()) {
                ++mWavePortraits[it - names.begin()].Count;
                continue;
            }
            const auto* actor = GetWorld()->FindActor(name);
            const auto* path = actor ? FindCombatPortrait(*actor) : nullptr;
            auto* image = LoadPortrait(path ? path : "UI/Icons/Unknown.png");
            names.push_back(name);
            mWavePortraits.push_back({CoreUObject::MakeObjectRef(image), 1});
        }
    }

    // 0~9는 부대 번호, 10은 본진 경고. 그리기와 클릭에 같은 논리 좌표를 쓴다.
    Engine::FWidgetRect ATDBattlefieldHUD::BattleUpdateRect(int Key, const FVector2& Size) const {
        const auto* map = mMinimapFrame.Get();
        if (!map || !map->IsRendered()) return {};
        const auto frame = map->ComputeRect({0, 0, Size.x, Size.y});
        if (Key == 10) {
            const auto* mode = ATDGameMode::Get(this);
            if (mode && GetWorld()->GetTimeSeconds() - mode->GetLastBaseHitTime() < 4.f)
                return {frame.mX, frame.mY - 64.f, frame.mWidth, 28}; // 지도 바로 위 줄은 아군 전체·본진 버튼이 씁니다.
            return {};
        }
        if (!mGroupSizes[Key]) return {};
        const float pitch = std::min(65.f, (Size.x - 540.f) / 10.f);
        int preceding = 0;
        for (int i = 1; i < (Key ? Key : 10); ++i)
            if (mGroupSizes[i]) ++preceding;
        return {frame.mX + frame.mWidth + 10.f + pitch * preceding, frame.mY - 32.f, pitch - 4.f, 28};
    }

    int ATDBattlefieldHUD::BattleUpdateAt(const FVector2& Position, const FVector2& Size) const {
        for (int key = 0; key <= 10; ++key) {
            if (key < 10 && !mGroupSizes[key]) continue;
            const auto rect = BattleUpdateRect(key, Size);
            if (rect.mWidth > 0 && rect.Contains(Position.x, Position.y)) return key;
        }
        return -1;
    }

    void ATDBattlefieldHUD::DrawBattleUpdates(Engine::FWidgetDrawList& List, const FVector2& Size) const {
        using H = Engine::EWidgetHorizontalAlignment;
        using V = Engine::EWidgetVerticalAlignment;
        const Engine::FWidgetRect viewport{0, 0, Size.x, Size.y};
        const auto* runner = mWaveRunner.Get();
        if (const auto* mode = ATDGameMode::Get(this); mode && mStatusPanel.IsValid() && !mode->IsGameOver()) {
            const auto status = mStatusPanel.Get()->ComputeRect(viewport);
            const auto* enemy = mode->GetBase(ETeam::Enemy);
            const int remaining = runner ? runner->GetRemainingEnemies() : 0;
            Core::FString info;
            if (remaining > 0) info = std::format("남은 적 {}기    ", remaining);
            if (enemy) {
                const bool guide = mode->GetCompletedWaves() == 1 && mPreviewWave == 2 && GetWorld()->GetScenePath() == "Maps/MapGame.masset";
                info += std::format("{}적 본진 HP {:.0f}/{:.0f}", guide ? "우상단 " : "", std::ceil(enemy->GetHP()), enemy->GetMaxHP());
            }
            const float y = status.mY + status.mHeight + 3;
            if (!info.empty()) {
                List.AddSolidRect({status.mX, y, status.mWidth, 26}, HUDPalette::Frame, 2);
                List.AddText({status.mX + 8, y, status.mWidth - 16, 26}, info, 14, HUDPalette::Key, H::Right, V::Center, 3);
            }
            if (const int reward = mode->GetRecentBounty(); reward > 0) {
                List.AddSolidRect({status.mX - 123, y, 120, 26}, HUDPalette::Frame, 2);
                List.AddText({status.mX - 123, y, 120, 26}, std::format("처치 +{}골드", reward), 14, HUDPalette::Gold, H::Center, V::Center, 3);
            }
        }
        if (runner && mPreviewWave && mStatusPanel.IsValid()) {
            const auto status = mStatusPanel.Get()->ComputeRect(viewport);
            const float left = status.mX - 8.f - 100.f - mWavePortraits.size() * 58.f;
            const float y = status.mY;
            List.AddSolidRect({left, y, status.mX - 8.f - left, 38}, HUDPalette::Frame, 2);
            const int seconds = std::max(0, static_cast<int>(std::ceil(runner->GetDelayRemaining())));
            List.AddText({left, y, 100, 38}, std::format("{}초 후 출발", seconds), 16, HUDPalette::Key, H::Center, V::Center, 3);
            float x = left + 100;
            for (const auto& item : mWavePortraits) {
                List.AddSolidRect({x, y + 3, 32, 32}, HUDPalette::Enemy, 3);
                if (auto* image = item.Image.Get())
                    List.AddTexturedRect({x, y + 3, 32, 32}, image, {0, 0, 1, 1}, {1, 1, 1, 1}, 4);
                List.AddText({x + 32, y, 24, 38}, std::to_string(item.Count), 15, HUDPalette::Key, H::Center, V::Center, 3);
                x += 58;
            }
        }
        for (int key = 0; key < 10; ++key) {
            if (!mGroupSizes[key]) continue;
            const auto box = BattleUpdateRect(key, Size);
            if (box.mWidth <= 0) continue;
            List.AddSolidRect(box, HUDPalette::Frame, 3);
            const Engine::FWidgetRect cap{box.mX + 3, box.mY + 3, 21, 22};
            List.AddSolidRect(cap, HUDPalette::Key, 4);
            List.AddText(cap, std::to_string(key), 15, HUDPalette::Ink, H::Center, V::Center, 5);
            const auto label = mBuildingGroups[key] ? "건물" : std::format("{}기", mGroupSizes[key]);
            List.AddText({box.mX + 24, box.mY, box.mWidth - 24, 28}, label, 14, HUDPalette::Key, H::Center, V::Center, 4);
        }
        const auto alert = BattleUpdateRect(10, Size);
        if (alert.mWidth > 0) {
            List.AddSolidRect(alert, HUDPalette::FrameDeep, 4);
            const float x = alert.mX, y = alert.mY;
            List.AddSolidRect({x, y, 4, alert.mHeight}, HUDPalette::Alert, 5);
            List.AddLine({x + 18, y + 7}, {x + 18, y + 15}, 3.5f, alert, HUDPalette::Alert, 5);
            List.AddLine({x + 18, y + 20}, {x + 18, y + 20.5f}, 3.5f, alert, HUDPalette::Alert, 5);
            List.AddText({x + 32, y, alert.mWidth - 36, 28}, "본진 공격받는 중", 15, HUDPalette::Key, H::Left, V::Center, 5);
        }
    }

    bool ATDBattlefieldHUD::SetOrderFeedback(const FVector4& Value) {
        mOrderFeedback = Value;
        mOrderFeedbackStart = GetWorld()->GetTimeSeconds();
        return true;
    }

    void ATDBattlefieldHUD::DrawOrderMarkers(Engine::FWidgetDrawList& List, const Engine::FSceneView& View) const {
        if (!mCommandRing) return;
        const auto now = GetWorld()->GetTimeSeconds();
        const Engine::FWidgetRect clip{0, 0, View.mSize.x, View.mSize.y};
        const auto project = [&](const FVector& point, FVector2& pixel) {
            return Core::Math::Project(point, View.mViewProjection, View.mSize, pixel)
                && clip.Contains(pixel.x, pixel.y) && !IsOverInfoPanel(pixel, View.mSize);
        };
        const float tilt = std::clamp(std::abs(View.mForward.z), .42f, .9f);
        const auto ring = [&](FVector2 p, float size, const FVector4& tint) {
            List.AddTexturedRect({p.x - size * .5f, p.y - size * tilt * .5f, size, size * tilt},
                                 mCommandRing.get(), {0, 0, 1, 1}, tint, -2);
        };
        const auto* production = mBannerProduction.Get();
        const auto* rally = production && mBaseSelected ? production->GetRallyPoint() : nullptr;
        FVector2 p{};
        if (rally && project(*rally, p)) {
            const float rise = mPreferences.Motion ? 2.5f * std::sin(now * 3.6f) : 0.f;
            ring(p, 48.f, HUDPalette::MintHover);
            DrawChevron(List, clip, {p.x, p.y - 9.f + rise}, 18, HUDPalette::MintHover, -1);
            DrawChevron(List, clip, {p.x, p.y - 18.f + rise}, 18, HUDPalette::Key, -1);
        }

        const float t = (now - mOrderFeedbackStart) / .52f;
        if (mOrderFeedback.w == 0 || t < 0 || t >= 1 ||
            !project({mOrderFeedback.x, mOrderFeedback.y, mOrderFeedback.z}, p)) return;
        const bool attack = mOrderFeedback.w < 0;
        auto color = attack ? HUDPalette::Alert : HUDPalette::MintHover;
        const float ease = mPreferences.Motion ? (1.f - t) * (1.f - t) : .25f;
        color.w = mPreferences.Motion ? std::min(1.f, (1.f - t) * 3.f) : 1.f;
        ring(p, 30.f + 31.f * ease, color);
        if (attack) {
            for (bool shadow : {true, false}) {
                const auto tint = shadow ? FVector4{0, 0, 0, color.w * .7f} : color;
                for (float sign : {-1.f, 1.f}) {
                    const FVector2 v{sign * 5.f, 5.f};
                    List.AddLine(p - v, p + v, shadow ? 4.f : 2.5f, clip, tint, -1);
                }
            }
        } else {
            DrawChevron(List, clip, {p.x, p.y - ease * 7.f + 1.f}, 13, color, -1);
        }
    }

    void ATDBattlefieldHUD::UpdateMinimapFog(const AFogOfWar& Fog) const {
        constexpr int Side{96};
        const float Now{GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f};

        // 시야가 안 바뀌었거나, 바뀌었어도 0.1초가 안 지났으면 그대로 둡니다.
        if (mMinimapFog && (mMinimapFogRevision == Fog.GetRevision() || Now - mMinimapFogTime < 0.1f)) {
            return;
        }
        if (mMinimapBounds.z <= mMinimapBounds.x || mMinimapBounds.w <= mMinimapBounds.y) {
            return;
        }

        Core::TArray<Uint8> Pixels(static_cast<size_t>(Side) * Side * 4, 0);
        for (int Y{}; Y < Side; ++Y) {
            for (int X{}; X < Side; ++X) {
                const float MapX{(static_cast<float>(X) + 0.5f) / Side}, MapY{(static_cast<float>(Y) + 0.5f) / Side};
                // WorldToMap의 역변환입니다.
                float U{MapX}, V{MapY};
                switch (mMinimapQuarterTurns & 3) {
                    case 1: V = 1.0f - MapX; U = MapY; break;
                    case 2: U = 1.0f - MapX; V = 1.0f - MapY; break;
                    case 3: V = MapX; U = 1.0f - MapY; break;
                    default: break;
                }
                const float WorldY{mMinimapBounds.y + U * (mMinimapBounds.w - mMinimapBounds.y)};
                const float WorldX{mMinimapBounds.z - V * (mMinimapBounds.z - mMinimapBounds.x)};
                const float Level{Fog.GetLevelAt(WorldX, WorldY)};
                // 레벨 0은 거의 검게, 0.5는 반쯤 어둡게, 1은 투명하게 둡니다.
                const float Alpha{Level < 0.5f ? 0.92f - Level * 0.5f : 0.67f * (1.0f - (Level - 0.5f) * 2.0f)};
                const size_t Offset{(static_cast<size_t>(Y) * Side + X) * 4};
                Pixels[Offset] = 4;
                Pixels[Offset + 1] = 6;
                Pixels[Offset + 2] = 12;
                Pixels[Offset + 3] = static_cast<Uint8>(std::clamp(Alpha, 0.0f, 1.0f) * 255.0f);
            }
        }

        if (!mMinimapFog) {
            mMinimapFog = CoreUObject::NewObject<Asset::UTexture2D>();
        }
        if (mMinimapFog && mMinimapFog->SetPixels(Side, Side, Asset::ETextureFormat::RGBA8, std::move(Pixels))) {
            mMinimapFog->SetSRGB(false);
        }
        mMinimapFogRevision = Fog.GetRevision();
        mMinimapFogTime = Now;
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

        // 전장의 안개: 못 본 곳은 어둡고 본 곳은 덜 어둡게 덮습니다. 시야 밖의 적은 아래에서 그리지 않습니다.
        if (const auto* Fog{ATDGameMode::Get(this) ? ATDGameMode::Get(this)->GetFogOfWar() : nullptr}; Fog && Fog->IsActive()) {
            UpdateMinimapFog(*Fog);
            if (mMinimapFog) {
                DrawList.AddTexturedRect(Rect, mMinimapFog.get(), {0, 0, 1, 1}, {1, 1, 1, 1}, Depth);
            }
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
                // 전장의 안개가 숨긴 적은 미니맵에도 찍지 않습니다.
                if (Health->GetTeam() == ETeam::Enemy && !Owner->IsVisible()) {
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
            if (!Base || Base->IsPendingDestroy() || Health->IsDead() || (!Allied && !Base->IsVisible())) {
                continue;
            }

            const FVector2 Center{ToMinimap(Base->GetActorLocation())};
            const float elapsed = Mode ? GetWorld()->GetTimeSeconds() - Mode->GetLastBaseHitTime() : 5.f;
            const bool alert = Allied && elapsed < 4.f;
            const auto& Color = alert ? HUDPalette::Alert : Allied ? AllyColor : EnemyColor;
            if (alert && mCommandRing) {
                const float phase = mPreferences.Motion ? std::fmod(GetWorld()->GetTimeSeconds(), 1.f) : .35f;
                const float radius = 10.f + 9.f * phase;
                auto pulse = HUDPalette::Alert;
                if (mPreferences.Motion) pulse.w = 1.f - phase * phase;
                // 지도 모서리에서는 UV도 함께 잘라 경보가 옆 버튼으로 번지지 않게 한다.
                const float x = Center.x - radius, y = Center.y - radius, diameter = radius * 2;
                const float x0 = std::max(x, Rect.mX), x1 = std::min(x + diameter, Rect.mX + Rect.mWidth);
                const float y0 = std::max(y, Rect.mY), y1 = std::min(y + diameter, Rect.mY + Rect.mHeight);
                DrawList.AddTexturedRect({x0, y0, x1 - x0, y1 - y0}, mCommandRing.get(),
                    {(x0 - x) / diameter, (y0 - y) / diameter, (x1 - x) / diameter, (y1 - y) / diameter}, pulse, Depth);
            }
            const FVector2 Square[]{{-4, -4}, {4, -4}, {4, 4}, {-4, 4}};
            const FVector2 Diamond[]{{0, -5}, {5, 0}, {0, 5}, {-5, 0}};
            const auto& Corners{Allied ? Square : Diamond};
            for (int Edge = 0; Edge < 4; ++Edge) {
                DrawList.AddLine(Center + Corners[Edge], Center + Corners[(Edge + 1) % 4], 4, Rect, HUDPalette::Ink, Depth);
                DrawList.AddLine(Center + Corners[Edge], Center + Corners[(Edge + 1) % 4], 2, Rect, Color, Depth);
            }
        }

        if (const auto* production = mBannerProduction.Get(); production && production->GetRallyPoint()) {
            const auto p = ToMinimap(*production->GetRallyPoint());
            DrawChevron(DrawList, Rect, p, 10, HUDPalette::MintHover, Depth);
            DrawChevron(DrawList, Rect, p + FVector2{0,-5}, 10, HUDPalette::Key, Depth);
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
        // 원근 때문에 바닥 시야는 먼 쪽이 넓은 사다리꼴이지만, 미니맵에는 위·아래 끝은 그대로 두고
        // 가로폭을 먼 변과 가까운 변의 평균으로 맞춘 사각형을 그립니다(넓이가 같음).
        // 화면 모서리 순서: 좌상, 우상, 우하, 좌하.
        std::array<FVector2, 4> Trapezoid{};
        for (size_t I = 0; I < Trapezoid.size(); ++I) {
            Trapezoid[I] = ToMinimap(mFootprintWorld[I]);
        }
        const float Left{(Trapezoid[0].x + Trapezoid[3].x) * 0.5f};
        const float Right{(Trapezoid[1].x + Trapezoid[2].x) * 0.5f};
        const float Top{(Trapezoid[0].y + Trapezoid[1].y) * 0.5f};
        const float Bottom{(Trapezoid[2].y + Trapezoid[3].y) * 0.5f};
        Footprint[Count++] = {Left, Top};
        Footprint[Count++] = {Right, Top};
        Footprint[Count++] = {Right, Bottom};
        Footprint[Count++] = {Left, Bottom};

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
        // 메뉴가 열리면 월드가 정지 틱만 돈다. 정지 중에는 타이틀 등장 연출만 진행하고 나머지 갱신은 예전처럼 쉰다.
        if (IsGameMenuOpen() || GetWorld()->GetPlayState() != Engine::EWorldPlayState::Playing) {
            UpdateTitleIntro();
            return;
        }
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
        if (!IsGameMenuOpen()) {
            RefreshWavePreview();
            const float now = GetWorld()->GetTimeSeconds();
            std::erase_if(mNewArrivals, [now](const auto& entry) { return !entry.Unit.IsValid() || entry.Until <= now; });
        }
        RefreshArmyGrid();
        UpdateBattleTip(DeltaTime);
        const auto* Deck{mCommandDeck.Get()};
        float Top{Deck ? Deck->ComputeRect({}).mY : -8.0f};
        if (const auto* Army{mArmyPanel.Get()}) Top = std::min(Top, Army->ComputeRect({}).mY);
        // 대기열이 비는 순간에도 포인터 아래의 뒤로 버튼은 움직이지 않는다.
        const bool Navigation{mBuildInfo == "BACK" || mBuildInfo == "CANCEL"};
        constexpr float Right{-16.f}, Width{72.f}, Gap{4.f};
        const float NavBottom = Top - Gap;
        const auto* Queue{FindWidget("QueueOrder1")};
        const bool HasOrders{Queue && Queue->IsRendered()};
        const float Edge = Navigation || HasOrders ? Right - Width - Gap : Right;
        if (HasOrders) {
            Top = std::min(Top, Queue->ComputeRect({}).mY);
        }
        auto* Production = mProductionPanel.Get();
        if (Production && Production->IsRendered()) {
            const auto slot = Production->GetAnchorData();
            const float Bottom{Top - Gap};
            const float dx = Edge - slot.mOffsetLeft, dy = Bottom - slot.mOffsetTop;
            if (dx != 0 || dy != 0) {
                Production->SetOffsets(Edge, Bottom, slot.mOffsetRight, slot.mOffsetBottom);
                for (const char* name : {"ProductionInfo", "WaitingInfo", "QueueInfantryIcon", "WaitingInfantryIcon", "ProductionBar"}) {
                    if (auto* child = FindWidget(name)) {
                        const auto a = child->GetAnchorData();
                        child->SetOffsets(a.mOffsetLeft + dx, a.mOffsetTop + dy, a.mOffsetRight, a.mOffsetBottom);
                    }
                }
            }
            Top = Bottom - slot.mOffsetBottom;
        }
        auto* Notice{mNoticePanel.Get()};
        if (auto* Label{FindWidget("ActionNotice")}; Notice && Label && (Notice->IsRendered() || Navigation)) {
            const float Bottom{Top - Gap};
            const auto& Slot{Notice->GetAnchorData()};
            Notice->SetOffsets(Edge, Bottom, Slot.mOffsetRight, Slot.mOffsetBottom);
            const auto& TextSlot{Label->GetAnchorData()};
            Label->SetOffsets(Edge - 9.f, Bottom, TextSlot.mOffsetRight, TextSlot.mOffsetBottom);
            if (Navigation) {
                if (auto* Button{mCommandButtons[3].Get()}) Button->SetOffsets(Right, NavBottom, Width, Slot.mOffsetBottom);
                if (auto* Icon{FindWidget("TowerIcon")}) Icon->SetOffsets(Right - Width + 10.f, NavBottom - 22.f, 17.f, 17.f);
                if (auto* Caption{FindWidget("BuildCaption")}) Caption->SetOffsets(Right - 45.f, NavBottom - 27.f, 40.f, 27.f);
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
        // 금색은 골드와 가격에만 씁니다. 잠김 조건은 흰색, 골드 부족은 경고색입니다.
        auto RequirementColor{HUDPalette::Key};
        // 잠긴 타워도 효과를 비교할 수 있도록 조건은 설명 아래에 표시합니다.
        const auto BuildTooltip = [&](const Core::FString& Info, const Core::FString& Lock, bool Enabled, const char* Description) {
            Title = Info;
            Detail = Description;
            if (const auto* Tech{Tech::FindTowerTechByDisplayName(Info)}) {
                Title += "  " + Tech::GetTierLabel(*Tech);
                if (Tech->Requires.front().ClassName)
                    Detail += "\n선행 탑을 잃으면 다시 잠깁니다.";
            }
            if (!Lock.empty()) Requirement = "건설 잠김 / " + Lock;
            else if (!Enabled) {
                Requirement = "골드가 부족합니다.";
                RequirementColor = HUDPalette::Alert;
            }
        };
        if (Button == mCommandButtons[0].Get()) {
            Title = "공격 이동";
            Detail = "땅을 클릭하면 가는 길의 적을 공격합니다.";
            Key = "A";
        } else if (Button == mCommandButtons[1].Get()) {
            Title = "정지";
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
            Title = CoachSkillName;
            Detail = std::format("{:g}m 안의 적 유닛을 {:g}초간 기절시킵니다.\nQ 후 적 유닛 좌클릭 / 건물 제외\n재사용 {:g}초 / 조준 중 우클릭 취소",
                                 ATDCoach::QuestionRange, Balance::CoachQuestionStunSeconds, Balance::CoachQuestionCooldown);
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
        const Engine::UWidget* Panels[]{mCommandDeck.Get(), mArmyPanel.Get(), mProductionPanel.Get(), mNoticePanel.Get(), FindWidget("QueueOrder1")};
        for (const auto* Panel : Panels) {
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
            DrawList.AddText({X + 12, Y + 31 + DetailHeight, Width - 24, 22}, Requirement, 14, RequirementColor, H::Left, V::Center, Layer);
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
        if (mRightPressed && mResultTitle.empty()) {
            const auto Rect{GetMinimapRect(ViewportSize)};
            if (Rect.mWidth > 0 && Rect.Contains(Position.x, Position.y)) {
                SetMinimapTarget(Position, Rect);
                mPendingAction = "MinimapRight";
                return true;
            }
        }
        const bool Scrolled{ScrollQueue(Position, ViewportSize)};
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
        return Scrolled || Handled || IsOverInfoPanel(Position, ViewportSize) || BattleUpdateAt(Position, ViewportSize) >= 0;
    }

    bool ATDBattlefieldHUD::HandlePointerDown(const FVector2& Pixel, const FVector2& PixelSize) {
        const float Scale{GetHUDScale(PixelSize)};
        const FVector2 Position{Pixel / Scale}, ViewportSize{PixelSize / Scale};
        mPressedCardUnit.Reset();
        mPressedOrder = 0;
        if (IsGameMenuOpen()) {
            Engine::AGameHUD::HandlePointerDown(Position, ViewportSize);
            return true;
        }
        LayoutArmyGrid(ViewportSize);
        if (const int key = BattleUpdateAt(Position, ViewportSize); key >= 0) {
            mPendingAction = key == 10 ? "HomeBase" : "Group" + std::to_string(key);
            return true;
        }
        if (Engine::AGameHUD::HandlePointerDown(Position, ViewportSize)) {
            // 누르는 동안 칸이 재배치돼도 다른 유닛에 클릭이 전달되지 않게 합니다.
            const Engine::FWidgetRect Viewport{0, 0, ViewportSize.x, ViewportSize.y};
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
            const auto* Controller{CoreUObject::Cast<ATDPlayerController>(GetOwningPlayerController())};
            if (Controller && Controller->IsPlacementActive()) return true;
            if (Controller && Controller->IsAttackTargeting()) {
                if (mQuestionTargeting) return true;
                mPendingAction = "MinimapAttack";
            } else {
                mDraggingMinimap = true;
            }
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
        const bool Handled{Engine::AGameHUD::HandlePointerUp(Position / Scale, ViewportSize / Scale)};
        mPressedOrder = 0;
        return Handled;
    }

}
