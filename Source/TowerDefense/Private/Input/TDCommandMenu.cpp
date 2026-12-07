#include "TowerDefense/Input/ATDBattlefieldHUD.h"
#include "TowerDefense/Input/TDHUDPalette.h"

#include "Asset/FAssetManager.h"
#include "Asset/UTexture2D.h"
#include "Core/FAtomicFileWriter.h"
#include "Core/FilePath.h"
#include "Core/Input.h"
#include "Core/Log/Log.h"
#include "CoreUObject/Reflection/Cast.h"
#include "Engine/APlayerController.h"
#include "Engine/UGameInstance.h"
#include "Engine/UI/UButton.h"
#include "Engine/UI/UImage.h"
#include "Engine/UI/FWidgetDrawList.h"
#include "Engine/UI/UPanelWidget.h"
#include "Engine/UI/UTextBlock.h"
#include "Engine/UI/UUserWidget.h"
#include "Engine/UWorld.h"
#include "TowerDefense/Economy/ATDGameMode.h"
#include "TowerDefense/Economy/TowerDefenseBalance.h"
#include "TowerDefense/Input/UCommandableComponent.h"
#include "TowerDefense/Units/ATDAllStarUnits.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <format>
#include <windows.h>
#include <mmsystem.h>

#pragma comment(lib, "winmm.lib")

namespace TowerDefense {
    namespace {
        double Seconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
        std::filesystem::path PreferencesPath() {
            wchar_t* folder{};
            size_t size{};
            if (_wdupenv_s(&folder, &size, L"LOCALAPPDATA") || !folder)
                return {};
            const std::filesystem::path path{folder};
            std::free(folder);
            return path / "Macaw" / "TowerDefense" / "settings.ini";
        }
        Engine::UWidget* Child(Engine::UPanelWidget* panel, const Core::FString& name) {
            if (panel) {
                for (const auto& item : panel->GetChildren()) {
                    if (item->GetName() == name)
                        return item.get();
                }
            }
            return nullptr;
        }
        void AudioCommand(const std::wstring& command) { mciSendStringW(command.c_str(), nullptr, 0, nullptr); }
        bool OpenSound(Engine::UWorld* world, const wchar_t* file, const wchar_t* alias) {
            const auto* assets{world ? world->GetAssets() : nullptr};
            if (!assets)
                return false;
            const auto path{(assets->GetContentRoot() / "Audio" / file).make_preferred()};
            AudioCommand(std::wstring(L"close ") + alias);
            return mciSendStringW((L"open \"" + path.wstring() + L"\" type mpegvideo alias " + alias).c_str(), nullptr, 0,
                                  nullptr) == 0;
        }
        int Cycle(int value, int direction, int low, int high, int step) {
            const int next{value + direction * step};
            return next > high ? low : next < low ? high : next;
        }
    } // namespace

    bool ATDBattlefieldHUD::IsGameMenuOpen() const { return mMenu != EMenu::Battle && mMenuWidget.IsValid(); }
    bool ATDBattlefieldHUD::WantsBorderlessWindow() const {
        const bool preview = mMenu == EMenu::DisplayConfirm && Seconds() - mMenuOpenedAt < 10.0;
        return preview || mDisplayKept ? mDraft.Borderless : mPreferences.Borderless;
    }
    void ATDBattlefieldHUD::LoadPreferences() {
        std::ifstream input{PreferencesPath()};
        Core::FString key;
        int v{};
        while (input >> key >> v) {
            if (key == "HUD")
                mPreferences.HUD = v <= 100 - HUDSizeStep / 2 ? HUDSizeMin : v >= 100 + HUDSizeStep / 2 ? HUDSizeMax : 100;
            else if (key == "Speed")
                mPreferences.Speed = std::clamp(v, 50, 150);
            else if (key == "Zoom")
                mPreferences.Zoom = std::clamp(v, 50, 150);
            else if (key == "Music")
                mPreferences.Music = std::clamp(v, 0, 100);
            else if (key == "Effects")
                mPreferences.Effects = std::clamp(v, 0, 100);
            else if (key == "Edge")
                mPreferences.Edge = v != 0;
            else if (key == "Keys")
                mPreferences.Keys = v != 0;
            else if (key == "Motion")
                mPreferences.Motion = v != 0;
            else if (key == "Borderless")
                mPreferences.Borderless = v != 0;
        }
        mDraft = mPreferences;
        ApplyPreferences();
    }
    bool ATDBattlefieldHUD::SavePreferences() const {
        Core::FAtomicFileWriter writer;
        Core::FString error;
        const auto path{PreferencesPath()};
        if (path.empty() || !writer.Open(path, error))
            return false;
        writer.GetStream() << "HUD " << mDraft.HUD << "\nSpeed " << mDraft.Speed << "\nZoom " << mDraft.Zoom << "\nMusic "
                           << mDraft.Music << "\nEffects " << mDraft.Effects << "\nEdge " << mDraft.Edge << "\nKeys "
                           << mDraft.Keys << "\nMotion " << mDraft.Motion << "\nBorderless " << mDraft.Borderless << '\n';
        return writer.Commit(error);
    }
    void ATDBattlefieldHUD::ApplyPreferences() {
        mCameraSpeed = mPreferences.Speed / 100.f;
        mZoomSpeed = mPreferences.Zoom / 100.f;
        mEdgeScroll = mPreferences.Edge;
        SetUnitActionsVisible(mUnitActionsVisible);
        SetQuestionCooldown(mQuestionCooldown);
        AudioCommand(L"setaudio td_field_music volume to " + std::to_wstring(mPreferences.Music * 10));
    }
    bool ATDBattlefieldHUD::SetBattleCue(const Core::FString& cue) {
        if (cue == "Deploy")
            PlayCue(L"Deploy.wav");
        else if (cue == "Denied")
            PlayCue(L"Denied.wav");
        else if (cue == "Confirm")
            PlayCue(L"Confirm.wav");
        else if (cue.starts_with("Audio/") && mCommandSounds)
            mCommandSounds->Play(Core::FilePath::FromUtf8(cue).wstring(), mPreferences.Effects * 8 / 10, ETDSoundKind::UI);
        else
            return false;
        return true;
    }
    void ATDBattlefieldHUD::PlayCue(const wchar_t* file) const {
        if (mCommandSounds) mCommandSounds->Play(file, IsGameMenuOpen() ? mDraft.Effects : mPreferences.Effects, ETDSoundKind::UI);
    }
    void ATDBattlefieldHUD::InitializeUnitSounds() {
        if (const auto* assets = GetWorld()->GetAssets())
            mCommandSounds = std::make_shared<FTDSoundBank>(assets->GetContentRoot() / "Audio");
    }

    void ATDBattlefieldHUD::PlaySelectionVoice(const wchar_t* event) const {
        if (mCommandSounds && !IsGameMenuOpen()) mCommandSounds->Play(event, mPreferences.Effects, ETDSoundKind::SelectionVoice);
    }

    void ATDBattlefieldHUD::PlayUnitSound(const wchar_t* event, const FVector& location, ETDSoundKind kind, float cooldown, float pitch, float volume) const {
        if (mCommandSounds && !IsGameMenuOpen()) mCommandSounds->Play(event, static_cast<int>(mPreferences.Effects * volume), kind, &location, cooldown, pitch);
    }
    void ATDBattlefieldHUD::EndPlay() {
        if (mMenuWidget.IsValid()) {
            mCommandSounds.reset();
            AudioCommand(L"close td_field_music");
        }
        Engine::AGameHUD::EndPlay();
    }

    void ATDBattlefieldHUD::InitializeMenu(Engine::UUserWidget* battle) {
        auto* menu{AddWidgetFromAsset("UI/CommandMenu.masset", 80)};
        auto* panel{menu ? CoreUObject::Cast<Engine::UPanelWidget>(menu->GetRootWidget()) : nullptr};
        if (!panel)
            return;
        mBattleWidget = CoreUObject::MakeObjectRef(battle);
        mMenuWidget = CoreUObject::MakeObjectRef(menu);
        auto* guide = AddWidgetFromAsset("UI/FieldGuide.masset", 80);
        auto* result = AddWidgetFromAsset("UI/MatchResult.masset", 80);
        auto* title = AddWidgetFromAsset("UI/TitleScreen.masset", 80);
        mTitleWidget = CoreUObject::MakeObjectRef(title);
        mGuideWidget = CoreUObject::MakeObjectRef(guide);
        mResultWidget = CoreUObject::MakeObjectRef(result);
        mAllyBanner.Widget = CoreUObject::MakeObjectRef(AddWidgetFromAsset("UI/FighterUnlock.masset", 140));
        mEnemyBanner.Widget = CoreUObject::MakeObjectRef(AddWidgetFromAsset("UI/EnemySummon.masset", 140));
        // 초상화가 상단 상태판의 두 번째 줄을 가리지 않도록 배너 전체를 내린다.
        for (auto* banner : {mAllyBanner.Widget.Get(), mEnemyBanner.Widget.Get()}) {
            auto* root = banner ? CoreUObject::Cast<Engine::UPanelWidget>(banner->GetRootWidget()) : nullptr;
            if (!root) continue;
            for (const auto& child : root->GetChildren()) {
                auto slot = child->GetAnchorData();
                slot.mOffsetTop += 30.f;
                child->SetAnchorData(slot);
            }
        }
        for (auto* widget : {menu, title, guide, result}) {
            if (!widget) continue;
            auto* root = CoreUObject::Cast<Engine::UPanelWidget>(widget->GetRootWidget());
            for (int i = 0; i < static_cast<int>(mRowActions.size()); ++i) {
                if (auto* button = CoreUObject::Cast<Engine::UButton>(Child(root, "MenuRow" + std::to_string(i + 1)))) {
                    button->GetOnClicked().Add([this, i] {
                        mKeyboardFocus = false;
                        ActivateMenuRow(i);
                    });
                }
            }
        }
        if (auto* button = CoreUObject::Cast<Engine::UButton>(FindWidget("MenuOpen"))) {
            button->GetOnClicked().Add([this] { OpenMenu(EMenu::Pause); });
        }
        InitializeUnitSounds();
        if (auto* mode = ATDGameMode::Get(this)) {
            mode->GetOnGameOver().AddDynamic(this, &ATDBattlefieldHUD::OnMatchEnded);
            mode->GetOnEnemySummoned().AddDynamic(this, &ATDBattlefieldHUD::OnEnemySummoned);
        }
        LoadPreferences();
        auto* session{GetWorld()->GetGameInstance()};
        Core::FString entry;
        if (session) {
            session->TryGetSessionValue("TD.Entry", entry);
            session->RemoveSessionValue("TD.Entry");
        }
        OpenMenu(entry == "Retry" ? EMenu::Battle : EMenu::Title);
    }
    void ATDBattlefieldHUD::PlayMusic(EMusic music) {
        // 같은 곡이면 처음부터 다시 틀지 않는다. 예: 일시정지를 닫아도 전투 곡이 이어진다.
        if (mMusic == music)
            return;
        mMusic = music;
        AudioCommand(L"close td_field_music");
        if (music == EMusic::None)
            return;
        const wchar_t* file = music == EMusic::Title ? L"Music/BGM_Title.mp3" : L"Music/BGM_Battle.mp3";
        if (!OpenSound(GetWorld(), file, L"td_field_music")) {
            UE_LOG(LogTemp, Warning, "[Music] {} 곡을 열 수 없다", music == EMusic::Title ? "타이틀" : "전투");
            return;
        }
        AudioCommand(L"setaudio td_field_music volume to " + std::to_wstring(mPreferences.Music * 10));
        AudioCommand(L"play td_field_music from 0 repeat");
    }
    void ATDBattlefieldHUD::OpenMenu(EMenu page) {
        if (!mMenuWidget.IsValid())
            return;
        using Engine::ESlateVisibility;
        mMenu = page;
        // 도움말·설정·일시정지에서는 듣던 곡을 그대로 두고, 결과 화면에서는 승패음이 들리도록 멈춘다.
        if (page == EMenu::Title)
            PlayMusic(EMusic::Title);
        else if (page == EMenu::Battle)
            PlayMusic(EMusic::Battle);
        else if (page == EMenu::Result)
            PlayMusic(EMusic::None);
        for (auto* banner : {mAllyBanner.Widget.Get(), mEnemyBanner.Widget.Get()}) {
            if (banner) banner->SetVisibility(ESlateVisibility::Collapsed);
        }
        mMenuOpenedAt = Seconds();
        mMenuError.clear();
        mFocusRow = 0;
        mMenuCursorRow = -2;
        mDraggingMinimap = false;
        mHoveredCommand.Reset();
        mSelectionRect = {};
        auto* activeMenu = mMenuWidget.Get();
        if ((page == EMenu::Help || page == EMenu::Intro) && mGuideWidget.IsValid())
            activeMenu = mGuideWidget.Get();
        if (page == EMenu::Result && mResultWidget.IsValid())
            activeMenu = mResultWidget.Get();
        if (page == EMenu::Title && mTitleWidget.IsValid())
            activeMenu = mTitleWidget.Get();
        mMenuPanel = CoreUObject::MakeObjectRef(CoreUObject::Cast<Engine::UPanelWidget>(activeMenu->GetRootWidget()));
        if (auto* accent = Child(mMenuPanel.Get(), "MenuAccent")) accent->SetRenderOpacity(1.f);
        for (auto* widget : {mMenuWidget.Get(), mTitleWidget.Get(), mGuideWidget.Get(), mResultWidget.Get()}) {
            if (widget) widget->SetVisibility(page != EMenu::Battle && widget == activeMenu ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
        }
        mBattleWidget.Get()->SetVisibility(page == EMenu::Battle ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
        if (page != EMenu::Battle)
            RefreshMenu();
        // 등장 연출이 첫 프레임에 완성된 화면을 한 번 보여 준 뒤 사라지지 않도록 미리 투명하게 둔다.
        if (page == EMenu::Title && mDraft.Motion) {
            for (const char* name : {"TitleLogo", "MenuBody", "MenuRow1", "MenuRow2", "MenuRow3", "MenuRow4"})
                if (auto* item = Child(mMenuPanel.Get(), name)) item->SetRenderOpacity(0.f);
        }
    }
    void ATDBattlefieldHUD::DrawCombatRecords(Engine::FWidgetDrawList& list, const FVector2& size) const {
        const auto* panel = Child(mMenuPanel.Get(), "MenuPanel");
        const auto* mode = ATDGameMode::Get(this);
        if (!panel || !mode || !mResultWidget.IsValid()) return;
        const auto& rows = mode->GetCombatRecords();
        if (rows.empty()) return;
        const auto frame = panel->ComputeRect({0, 0, size.x, size.y});
        const float x = frame.mX + 40, y = frame.mY + 316;
        int layer = 1;
        for (const auto& command : list.GetCommands()) layer = std::max(layer, command.mZOrder + 1);
        using H = Engine::EWidgetHorizontalAlignment;
        using V = Engine::EWidgetVerticalAlignment;
        auto text = [&](float left, float top, float width, const Core::FString& label, const FVector4& color, H align, float font = 15.f) {
            list.AddText({left, top, width, 23}, label, font, color, align, V::Center, layer + 2);
        };
        const auto& best = rows.front();
        list.AddSolidRect({x, y, 168, 211}, HUDPalette::FrameDeep, layer);
        if (auto* portrait = mMvpPortrait.Get()) {
            const float side = best.Tower ? 94.f : 148.f;
            list.AddTexturedRect({x + (168 - side) / 2, y + (148 - side) / 2, side, side}, portrait,
                                 {0, 0, 1, 1}, HUDPalette::Key, layer + 1);
        }
        list.AddSolidRect({x, y + 148, 168, 2}, HUDPalette::Gold, layer + 1);
        text(x, y + 155, 168, "피해량 MVP", HUDPalette::Gold, H::Center, 17);
        text(x, y + 179, 168, best.Name, HUDPalette::Key, H::Center, 17);

        const int columns = rows.size() > 8 ? 2 : 1;
        const float width = columns == 2 ? 267.f : 552.f;
        for (int col = 0; col < columns; ++col) {
            const float left = x + 190 + col * (width + 18);
            text(left, y, width - 144, "병종 / 타워", HUDPalette::Sub, H::Left);
            text(left + width - 153, y, 61, "처치", HUDPalette::Sub, H::Right);
            text(left + width - 88, y, 88, "피해량", HUDPalette::Sub, H::Right);
            list.AddSolidRect({left, y + 24, width, 1}, HUDPalette::Line, layer);
            for (size_t i = col * 8; i < rows.size() && i < (col + 1u) * 8; ++i) {
                const auto& row = rows[i];
                const auto& color = i == 0 ? HUDPalette::Gold : HUDPalette::Key;
                const float top = y + 28 + (i % 8) * 23;
                if (columns == 1)
                    list.AddSolidRect({left + 141, top + 9, 224.f * row.Damage / best.Damage, 6}, i == 0 ? HUDPalette::Gold : HUDPalette::MintDeep, layer);
                text(left, top, width - 144, row.Name, color, H::Left);
                text(left + width - 153, top, 61, std::to_string(row.Kills), color, H::Right);
                text(left + width - 88, top, 88, std::format("{:.0f}", row.Damage), color, H::Right);
            }
        }
    }

    void ATDBattlefieldHUD::DrawSettingsPreview(Engine::FWidgetDrawList& list, const FVector2& size, float battleRatio) const {
        if (mMenu != EMenu::Display)
            return;
        const auto* panel = Child(mMenuPanel.Get(), "MenuPanel");
        if (!panel)
            return;
        const auto rect = panel->ComputeRect({0, 0, size.x, size.y});
        const float scale = ToHUDScale(mDraft.HUD) * battleRatio;
        const Engine::FWidgetRect preview{rect.mX + 36.f, rect.mY + 250.f, 452.f, 84.f};
        const float x = preview.mX + (preview.mWidth - 344.f * scale) * .5f;
        const float y = preview.mY + (preview.mHeight - 52.f * scale) * .5f;
        int previewLayer = 1;
        for (const auto& command : list.GetCommands())
            previewLayer = std::max(previewLayer, command.mZOrder + 1);
        using H = Engine::EWidgetHorizontalAlignment;
        using V = Engine::EWidgetVerticalAlignment;
        const auto box = [&](float left, float top, float width, float height) {
            return Engine::FWidgetRect{x + left * scale, y + top * scale, width * scale, height * scale};
        };
        list.AddSolidRect(preview, HUDPalette::Slot, previewLayer);
        const auto image = [&](const char* iconName, float left, float top, float side, const FVector4& tint) {
            const auto* icon = CoreUObject::Cast<Engine::UImage>(FindWidget(iconName));
            if (icon && icon->GetTexture())
                list.AddTexturedRect(box(left, top, side, side), icon->GetTexture(), icon->GetUVRect(), tint, previewLayer + 2);
        };
        list.AddSolidRect(box(0, 7, 284, 38), HUDPalette::Frame, previewLayer + 1);
        image("GoldIcon", 15, 17, 18, HUDPalette::Gold);
        list.AddText(box(40, 7, 59, 38), "200", 21 * scale, HUDPalette::Gold, H::Left, V::Center, previewLayer + 2, "BebasNeue");
        list.AddText(box(120, 7, 112, 38), "WAVE 1", 15 * scale, HUDPalette::Key, H::Center, V::Center, previewLayer + 2);
        list.AddSolidRect(box(242, 11, 37, 30), HUDPalette::Key, previewLayer + 2);
        for (int line = 0; line < 3; ++line)
            list.AddSolidRect(box(line == 1 ? 255.f : 253.f, 20 + line * 5.f, line == 1 ? 11.f : 15.f, 2), HUDPalette::Ink, previewLayer + 3);
        list.AddSolidRect(box(292, 0, 52, 52), HUDPalette::Key, previewLayer + 1);
        image("StopIcon", 306, 14, 24, HUDPalette::Ink);
        if (mDraft.Keys)
            list.AddText(box(331, 2, 10, 12), "S", 11 * scale, HUDPalette::Ink, H::Center, V::Center, previewLayer + 2);
    }

    void ATDBattlefieldHUD::RefreshMenuFocus() {
        for (int i = 0; i < static_cast<int>(mRowActions.size()); ++i) {
            auto* button = CoreUObject::Cast<Engine::UButton>(Child(mMenuPanel.Get(), "MenuRow" + std::to_string(i + 1)));
            if (!button)
                continue;
            const bool primary{
                i == 0 && (mMenu == EMenu::Title || mMenu == EMenu::Result || mMenu == EMenu::Pause || mMenu == EMenu::Intro)};
            const bool focused{mKeyboardFocus && i == mFocusRow};
            const auto& normal{primary ? HUDPalette::Mint : HUDPalette::Key};
            const auto& hover{primary ? HUDPalette::MintHover : HUDPalette::KeyHover};
            button->SetNormalColor(focused ? hover : normal);
            button->SetHoveredColor(hover);
            button->SetPressedColor(HUDPalette::Mint);
            if (auto* label = CoreUObject::Cast<Engine::UTextBlock>(button->GetContent()))
                label->SetColorAndOpacity(HUDPalette::Ink);
        }
    }
    void ATDBattlefieldHUD::RefreshMenu() {
        using A = EMenuAction;
        using P = EMenu;
        using Engine::ESlateVisibility;
        Core::FString title, body;
        std::array<Core::FString, 6> labels{};
        mRowActions.fill(A::None);
        size_t count{};
        auto row = [&](A action, Core::FString text) {
            mRowActions[count] = action;
            labels[count++] = std::move(text);
        };
        const auto on = [](bool value) { return value ? "ON" : "OFF"; };
        const bool help{mMenu == P::Help || mMenu == P::Intro};
        auto setText = [&](const char* name, const Core::FString& value) {
            if (auto* text = CoreUObject::Cast<Engine::UTextBlock>(Child(mMenuPanel.Get(), name)))
                text->SetText(value);
        };
        switch (mMenu) {
        case P::Title:
            title = "수료식 대소동!";
            body = "빅테크의 공세를 막고 적 본진을 파괴하세요.";
            row(A::Start, "START");
            row(A::Help, "HOW TO PLAY");
            row(A::Leaderboard, "LEADERBOARD");
            row(A::Settings, "SETTINGS");
            row(A::Credits, "CREDITS");
            break;
        case P::Intro:
        case P::Help:
            title = "FIELD GUIDE";
            body = "아군을 클릭하거나 드래그해 선택하세요.\n땅을 우클릭하면 이동하고 적을 우클릭하면 공격합니다.\n"
                   "생산 목록 [X]에서 유닛을 누르면 본진에서 생산합니다.\n타워를 고른 뒤 빈칸을 클릭하면 건설합니다.\n우클릭하면 건설을 취소합니다.";
            row(mMenu == P::Intro ? A::Continue : A::Back, mMenu == P::Intro ? "START BATTLE" : "BACK");
            break;
        case P::Pause:
            title = "PAUSED";
            body = "전투와 훈련을 잠시 멈췄습니다.\nRESUME을 누르면 이어서 플레이합니다.";
            row(A::Resume, "RESUME");
            row(A::Help, "HOW TO PLAY");
            row(A::Settings, "SETTINGS");
            row(A::Retry, "RESTART");
            row(A::Leave, "TITLE");
            break;
        case P::Settings:
            title = "SETTINGS";
            body = "변경한 설정은 APPLY를 눌러 저장하세요.\n이 화면에서 BACK을 누르면 변경 사항을 버립니다.";
            row(A::Display, "DISPLAY");
            row(A::Controls, "CONTROLS");
            row(A::Sound, "AUDIO");
            row(A::Defaults, "RESTORE DEFAULTS");
            row(A::Apply, "APPLY");
            row(A::Back, "BACK");
            break;
        case P::Display:
            title = "DISPLAY";
            body = "HUD SIZE로 게임 버튼과 정보창의 크기를 바꾸세요.\n아래 미리보기에서 크기를 확인하세요.";
            row(A::HUDSize, std::format("HUD SIZE     {}%", mDraft.HUD));
            if (GetWorld()->GetWorldType() == Engine::EWorldType::Game)
                row(A::WindowMode, mDraft.Borderless ? "MODE     BORDERLESS" : "MODE     WINDOWED");
            row(A::Keys, std::format("HOTKEY LABELS     {}", on(mDraft.Keys)));
            row(A::Motion, std::format("REDUCED MOTION     {}", on(!mDraft.Motion)));
            row(A::Back, "BACK");
            break;
        case P::Controls:
            title = "CONTROLS";
            body = "EDGE SCROLL을 켜면 마우스를 화면 끝에 댈 때\n카메라가 움직입니다. 방향키로도 이동할 수 있습니다.";
            row(A::Speed, std::format("PAN SPEED     {}%", mDraft.Speed));
            row(A::Zoom, std::format("ZOOM SPEED     {}%", mDraft.Zoom));
            row(A::Edge, std::format("EDGE SCROLL     {}", on(mDraft.Edge)));
            row(A::Back, "BACK");
            break;
        case P::Sound:
            title = "AUDIO";
            body = "MUSIC은 배경 음악, EFFECTS는 명령 효과음입니다.\n바꿀 항목을 클릭하거나 좌우 방향키로 음량을 맞추세요.";
            row(A::Music, std::format("MUSIC     {}", mDraft.Music));
            row(A::Effects, std::format("EFFECTS     {}", mDraft.Effects));
            row(A::Back, "BACK");
            break;
        case P::Credits:
            title = "CREDITS";
            row(A::Back, "BACK");
            break;
        case P::Leaderboard:
            title = "LEADERBOARD";
            if (mLeaderboard.GetEntries().empty())
                body = "아직 기록이 없습니다.\n전투를 끝내면 모든 맵을 합쳐 상위 10위까지 기록됩니다.";
            row(A::Back, "BACK");
            break;
        case P::Result: {
            const auto* mode = ATDGameMode::Get(this);
            const bool victory = mode->IsVictory();
            const int kills = mode->GetKills(), waves = mode->GetCompletedWaves();
            const int killScore = kills * 10, waveScore = waves * 100, bonus = victory ? 500 : 0;
            title = victory ? "VICTORY" : "DEFEAT";
            body = victory ? "적 본진을 파괴했습니다." : "아군 본진이 파괴되었습니다.";
            if (mode->GetCombatRecords().empty()) body += "  기록된 피해가 없습니다.";
            if (mLeaderboardSkipped)
                body += "  개발자 모드를 사용해 순위에 기록하지 않았습니다.";
            else if (mLeaderboardSaveFailed)
                body += "  순위를 저장하지 못했습니다.";
            else if (mLeaderboardRank == 1)
                body += "  NEW BEST! 리더보드 1위";
            else if (mLeaderboardRank > 0)
                body += std::format("  리더보드 {}위", mLeaderboardRank);
            setText("ResultScore", std::to_string(ComputeMatchScore(kills, waves, victory)));
            setText("ResultKillDetail", std::format("적 {}기 처치   (1기당 10점)", kills));
            setText("ResultWaveDetail", std::format("웨이브 {}회 완료   (1회당 100점)", waves));
            setText("ResultKills", std::format("+{}", killScore));
            setText("ResultWaves", std::format("+{}", waveScore));
            setText("ResultBonus", std::format("+{}", bonus));
            if (auto* mark = Child(mMenuPanel.Get(), "ResultVictoryMark"))
                mark->SetVisibility(victory ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
            if (auto* mark = Child(mMenuPanel.Get(), "ResultDefeatMark"))
                mark->SetVisibility(victory ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
            row(A::ConfirmRetry, "RETRY");
            row(A::ConfirmLeave, mode->HasEndingCinematic() ? "ENDING / TITLE" : "TITLE");
            row(A::Credits, "CREDITS");
            break;
        }
        case P::Retry:
        case P::Leave:
            title = mMenu == P::Retry ? "RESTART?" : "LEAVE BATTLE?";
            body = mMenu == P::Retry ? "지금 전투를 끝내고 처음부터 다시 시작할까요?" : "지금 전투를 끝내고 제목 화면으로 돌아갈까요?";
            row(A::Back, "BACK");
            row(mMenu == P::Retry ? A::ConfirmRetry : A::ConfirmLeave, mMenu == P::Retry ? "RESTART" : "TITLE");
            break;
        case P::DisplayConfirm:
            title = "KEEP DISPLAY?";
            body = "현재 화면 모드를 쓰려면 KEEP을 누르세요.\n10초 동안 선택하지 않으면 이전 모드로 돌아갑니다.";
            row(A::ConfirmDisplay, "KEEP");
            row(A::Back, "REVERT");
            break;
        case P::Battle:
            return;
        }
        setText("MenuTitle", title);
        setText("MenuBody", mMenuError.empty() ? body : mMenuError);
        for (const char* name : {"CreditStudio", "CreditTeam", "CreditRule", "CreditMember1", "CreditMember2", "CreditMember3", "CreditMember4"}) {
            if (auto* item = Child(mMenuPanel.Get(), name))
                item->SetVisibility(mMenu == P::Credits ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        }
        for (int i = 0; i < static_cast<int>(labels.size()); ++i) {
            auto* button = CoreUObject::Cast<Engine::UButton>(Child(mMenuPanel.Get(), "MenuRow" + std::to_string(i + 1)));
            if (!button)
                continue;
            button->SetVisibility(labels[i].empty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
            if (auto* label = CoreUObject::Cast<Engine::UTextBlock>(button->GetContent()))
                label->SetText(labels[i]);
        }
        const bool settings = mMenu == P::Settings || mMenu == P::Sound || mMenu == P::Display || mMenu == P::Controls ||
                              mMenu == P::DisplayConfirm;
        if (auto* mark = Child(mMenuPanel.Get(), "MenuSettingsMark"))
            mark->SetVisibility(settings ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        if (auto* crest = Child(mMenuPanel.Get(), "MenuCrest"))
            crest->SetVisibility(!settings && !help ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        RefreshMenuFocus();
    }
    void ATDBattlefieldHUD::BackFromMenu() {
        const auto previous = mMenu;
        switch (mMenu) {
        case EMenu::DisplayConfirm:
            mDraft.Borderless = mPreferences.Borderless;
            mDisplayKept = false;
            OpenMenu(EMenu::Display);
            break;
        case EMenu::Display:
        case EMenu::Sound:
        case EMenu::Controls:
            OpenMenu(EMenu::Settings);
            break;
        case EMenu::Settings:
            mDraft = mPreferences;
            mDisplayKept = false;
            ApplyPreferences();
            OpenMenu(mReturnMenu);
            break;
        case EMenu::Help:
        case EMenu::Credits:
        case EMenu::Leaderboard:
            OpenMenu(mReturnMenu);
            break;
        case EMenu::Intro:
            OpenMenu(EMenu::Title);
            break;
        case EMenu::Retry:
        case EMenu::Leave:
            OpenMenu(EMenu::Pause);
            break;
        case EMenu::Pause:
            OpenMenu(EMenu::Battle);
            break;
        default:
            break;
        }
        if (mKeyboardFocus && mMenu != previous) {
            EMenuAction opener = EMenuAction::None;
            switch (previous) {
            case EMenu::Settings:
                opener = EMenuAction::Settings;
                break;
            case EMenu::Controls:
                opener = EMenuAction::Controls;
                break;
            case EMenu::Sound:
                opener = EMenuAction::Sound;
                break;
            case EMenu::Display:
                opener = EMenuAction::Display;
                break;
            case EMenu::DisplayConfirm:
                opener = EMenuAction::WindowMode;
                break;
            case EMenu::Help:
                opener = EMenuAction::Help;
                break;
            case EMenu::Credits:
                opener = EMenuAction::Credits;
                break;
            case EMenu::Leaderboard:
                opener = EMenuAction::Leaderboard;
                break;
            case EMenu::Retry:
                opener = EMenuAction::Retry;
                break;
            case EMenu::Leave:
                opener = EMenuAction::Leave;
                break;
            default:
                break;
            }
            if (opener != EMenuAction::None) {
                const auto item = std::find(mRowActions.begin(), mRowActions.end(), opener);
                if (item != mRowActions.end())
                    mFocusRow = static_cast<int>(item - mRowActions.begin());
                RefreshMenuFocus();
            }
        }
    }
    void ATDBattlefieldHUD::SubmitMatchRecord(bool victory) {
        const auto* mode = ATDGameMode::Get(this);
        auto* world = GetWorld();
        if (!mode || !world || world->GetScenePath().empty()) return;
        if (mode->WasDevModeUsed()) {
            mLeaderboardSkipped = true;
            return;
        }
        FTDLeaderboardEntry entry;
        entry.Victory = victory;
        entry.Kills = mode->GetKills();
        entry.Waves = mode->GetCompletedWaves();
        entry.Score = ComputeMatchScore(entry.Kills, entry.Waves, victory);
        entry.RecordedAt = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        entry.Map = world->GetScenePath();
        bool saved{};
        mLeaderboardRank = mLeaderboard.Submit(entry, saved);
        mLeaderboardSaveFailed = !saved;
        // 다시 연 전장의 타이틀에서 리더보드를 열어도 방금 세운 기록을 강조할 수 있게 남긴다.
        if (auto* session = world->GetGameInstance(); session && saved && mLeaderboardRank > 0)
            session->SetSessionValue("TD.LastRecord", std::to_string(entry.RecordedAt));
    }
    void ATDBattlefieldHUD::DrawLeaderboard(Engine::FWidgetDrawList& list, const FVector2& size) const {
        const auto* panel = Child(mMenuPanel.Get(), "MenuPanel");
        if (!panel) return;
        const auto& rows = mLeaderboard.GetEntries();
        if (rows.empty()) return;
        Core::FString lastRecord;
        if (auto* session = GetWorld()->GetGameInstance()) session->TryGetSessionValue("TD.LastRecord", lastRecord);
        const auto frame = panel->ComputeRect({0, 0, size.x, size.y});
        // 제목 아래부터 메뉴 구분선 왼쪽까지의 본문 자리를 쓴다.
        const float x = frame.mX + 36, y = frame.mY + 152, width = 453, rowHeight = 19;
        int layer = 1;
        for (const auto& command : list.GetCommands()) layer = std::max(layer, command.mZOrder + 1);
        using H = Engine::EWidgetHorizontalAlignment;
        using V = Engine::EWidgetVerticalAlignment;
        struct FColumn { float Left, Width; const char* Label; H Align; };
        constexpr std::array<FColumn, 7> columns{{
            {0, 26, "#", H::Center}, {28, 64, "SCORE", H::Right}, {100, 62, "결과", H::Center}, {170, 110, "맵", H::Left},
            {282, 40, "처치", H::Right}, {326, 46, "웨이브", H::Right}, {376, 77, "날짜", H::Right}}};
        for (const auto& column : columns)
            list.AddText({x + column.Left, y, column.Width, 20}, column.Label, 13.f, HUDPalette::Sub, column.Align, V::Center, layer + 2);
        list.AddSolidRect({x, y + 21, width, 1}, HUDPalette::Line, layer);
        for (size_t i = 0; i < rows.size(); ++i) {
            const auto& row = rows[i];
            const float top = y + 25 + i * rowHeight;
            const bool latest = !lastRecord.empty() && lastRecord == std::to_string(row.RecordedAt);
            if (latest) {
                list.AddSolidRect({x, top, width, rowHeight}, HUDPalette::Slot, layer);
                list.AddSolidRect({x, top, 3, rowHeight}, HUDPalette::Mint, layer + 1);
            }
            const auto& color = i == 0 ? HUDPalette::Gold : HUDPalette::Key;
            std::tm local{};
            const std::time_t time{static_cast<std::time_t>(row.RecordedAt)};
            const bool hasDate = localtime_s(&local, &time) == 0;
            // "Maps/Test_Stress.masset"에서 "Test_Stress"만 보여 주고, 칸을 넘지 않게 자른다.
            Core::FString map{std::filesystem::path{row.Map}.stem().string()};
            if (map.size() > 14) map = map.substr(0, 13) + "..";
            const std::array<Core::FString, 7> cells{
                std::to_string(i + 1), std::to_string(row.Score), row.Victory ? "VICTORY" : "DEFEAT", map, std::to_string(row.Kills),
                std::to_string(row.Waves),
                hasDate ? std::format("{:02}/{:02} {:02}:{:02}", local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min) : Core::FString{"-"}};
            for (size_t c = 0; c < columns.size(); ++c) {
                const auto& cellColor = c == 2 ? (row.Victory ? HUDPalette::Mint : HUDPalette::Alert) : c == 3 ? HUDPalette::Sub : color;
                list.AddText({x + columns[c].Left, top, columns[c].Width, rowHeight}, cells[c], c == 1 ? 17.f : 13.f, cellColor,
                             columns[c].Align, V::Center, layer + 2, c == 1 ? "BebasNeue" : "");
            }
        }
    }
    void ATDBattlefieldHUD::OnMatchEnded(bool victory) {
        SubmitMatchRecord(victory);
        mResultTitle = victory ? "VICTORY" : "DEFEAT";
        const auto& records = ATDGameMode::Get(this)->GetCombatRecords();
        if (!records.empty() && mResultWidget.IsValid()) {
            // 정글러의 기본 초상은 실루엣 아이콘이라, MVP 자리에는 대표로 게임테크랩 교육생 초상을 쓴다.
            const auto& best = records.front();
            const bool jungler = !best.Tower && best.Name == "정글러";
            mMvpPortrait = CoreUObject::MakeObjectRef(LoadPortrait(jungler ? "UI/Portraits/TechLab.png" : best.Portrait));
            // 결과가 확정된 한 번만 점수와 메뉴 사이에 전투 기록을 위한 공간을 만든다.
            auto* root = CoreUObject::Cast<Engine::UPanelWidget>(mResultWidget.Get()->GetRootWidget());
            if (root) for (const auto& child : root->GetChildren()) {
                const auto& name = child->GetName();
                if (name == "MenuShade") continue;
                const auto a = child->GetAnchorData();
                child->SetOffsets(a.mOffsetLeft, a.mOffsetTop + (name.starts_with("MenuRow") ? 116.f : -116.f),
                                  a.mOffsetRight, a.mOffsetBottom + (name == "MenuPanel" ? 232.f : 0.f));
            }
        }
        OpenMenu(EMenu::Result);
        // 결과 음악은 UI 신호처럼 메뉴 커서 소리에 끊기지 않도록 예고음으로 낸다.
        if (HasResultScreen() && mCommandSounds) mCommandSounds->Play(victory ? L"Victory" : L"Defeat", mPreferences.Effects, ETDSoundKind::Warning);
    }

    // 생산 버튼과 선택 카드의 짧은 이름은 유지하고 참전 배너에만 별칭을 씁니다.
    static Core::FString FighterBannerName(const Core::FString& name) {
        if (name == "페페") return "개구리 페페";
        if (name == "오이이아 고양이") return "OIIA 고양이";
        if (name == "히토리") return "고토 히토리";
        if (name == "코치") return "신원미상의 코치";
        if (name == "크롬 공룡") return "Chrome Dino";
        return name;
    }

    void ATDBattlefieldHUD::OnAllyProduced(Engine::AActor* unit) {
        QueueBattleTip("TD.Hint.Deploy", "집결지 지정은 본진에서 / A 공격 이동");
        mNewArrivals.push_back({CoreUObject::MakeObjectRef(unit), GetWorld()->GetTimeSeconds() + 2.f});
        // 정글러의 소속은 생산이 끝난 뒤 카드 이름으로 구분할 수 있습니다.
        for (const auto& part : unit->GetComponents()) {
            const auto* command = CoreUObject::Cast<UCommandableComponent>(part.get());
            if (!command) continue;
            const auto& name = command->GetCardName();
            if (!mAllyBanner.Seen.insert(name).second) return;
            for (const auto& kind : Balance::ProducibleUnits) {
                if (command->GetUnitName() == kind.DisplayName) {
                    const auto& portrait = command->GetHudIconPath();
                    mAllyBanner.Pending.push_back({FighterBannerName(name), portrait.empty() ? kind.Portrait : portrait, kind.Role});
                    return;
                }
            }
        }
    }

    void ATDBattlefieldHUD::OnEnemySummoned(const Core::FString& templateName, const Core::FString& displayName) {
        // 처음 보는 적은 모두, 이미 본 적도 웨이브마다 두 종류까지 다시 알린다. 예: 4종을 다 본 2웨이브에도 배너 2개.
        constexpr size_t BannersPerWave{2};
        const auto* mode = ATDGameMode::Get(this);
        const int wave = mode ? mode->GetCurrentWave() : 0;
        if (mBannerWave != wave) {
            mBannerWave = wave;
            mBannerWaveSeen.clear();
        }
        if (!mBannerWaveSeen.insert(templateName).second) return;
        if (!mEnemyBanner.Seen.insert(templateName).second && mBannerWaveSeen.size() > BannersPerWave) return;
        const auto* actor = GetWorld()->FindActor(templateName);
        if (CoreUObject::Cast<ATDChromeDino>(actor))
            QueueBattleTip("TD.Hint.Dino", "돌진 경로 회피 / 코치 Q로 기절");
        const char* portrait = actor ? FindCombatPortrait(*actor) : nullptr;
        mEnemyBanner.Pending.push_back({FighterBannerName(displayName), portrait ? portrait : "UI/Icons/Unknown.png",
                                        CoreUObject::Cast<ATDChromeDino>(actor) ? "돌진 경로 주의" : "정글 본진으로 진격 중"});
    }

    void ATDBattlefieldHUD::UpdateFighterBanner(FFighterBanner& banner, float deltaTime, float entryOffset) {
        auto* widget = banner.Widget.Get();
        if (!widget || mMenu != EMenu::Battle) return;
        auto* root = CoreUObject::Cast<Engine::UPanelWidget>(widget->GetRootWidget());
        if (!root) return;
        constexpr float enterSeconds = .26f;
        constexpr float holdSeconds = 1.65f;
        constexpr float exitSeconds = .22f;
        constexpr float duration = enterSeconds + holdSeconds + exitSeconds;
        banner.Remaining = std::max(0.f, banner.Remaining - deltaTime);
        if (banner.Remaining == 0.f) {
            if (banner.Pending.empty()) {
                if (widget->IsRendered()) widget->SetVisibility(Engine::ESlateVisibility::Collapsed);
                return;
            }
            const auto& next = banner.Pending.front();
            if (auto* label = CoreUObject::Cast<Engine::UTextBlock>(Child(root, "FighterName")))
                label->SetText(next.Name);
            if (auto* label = CoreUObject::Cast<Engine::UTextBlock>(Child(root, "UnlockLabel")))
                label->SetText(next.Detail.empty() ? "참전!" : next.Detail);
            if (!next.Portrait.empty()) {
                if (auto* image = CoreUObject::Cast<Engine::UImage>(Child(root, "FighterPortrait"))) {
                    image->SetTexture(LoadPortrait(next.Portrait));
                }
            }
            banner.Pending.pop_front();
            banner.Remaining = duration;
        }
        float offset = 0.f;
        float opacity = 1.f;
        if (mPreferences.Motion) {
            const float elapsed = duration - banner.Remaining;
            if (elapsed < enterSeconds) {
                const float left = 1.f - elapsed / enterSeconds;
                offset = entryOffset * left * left * left;
            } else if (banner.Remaining < exitSeconds) {
                const float progress = 1.f - banner.Remaining / exitSeconds;
                const float ease = progress * progress;
                offset = entryOffset * ease;
                opacity = 1.f - ease;
            }
        }
        root->SetOffsets(offset, 0, -offset, 0);
        widget->SetRenderOpacity(opacity);
        widget->SetVisibility(Engine::ESlateVisibility::HitTestInvisible);
    }

    void ATDBattlefieldHUD::RestartBattle(bool toTitle) {
        auto* world = GetWorld();
        const auto& scene = world->GetScenePath();
        if (!scene.empty() && world->OpenScene(scene)) {
            if (auto* session = world->GetGameInstance())
                session->SetSessionValue("TD.Entry", toTitle ? "Title" : "Retry");
        } else {
            mMenuError = "전장을 다시 열 수 없습니다. 게임을 다시 실행하세요.";
            RefreshMenu();
        }
    }
    void ATDBattlefieldHUD::ActivateMenuRow(int index, int direction) {
        using A = EMenuAction;
        if (index < 0 || index >= static_cast<int>(mRowActions.size()))
            return;
        const auto action = mRowActions[index];
        if (action == A::None)
            return;
        switch (action) {
        case A::Start: {
            Core::FString seen;
            auto* session = GetWorld()->GetGameInstance();
            OpenMenu(session && session->TryGetSessionValue("TD.HelpSeen", seen) ? EMenu::Battle : EMenu::Intro);
            break;
        }
        case A::Continue:
            if (auto* session = GetWorld()->GetGameInstance())
                session->SetSessionValue("TD.HelpSeen", "1");
            OpenMenu(EMenu::Battle);
            break;
        case A::Resume:
            OpenMenu(EMenu::Battle);
            break;
        case A::Help:
            mReturnMenu = mMenu;
            OpenMenu(EMenu::Help);
            break;
        case A::Credits:
            mReturnMenu = mMenu;
            OpenMenu(EMenu::Credits);
            break;
        case A::Leaderboard:
            mReturnMenu = mMenu;
            mLeaderboard.Load();
            OpenMenu(EMenu::Leaderboard);
            break;
        case A::Settings:
            mReturnMenu = mMenu;
            mDraft = mPreferences;
            mDisplayKept = false;
            OpenMenu(EMenu::Settings);
            break;
        case A::Display:
            OpenMenu(EMenu::Display);
            break;
        case A::Controls:
            OpenMenu(EMenu::Controls);
            break;
        case A::Sound:
            OpenMenu(EMenu::Sound);
            break;
        case A::Back:
            BackFromMenu();
            break;
        case A::Retry:
            OpenMenu(EMenu::Retry);
            break;
        case A::Leave:
            OpenMenu(EMenu::Leave);
            break;
        case A::ConfirmRetry:
            RestartBattle(false);
            break;
        case A::ConfirmLeave:
            if (mMenu == EMenu::Result) {
                if (auto* mode = ATDGameMode::Get(this); mode && mode->PlayEndingCinematic()) break;
            }
            RestartBattle(true);
            break;
        case A::Apply:
            if (mDraft.Borderless != mPreferences.Borderless && !mDisplayKept) {
                OpenMenu(EMenu::DisplayConfirm);
                break;
            }
            if (SavePreferences()) {
                mPreferences = mDraft;
                mDisplayKept = false;
                ApplyPreferences();
                OpenMenu(mReturnMenu);
            } else {
                mMenuError = "설정을 저장할 수 없습니다. 저장 위치를 확인하세요.";
            }
            break;
        case A::Defaults:
            mDraft = {};
            mDisplayKept = false;
            break;
        case A::HUDSize:
            mDraft.HUD = Cycle(mDraft.HUD, direction, HUDSizeMin, HUDSizeMax, HUDSizeStep);
            break;
        case A::Zoom:
            mDraft.Zoom = Cycle(mDraft.Zoom, direction, 50, 150, 25);
            break;
        case A::Speed:
            mDraft.Speed = Cycle(mDraft.Speed, direction, 50, 150, 25);
            break;
        case A::Edge:
            mDraft.Edge = !mDraft.Edge;
            break;
        case A::Music:
            mDraft.Music = Cycle(mDraft.Music, direction, 0, 100, 10);
            break;
        case A::Effects:
            mDraft.Effects = Cycle(mDraft.Effects, direction, 0, 100, 10);
            break;
        case A::Keys:
            mDraft.Keys = !mDraft.Keys;
            break;
        case A::Motion:
            mDraft.Motion = !mDraft.Motion;
            break;
        case A::WindowMode:
            mDraft.Borderless = !mDraft.Borderless;
            mDisplayKept = false;
            OpenMenu(EMenu::DisplayConfirm);
            break;
        case A::ConfirmDisplay:
            mDisplayKept = true;
            OpenMenu(EMenu::Settings);
            break;
        case A::None:
            return;
        }
        if (action == A::Music || action == A::Defaults)
            AudioCommand(L"setaudio td_field_music volume to " + std::to_wstring(mDraft.Music * 10));
        PlayCue(action == A::Back ? L"MenuBack" : L"Confirm.wav");
        if (IsGameMenuOpen())
            RefreshMenu();
    }
    void ATDBattlefieldHUD::UpdateTitleIntro() {
        // 타이틀은 로고가 0.25초에 걸쳐 나타난 뒤 메뉴 줄이 위에서부터 0.04초 간격으로 따라 들어온다.
        if (mMenu != EMenu::Title || !mTitleWidget.IsValid())
            return;
        const auto fade = [&](const Core::FString& name, double delay, double duration) {
            if (auto* item = Child(mMenuPanel.Get(), name)) {
                const float t = std::clamp(float((Seconds() - mMenuOpenedAt - delay) / duration), 0.f, 1.f);
                item->SetRenderOpacity(mDraft.Motion ? t : 1.f);
            }
        };
        fade("TitleLogo", 0, .25);
        fade("MenuBody", .15, .2);
        for (int i = 0; i < 4; ++i)
            fade("MenuRow" + std::to_string(i + 1), .2 + .04 * i, .15);
    }
    bool ATDBattlefieldHUD::HandleMenuKeys(const Core::FInput& input) {
        using K = Core::EKey;
        // 뷰포트가 HUD 위의 게임 포인터를 차단하기 전에 이번 프레임의 입력만 기억한다.
        mRightPressed = !IsGameMenuOpen() && input.WasPressed(K::MouseRight, Core::EInputRoute::Game)
            && !input.IsDown(K::MouseLeft) && !input.IsDown(K::MouseMiddle);
        mQueueWheel = IsGameMenuOpen() ? 0.f : input.GetMouseWheel(Core::EInputRoute::Game);
        const bool MenuReady{mMenuWidget.IsValid()};
        if (MenuReady && mMenu == EMenu::DisplayConfirm && Seconds() - mMenuOpenedAt >= 10) {
            BackFromMenu();
            return true;
        }
        if (MenuReady && input.WasPressed(K::Escape) && GetWorld()->GetWorldType() == Engine::EWorldType::Game) {
            if (IsGameMenuOpen()) {
                const auto previous = mMenu;
                BackFromMenu();
                if (mMenu != previous) PlayCue(L"MenuBack");
            }
            else if (mTrainMenu)
                mPendingAction = "Back";
            else if (!GetOwningPlayerController() || !GetOwningPlayerController()->CancelPendingInput())
                OpenMenu(EMenu::Pause);
            return true;
        }
        if (!IsGameMenuOpen())
            return HandleTrainingHotkey(input);
        const auto mouseDelta = input.GetMouseDelta();
        if (mKeyboardFocus && (mouseDelta.x != 0.f || mouseDelta.y != 0.f)) {
            mKeyboardFocus = false;
            RefreshMenuFocus();
        }
        if (input.WasPressed(K::Home)) {
            mFocusRow = 0;
            mKeyboardFocus = true;
            RefreshMenuFocus();
        } else if (input.WasPressed(K::Up) || input.WasPressed(K::Down) || input.WasPressed(K::Tab)) {
            const auto count = static_cast<int>(
                std::count_if(mRowActions.begin(), mRowActions.end(), [](auto a) { return a != EMenuAction::None; }));
            if (count)
                mFocusRow = (mFocusRow + count + (input.WasPressed(K::Up) ? -1 : 1)) % count;
            mKeyboardFocus = true;
            RefreshMenuFocus();
        } else if (input.WasPressed(K::Enter) ||
                   ((mMenu == EMenu::Display || mMenu == EMenu::Sound || mMenu == EMenu::Controls) &&
                    mRowActions[mFocusRow] != EMenuAction::Back &&
                    (input.WasPressed(K::Left) || input.WasPressed(K::Right)))) {
            ActivateMenuRow(mFocusRow, input.WasPressed(K::Left) ? -1 : 1);
        }
        // 마우스가 다른 줄에 올라가거나 키보드 포커스가 옮겨 가면 커서 소리를 낸다. 메뉴를 막 연 프레임은 기억만 한다.
        if (IsGameMenuOpen()) {
            int cursor = mKeyboardFocus ? mFocusRow : -1;
            if (!mKeyboardFocus) {
                for (int i = 0; i < static_cast<int>(mRowActions.size()); ++i) {
                    auto* button = CoreUObject::Cast<Engine::UButton>(Child(mMenuPanel.Get(), "MenuRow" + std::to_string(i + 1)));
                    if (button && button->IsRendered() && button->IsHovered()) {
                        cursor = i;
                        break;
                    }
                }
            }
            if (cursor != mMenuCursorRow) {
                if (cursor >= 0 && mMenuCursorRow != -2) PlayCue(L"MenuHover");
                mMenuCursorRow = cursor;
            }
        }
        if (auto* accent = Child(mMenuPanel.Get(), "MenuAccent"); accent && (mMenu == EMenu::Title || mMenu == EMenu::Pause || mMenu == EMenu::Result)) {
            const float progress = std::clamp(float((Seconds() - mMenuOpenedAt) * 8), 0.f, 1.f);
            accent->SetRenderOpacity(mDraft.Motion ? .45f + .55f * progress : 1.f);
        }
        return true;
    }
} // namespace TowerDefense
