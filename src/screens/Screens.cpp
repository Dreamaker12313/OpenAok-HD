#include "Screens.h"

#include "Campaigns.h"
#include "Multiplayer.h"
#include "Setup.h"
#include "TechTree.h"
#include "Widgets.h"
#include "audio/InterfaceSounds.h"
#include "audio/Music.h"
#include "core/ConfigManager.h"
#include "core/Profile.h"
#include "save/Recording.h"
#include <sys/stat.h>
#include "core/Strings.h"
#include "hal/Audio.h"
#include "hal/GraphicCache.h"
#include "hal/TextureManager.h"
#include "hal/Platform.h"
#include "hal/Pointer.h"
#include "hal/TextInput.h"
#include "hal/stb/stb_image.h"
#include "hal/Window.h"
#include "hal/Touch.h"
#include "rendering/Text.h"

#include <SDL2/SDL.h>
#include "nlohmann/json.hpp"
#include <fstream>
#include <filesystem>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <filesystem>
#include <sstream>
#include <vector>

namespace Screens {

namespace Text = Rendering::Text;
using Core::Strings::Get;

namespace {

// ---------------------------------------------------------------------------
// The state every screen shares.

struct Shared {
    Id current = Id::MainMenu;
    Request request;
    int mx = -1;
    int my = -1;
    bool held = false;
    int loading = 0;
};

Shared& S() {
    static Shared shared;
    return shared;
}

void Click() { HAL::Audio::Play(Audio::InterfaceSound::kButton2, 1.0f, 0.0f); }

void Ask(Request::Kind kind) { S().request.kind = kind; }

// ---------------------------------------------------------------------------
// The main menu: the town of interfac.drs 50231, each sign a menu item. The
// item lights when the mouse is over it -- the art's own lit frame -- and its
// help appears on the parchment at the bottom right; Single Player opens its
// own menu over the shop on the right.

struct MainItem {
    int label;          // LANGUAGE.DLL
    int help;
    int frame;          // its first frame in 50231: the sign, lit, pressed, open
    SDL_Point at;       // where the lit frames go, on the art
    SDL_Point label_at; // the label's centre and its cell's top
    SDL_Rect hit;       // the HD sign's clickable area
};

enum MainChoice : int {
    kSinglePlayer, kMultiplayer, kZone, kLearn, kEditor, kHistory, kOptions, kExit,
    kMainChoices,
};

constexpr MainItem kMainItems[kMainChoices] = {
    {9500, 31000, 10, {370, 26}, {370, 26}, {312, 7, 112, 202}},
    {9501, 31001, 14, {337, 226}, {337, 226}, {290, 207, 94, 147}},
    {9502, 31002, 18, {340, 388}, {340, 388}, {293, 377, 93, 101}},
    {9503, 31003, 22, {143, 21}, {143, 21}, {79, 2, 128, 198}},
    {9504, 31004, 26, {277, 279}, {277, 279}, {240, 269, 72, 76}},
    {9505, 31005, 30, {216, 174}, {216, 174}, {170, 155, 94, 115}},
    {9506, 31006, 34, {212, 356}, {212, 356}, {173, 343, 80, 109}},
    {9509, 31009, 46, {164, 555}, {164, 555}, {102, 493, 135, 107}},
};

constexpr uint32_t kTownArt = 50231;
constexpr uint32_t kTownPalette = 50521;
constexpr uint32_t kTownBackground = 52000;
constexpr uint32_t kTownBackgroundPalette = 52001;
constexpr uint32_t kHdLogo = 52300;
constexpr uint32_t kHdLogoPalette = 52301;
constexpr uint32_t kHdFlags = 52310;
constexpr uint32_t kHdFlagsPalette = 52311;

// The Single Player menu, top to bottom: label, help and y.
struct SubItem {
    int label;
    int help;
    int y;
};
constexpr SubItem kSingleItems[] = {
    {9224, 31030, 56},    // Campaigns
    {0, 31030, 90},       // King of the Hill
    {0, 31030, 124},      // Relic
    {0, 31030, 158},      // Supreme King
    {0, 31030, 192},      // Treaty
    {0, 31030, 226},      // Sudden death
    {9226, 31031, 260},   // Random Map
    {9228, 31032, 294},   // Regicide
    {9227, 31033, 328},   // Death Match
    {9230, 31035, 362},   // Custom Scenario
    {9223, 31036, 396},   // Saved Game
};
constexpr int kSubX = 567;
constexpr int kSubW = 208;
constexpr int kSubH = 30;

// The Map Editor's menu, on the same plank: Create Scenario, Edit
// Scenario, Campaign Editor at 88, 138 and 203, the title "Map Editor".
constexpr SubItem kEditorItems[] = {
    {9262, 31110, 88},    // Create Scenario
    {9263, 31111, 138},   // Edit Scenario
    {9265, 31112, 203},   // Campaign Editor
};

struct RuntimeMod {
    std::string name;
    std::string version;
    std::string dir;
    bool enabled = true;
    int priority = 0;
};

struct MainMenu {
    Theme theme;
    bool single_open = false;
    bool editor_open = false;
    int pressed = -1;          // a sign held down
    int sub_pressed = -1;
    bool about_open = false;
    bool show_intro_about = true;
    bool mods_open = false;
    bool mods_loaded = false;
    int mod_conflicts = 0;
    bool show_conflicts = false;
    std::vector<std::string> conflict_lines;
    std::vector<RuntimeMod> mods;
    bool has_campaigns = false;
    bool has_scenarios = false;
    bool has_saves = false;
};

MainMenu& Menu() {
    static MainMenu menu;
    return menu;
}

// Whether the point is on a sign: on its lit frame's own pixels.
int SignAt(int x, int y) {
    for (int i = 0; i < kMainChoices; ++i) {
        if (Hit(kMainItems[i].hit, x, y)) return i;
    }
    return -1;
}

SDL_Rect SubRect(int i) {
    if (Menu().editor_open) return SDL_Rect{kSubX, kEditorItems[i].y + 10, kSubW, kSubH};
    return SDL_Rect{kSubX, kSingleItems[i].y + 10, kSubW, kSubH};
}

bool SubEnabled(int i) {
    const MainMenu& menu = Menu();
    if (menu.editor_open) return true;
    switch (i) {
    case 9: return true;   // custom campaigns come from the data pack
    case 10: return menu.has_saves;
    default: return true;
    }
}

int SubAt(int x, int y) {
    const MainMenu& menu = Menu();
    if (!menu.single_open && !menu.editor_open) return -1;
    const int n = menu.editor_open ? static_cast<int>(std::size(kEditorItems))
                                   : static_cast<int>(std::size(kSingleItems));
    for (int i = 0; i < n; ++i) {
        if (Hit(SubRect(i), x, y)) return i;
    }
    return -1;
}

// The top right corner's close button, on every menu screen.
void DrawCloseBox(SDL_Renderer* r, const Theme& theme) {
    Screens::DrawCloseBox(r, theme, S().held && Hit(kCloseBox, S().mx, S().my));
}

void DrawWoodPanel(SDL_Renderer* r, const SDL_Rect& box) {
    SDL_SetRenderDrawColor(r, 142, 85, 38, 255);
    SDL_RenderFillRect(r, &box);
    SDL_Rect edge{box.x, box.y, box.w, 2};
    SDL_SetRenderDrawColor(r, 194, 139, 81, 255); SDL_RenderFillRect(r, &edge);
    edge = {box.x, box.y, 2, box.h}; SDL_RenderFillRect(r, &edge);
    edge = {box.x, box.y + box.h - 2, box.w, 2};
    SDL_SetRenderDrawColor(r, 61, 31, 12, 255); SDL_RenderFillRect(r, &edge);
    edge = {box.x + box.w - 2, box.y, 2, box.h}; SDL_RenderFillRect(r, &edge);
    SDL_SetRenderDrawColor(r, 142, 142, 142, 255);
    SDL_RenderDrawRect(r, &box);
}

struct OfficialButton { const char* dir; SDL_Rect rect; };
static const OfficialButton kOfficialButtons[] = {
    {"single-player", {532, 9, 192, 258}},
    {"multi-player",  {495, 265, 161, 188}},
    {"mod-manager",   {500, 482, 159, 129}},
    {"tutorial",      {135, 2, 218, 254}},
    {"map-editor",    {410, 344, 123, 97}},
    {"history",       {290, 198, 160, 147}},
    {"options",       {295, 439, 137, 139}},
    {"exit",          {174, 631, 230, 137}},
};

void DrawMainMenu(SDL_Renderer* r) {
    MainMenu& menu = Menu();
    const Theme& theme = menu.theme;
    static SDL_Texture* official_bg = nullptr;
    static bool official_tried = false;
    if (!official_tried) {
        official_tried = true;
        HAL::TextureManager::Get().LoadTexture("official_main_bg", "../assets/extracted_data/mainmenu/background.png");
        official_bg = HAL::TextureManager::Get().GetTexture("official_main_bg");
    }
    if (official_bg != nullptr) {
        SDL_RenderSetScale(r, 1.0f, 1.0f);
        const SDL_Rect dst{0, 0, 1366, 768};
        SDL_RenderCopy(r, official_bg, nullptr, &dst);
        for (int i = 1; i <= 3; ++i) {
            const std::string id = "official_dlc" + std::to_string(i);
            HAL::TextureManager::Get().LoadTexture(id, "../assets/extracted_data/mainmenu/dlc/dlc" + std::to_string(i) + ".png");
            if (SDL_Texture* t = HAL::TextureManager::Get().GetTexture(id)) {
                const SDL_Rect d{128, 294 + (i - 1) * 84, 159, 101};
                SDL_RenderCopy(r, t, nullptr, &d);
            }
        }
        HAL::TextureManager::Get().LoadTexture("official_about_logo", "../assets/extracted_data/mainmenu/about/up.png");
        if (SDL_Texture* t = HAL::TextureManager::Get().GetTexture("official_about_logo")) {
            const SDL_Rect d{128, 1, 585, 202};
            SDL_RenderCopy(r, t, nullptr, &d);
        }
        SDL_RenderSetScale(r, kUiScaleX, kUiScaleY);
    } else {
        DrawBackground(r, theme);
    }

    const int over = SignAt(S().mx, S().my);
    for (int i = 0; i < kMainChoices; ++i) {
        const MainItem& item = kMainItems[i];
        {
            const char* dir = kOfficialButtons[i].dir;
            const SDL_Rect& rect = kOfficialButtons[i].rect;
            const bool down = S().held && Hit(item.hit, S().mx, S().my);
            const char* state = down ? "down.png" : (i == over ? "hover-up.png" : "up.png");
            const std::string id = std::string("menu_btn_") + dir + "_" + state;
            HAL::TextureManager::Get().LoadTexture(
                id, std::string("../assets/extracted_data/mainmenu/") + dir + "/" + state);
            if (SDL_Texture* t = HAL::TextureManager::Get().GetTexture(id)) {
                SDL_RenderSetScale(r, 1.0f, 1.0f);
                SDL_RenderCopy(r, t, nullptr, &rect);
                SDL_RenderSetScale(r, kUiScaleX, kUiScaleY);
            }
        }
        const SDL_Rect& sign = kOfficialButtons[i].rect;
        const int label_x = static_cast<int>(
            std::lround((sign.x + sign.w * 0.5f) / kUiScaleX));
        const int label_font = i == kZone ? Text::kArial8
                              : i == kEditor ? Text::kArial8 : Text::kGeorgia9B;
        const std::string label = i == kZone ? "MOD管理器" : Get(item.label);
        const int th = Text::Height(label_font);
        // label_at.y is the plaque label cell's top; centre the glyph cell in
        // a nominal 20px plaque label band.
        const int label_y = item.label_at.y + (20 - th) / 2 - 6;
        const int text_w = Text::Width(label_font, label);
        const float max_w = static_cast<float>(item.hit.w) * 0.58f;
        float fit = text_w > 0 ? std::min(1.0f, max_w / static_cast<float>(text_w)) : 1.0f;
        if (i == kEditor) fit = std::min(fit, 0.875f);
        if (i == kMultiplayer) fit = std::min(fit, 0.72f);
        fit = std::max(fit, 0.62f);
        if (fit < 0.995f) {
            SDL_RenderSetScale(r, kUiScaleX * fit, kUiScaleY * fit);
            DrawText(r, label_font, static_cast<int>(std::lround(label_x / fit)),
                     static_cast<int>(std::lround(label_y / fit)), label,
                     theme.text, theme.text_shadow, Align::Centre);
            SDL_RenderSetScale(r, kUiScaleX, kUiScaleY);
        } else {
            DrawText(r, label_font, label_x, label_y, label,
                     theme.text, theme.text_shadow, Align::Centre);
        }

    }

    // The help for whatever the mouse is over, on the parchment.
    int help = -1;
    if (over >= 0) help = kMainItems[over].help;
    const int sub = SubAt(S().mx, S().my);
    if (sub >= 0) help = menu.editor_open ? kEditorItems[sub].help : kSingleItems[sub].help;
    if (const int mp = Multiplayer::HelpAt(Pointer{S().mx, S().my, S().held}); mp >= 0) help = mp;
    if (menu.mods_open) {
        if (!menu.mods_loaded) {
            menu.mods_loaded = true;
            menu.mods.clear();
            menu.mod_conflicts = 0;
            menu.conflict_lines.clear();
            std::ifstream conflict_in("../mods/.conflicts.log");
            if (conflict_in) {
                try {
                    nlohmann::json j; conflict_in >> j;
                    for (const auto& line : j) menu.conflict_lines.push_back(line.get<std::string>());
                    menu.mod_conflicts = static_cast<int>(menu.conflict_lines.size());
                } catch (...) {}
            }
            std::error_code ec;
            auto load_mod = [&](const std::filesystem::path& dir) {
                std::ifstream cfg(dir / "mod.json");
                if (!cfg) return;
                try {
                    nlohmann::json j; cfg >> j;
                    RuntimeMod mod;
                    mod.name = j.value("name", dir.filename().string());
                    mod.version = j.value("version", "");
                    mod.dir = dir.string();
                    mod.enabled = j.value("enabled", true);
                    mod.priority = j.value("priority", 0);
                    menu.mods.push_back(mod);
                } catch (...) {}
            };
            for (const auto& dir : std::filesystem::directory_iterator("../mods", ec)) {
                if (ec || !dir.is_directory()) continue;
                const auto name = dir.path().filename().string();
                if (name == ".unpacked" || name == ".backup") continue;
                load_mod(dir.path());
            }
            const std::filesystem::path unpacked = "../mods/.unpacked";
            if (std::filesystem::is_directory(unpacked, ec)) {
                for (const auto& dir : std::filesystem::directory_iterator(unpacked, ec)) {
                    if (ec || !dir.is_directory()) continue;
                    if (std::filesystem::exists(dir.path() / "mod.json", ec)) load_mod(dir.path());
                    else for (const auto& child : std::filesystem::directory_iterator(dir.path(), ec))
                        if (!ec && child.is_directory()) load_mod(child.path());
                }
            }
            std::sort(menu.mods.begin(), menu.mods.end(), [](const RuntimeMod& a, const RuntimeMod& b) {
                return a.priority == b.priority ? a.name < b.name : a.priority < b.priority;
            });
        }
        std::string title = "MOD管理器";
        if (menu.mod_conflicts > 0) title += "  [! " + std::to_string(menu.mod_conflicts) + "]";
        DrawText(r, Text::kBlackletter14, 600, 486, title,
                 theme.text, theme.text_shadow, Align::Centre);
        if (menu.show_conflicts) {
            int y = 522;
            for (const auto& line : menu.conflict_lines) {
                DrawWrapped(r, Text::kArial9, 400, y, 380, line, theme.text, theme.text_shadow);
                y += 48;
                if (y > 580) break;
            }
            if (menu.conflict_lines.empty()) DrawText(r, Text::kArial9, 400, 522, "没有冲突。", theme.text, theme.text_shadow, Align::Left);
        } else if (menu.mods.empty()) {
            DrawText(r, Text::kArial9, 400, 522, "未安装 MOD。", theme.text,
                     theme.text_shadow, Align::Left);
            DrawText(r, Text::kArial9, 400, 552, "把 MOD 放进数据包 mods/，", theme.text,
                     theme.text_shadow, Align::Left);
            DrawText(r, Text::kArial9, 400, 582, "运行 apply_mods.py 后导入。", theme.text,
                     theme.text_shadow, Align::Left);
        } else {
            int y = 520;
            for (const auto& mod : menu.mods) {
                std::string line = mod.enabled ? "[x] " : "[ ] ";
                line += mod.name;
                if (!mod.version.empty()) line += "  v" + mod.version;
                line += "  p" + std::to_string(mod.priority);
                DrawText(r, Text::kArial9, 400, y, line, theme.text, theme.text_shadow, Align::Left);
                y += 27;
                if (y > 586) break;
            }
        }
    } else if (menu.show_intro_about) {
        DrawText(r, Text::kBlackletter14, 400, 480,
                 "关于OpenAoe2HD", theme.text, theme.text_shadow, Align::Left);
        DrawText(r, Text::kArial9, 400, 512,
                 "此游戏完全免费，感谢支持这份热爱。", theme.text, theme.text_shadow, Align::Left);
        DrawText(r, Text::kArial9, 400, 538,
                 "此启动器由b站up主IceeeCreamM制作。", theme.text, theme.text_shadow, Align::Left);
        DrawText(r, Text::kArial9, 400, 564,
                 "需自备正版游戏文件导入游玩。", theme.text, theme.text_shadow, Align::Left);
    }

    if (menu.editor_open) {
        DrawText(r, Text::kBlackletter14, kSubX + kSubW / 2, 8, Get(9504), theme.text,
                 theme.text_shadow, Align::Centre);
        for (int i = 0; i < static_cast<int>(std::size(kEditorItems)); ++i) {
            Button button{SubRect(i), Get(kEditorItems[i].label), Text::kBlackletter14, SubEnabled(i)};
            const State state = StateOf(button, S().mx, S().my, S().held && menu.sub_pressed == i);
            DrawButton(r, theme, button, state);
        }
    }
    if (menu.single_open) {
        const int sub_center = kSubX + kSubW / 2;
        DrawText(r, Text::kBlackletter14, sub_center, 40, Get(9500), theme.text,
                 theme.text_shadow, Align::Centre);
        DrawText(r, Text::kGeorgia9B, sub_center, 62, Core::Profile::Current().name,
                 theme.text, theme.text_shadow, Align::Centre);
        for (int i = 0; i < static_cast<int>(std::size(kSingleItems)); ++i) {
            static const char* kSingleLabels[] = {
                "官方战役", "占山为王", "抢夺圣物", "至尊王", "协议/禁止快攻",
                "突然死亡", "标准游戏", "弑君模式", "死亡竞赛", "定制关卡",
                "游戏存档及录像"};
            const std::string label = kSingleLabels[std::min<int>(i, 10)];
            const SDL_Rect rr = SubRect(i);
            Button button{rr, "", Text::kBlackletter12, SubEnabled(i)};
            const State state = StateOf(button, S().mx, S().my, S().held && menu.sub_pressed == i);
            DrawButton(r, theme, button, state);
            const int font = Text::kBlackletter12;
            const int tw = Text::Width(font, label);
            const int th = Text::Height(font);
            const int tx = rr.x + (rr.w - tw) / 2;
            const int ty = rr.y + (rr.h - th) / 2 + 1;
            const SDL_Color colour = state == State::Disabled ? theme.disabled
                                   : state == State::Hover ? theme.focus
                                   : state == State::Pressed || state == State::Selected ? theme.state
                                   : theme.text;
            Text::DrawShadowed(r, font, tx, ty, label, colour, theme.text_shadow);
        }
    }
    Multiplayer::DrawMenu(r, theme, Pointer{S().mx, S().my, S().held});

    const SDL_Rect logo_hit{250, 35, 310, 120};
    if (menu.about_open) {
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(r, 0, 0, 0, 185);
        const SDL_Rect shade{0, 0, 800, 600};
        SDL_RenderFillRect(r, &shade);
        const SDL_Rect panel{80, 42, 640, 500};
        SDL_SetRenderDrawColor(r, 12, 10, 8, 238);
        SDL_RenderFillRect(r, &panel);
        SDL_SetRenderDrawColor(r, 198, 164, 95, 220);
        SDL_RenderDrawRect(r, &panel);
        DrawText(r, Text::kBlackletter14, 400, 76, "关于 OpenAoe2HD",
                 theme.text, theme.text_shadow, Align::Centre);
        DrawText(r, Text::kArial9, 400, 112,
                 "Age of Empires II: HD Edition", theme.text, theme.text_shadow, Align::Centre);
        DrawText(r, Text::kArial9, 400, 138,
                 "© Microsoft Corporation. All rights reserved.", theme.text,
                 theme.text_shadow, Align::Centre);
        DrawText(r, Text::kArial9, 400, 190,
                 "此游戏完全免费，感谢支持这份热爱。", theme.text, theme.text_shadow, Align::Centre);
        DrawText(r, Text::kArial9, 400, 220,
                 "此启动器由b站up主IceeeCreamM制作。", theme.text, theme.text_shadow, Align::Centre);
        DrawText(r, Text::kArial9, 400, 250,
                 "需自备正版游戏文件导入游玩。", theme.text, theme.text_shadow, Align::Centre);
        DrawText(r, Text::kArial9, 400, 320,
                 "点击 X 关闭", theme.text, theme.text_shadow, Align::Centre);
        DrawCloseBox(r, theme);
        return;
    }
    // The HD logo doubles as the About button.
    if (SDL_Texture* t = HAL::TextureManager::Get().GetTexture("official_about_logo");
        t != nullptr && SignAt(S().mx, S().my) < 0 && SubAt(S().mx, S().my) < 0 &&
        Hit(logo_hit, S().mx, S().my) && S().held) {
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(r, 255, 238, 190, 28);
        SDL_RenderFillRect(r, &logo_hit);
    }
    DrawCloseBox(r, theme);
}

void OpenFileList(Id which, bool restoring = false);

void MainMenuEvent(const SDL_Event& e) {
    MainMenu& menu = Menu();
    if (e.type == SDL_MOUSEMOTION) {
        static int last_hover = -1;
        const int over = SignAt(e.motion.x, e.motion.y);
        if (over >= 0 && over != last_hover) {
            HAL::Audio::Play(Audio::InterfaceSound::kRollover, 0.55f, 0.0f);
        }
        last_hover = over;
    }
    if (menu.about_open) {
        if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
            menu.about_open = false;
            Click();
        }
        return;
    }
    if (Multiplayer::MenuEvent(e, Pointer{S().mx, S().my, S().held}, S().request)) return;
    if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
        const SDL_Rect logo_hit{250, 35, 310, 120};
        if (SignAt(e.button.x, e.button.y) < 0 && SubAt(e.button.x, e.button.y) < 0 &&
            Hit(logo_hit, e.button.x, e.button.y)) {
            menu.about_open = true;
            menu.show_intro_about = false;
            Click();
            return;
        }
        menu.show_intro_about = false;
        menu.pressed = SignAt(e.button.x, e.button.y);
        menu.sub_pressed = SubAt(e.button.x, e.button.y);
        if (menu.pressed >= 0) HAL::Audio::Play(Audio::InterfaceSound::kButton1, 1.0f, 0.0f);
        // A touch's release can be lost by the Android mouse bridge; the
        // submenu acts on the press as well.
        if (menu.sub_pressed >= 0 && SubEnabled(menu.sub_pressed)) {
            const int sub = menu.sub_pressed;
            Click();
            menu.sub_pressed = -1;
            if (menu.editor_open) {
                menu.editor_open = false;
                if (sub == 0) Ask(Request::Kind::CreateScenario);
                else if (sub == 1) Ask(Request::Kind::EditScenario);
                else Open(Id::CampaignEditor);
            } else {
                switch (sub) {
                case 0: Open(Id::Campaigns); break;
                case 1: Setup::OpenSingle(4); break;   // King of the Hill
                case 2: Setup::OpenSingle(6); break;   // Relic victory
                case 3: Setup::OpenSingle(8); break;   // Supreme King
                case 4: Setup::OpenSingle(7); break;   // Treaty
                case 5: Setup::OpenSingle(9); break;   // Sudden death
                case 6: Setup::OpenSingle(0); break;   // Random Map
                case 7: Setup::OpenSingle(1); break;
                case 8: Setup::OpenSingle(2); break;
                case 9:
                    Screens::Campaigns::PrepareCustom();
                    Open(Id::CustomCampaigns);
                    break;
                case 10: OpenFileList(Id::SavedGames); break;
                default: break;
                }
            }
            return;
        }
    } else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) {
        const int sign = SignAt(e.button.x, e.button.y);
        const int sub = SubAt(e.button.x, e.button.y);
        if (Hit(kCloseBox, e.button.x, e.button.y)) {
            Click();
            Ask(Request::Kind::Quit);
        } else if (menu.mods_open && e.button.y >= 478 && e.button.y <= 510 &&
                   e.button.x >= 430 && e.button.x <= 770 && menu.mod_conflicts > 0) {
            menu.show_conflicts = !menu.show_conflicts;
            Click();
        } else if (menu.mods_open && !menu.show_conflicts && e.button.x >= 400 && e.button.y >= 516) {
            const int row = (e.button.y - 520) / 27;
            if (row >= 0 && row < static_cast<int>(menu.mods.size())) {
                RuntimeMod& mod = menu.mods[row];
                nlohmann::json cfg;
                std::ifstream in(mod.dir + "/mod.json");
                if (in) in >> cfg;
                mod.enabled = !mod.enabled;
                cfg["enabled"] = mod.enabled;
                std::ofstream out(mod.dir + "/mod.json");
                out << cfg.dump(1, '\t');
                Click();
            }
        } else if (sign >= 0 && sign == menu.pressed) {
            switch (sign) {
            case kSinglePlayer:
                menu.about_open = false;
                menu.single_open = !menu.single_open;
                menu.editor_open = false;
                Multiplayer::CloseMenu();
                break;
            case kMultiplayer:
                menu.about_open = false;
                // The Multiplayer menu on the plank.
                menu.single_open = menu.editor_open = false;
                if (Multiplayer::MenuOpen()) Multiplayer::CloseMenu();
                else Multiplayer::OpenMenu();
                break;
            case kZone:
                menu.mods_open = !menu.mods_open;
                menu.about_open = false;
                menu.single_open = menu.editor_open = false;
                Multiplayer::CloseMenu();
                break;
            // Learn to Play: straight to William Wallace's map, its way
            // back the main menu.
            case kLearn: OpenCampaignMap(8, true); break;
            case kEditor:
                // The Map Editor's own menu on the plank.
                menu.editor_open = !menu.editor_open;
                menu.single_open = false;
                Multiplayer::CloseMenu();
                break;
            case kHistory: Open(Id::History); break;
            case kOptions: Open(Id::Options); break;
            case kExit: Ask(Request::Kind::Quit); break;
            default: break;
            }
        } else if (sub >= 0 && sub == menu.sub_pressed && SubEnabled(sub) && menu.editor_open) {
            Click();
            menu.editor_open = false;
            if (sub == 0) Ask(Request::Kind::CreateScenario);
            else if (sub == 1) Ask(Request::Kind::EditScenario);
            else Open(Id::CampaignEditor);
        } else if (sub >= 0 && sub == menu.sub_pressed && SubEnabled(sub)) {
            Click();
            switch (sub) {
            case 0: Open(Id::Campaigns); break;
            case 1: Setup::OpenSingle(0); break;
            case 2: Setup::OpenSingle(1); break;
            case 3: Setup::OpenSingle(2); break;
            case 4: Open(Id::ScenarioSelect); break;
            case 5: OpenFileList(Id::SavedGames); break;
            default: break;
            }
        }
        menu.pressed = -1;
        menu.sub_pressed = -1;
    } else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE) {
        if (menu.single_open) menu.single_open = false;
        if (menu.editor_open) menu.editor_open = false;
        Multiplayer::CloseMenu();
    }
}

// ---------------------------------------------------------------------------
// Options, from the main menu: the player's name, the screen size, the
// volumes and the scroll speed, and the mouse and garrisoning choices, kept
// in the profile.

struct OptionsScreen {
    Theme theme;
    TextField name;
    Button sizes[4];
    Slider music, sound, scroll;
    CheckBox taunts, one_click, two_button, widescreen, no_selection_limit, production_queue, lishu;
    CheckBox english_voices;
    bool font_before = false;
    Slider top_bar, panel, text;   // the interface's sizes, 100% to 200%
    Button ok, cancel;
    int chosen_size = 1;
};

OptionsScreen& OptionsState() {
    static OptionsScreen options;
    return options;
}

void OpenOptions() {
    HAL::TextInput::Want(HAL::TextInput::Kind::None);
    SDL_StopTextInput();
    OptionsScreen& o = OptionsState();
    const auto& profile = Core::Profile::Current();
    o.name = TextField{SDL_Rect{300, 100, 260, 26}, profile.name, 32, true, Text::kGeorgia10B};
    static const char* kSizeLabels[4] = {"High 864p", "Medium 768p", "Low 600p", "1080p"};
    for (int i = 0; i < 4; ++i) {
        o.sizes[i] = Button{SDL_Rect{300 + i * 122, 160, 116, 30}, kSizeLabels[i],
                            Text::kGeorgia10B};
    }
    o.chosen_size = profile.screen_height >= 1080 ? 3
                   : profile.screen_height >= 864 ? 0
                   : profile.screen_height >= 768 ? 1 : 2;
    o.music = Slider{SDL_Rect{300, 230, 260, 22}, profile.music_volume, 10};
    o.sound = Slider{SDL_Rect{300, 280, 260, 22}, profile.sound_volume, 10};
    o.scroll = Slider{SDL_Rect{300, 330, 260, 22}, profile.scroll_speed, 10};
    o.taunts = CheckBox{SDL_Rect{300, 380, 30, 27}, profile.audio_taunts};
    o.one_click = CheckBox{SDL_Rect{300, 415, 30, 27}, profile.one_click_garrison};
    o.two_button = CheckBox{SDL_Rect{300, 450, 30, 27}, profile.two_button_mouse};
    o.widescreen = CheckBox{SDL_Rect{300, 485, 30, 27}, profile.widescreen};
    o.no_selection_limit = CheckBox{SDL_Rect{300, 520, 30, 27}, profile.no_selection_limit};
    o.top_bar = SizeSlider(SDL_Rect{590, 245, 160, 22}, profile.top_bar_size);
    o.panel = SizeSlider(SDL_Rect{590, 315, 160, 22}, profile.panel_size);
    o.text = SizeSlider(SDL_Rect{590, 385, 160, 22}, profile.text_size);
    o.production_queue = CheckBox{SDL_Rect{590, 440, 30, 27}, profile.production_queue};
    o.lishu = CheckBox{SDL_Rect{590, 485, 30, 27}, profile.lishu_font};
    o.english_voices = CheckBox{SDL_Rect{590, 520, 30, 27}, profile.english_voices};
    o.font_before = profile.lishu_font;
    o.ok = Button{SDL_Rect{37, 551, 160, 35}, "OK", Text::kBlackletter14};
    o.cancel = Button{SDL_Rect{217, 551, 163, 35}, Get(4002), Text::kBlackletter14};
}

void DrawOptions(SDL_Renderer* r) {
    OptionsScreen& o = OptionsState();
    const Theme& theme = o.theme;
    DrawBackground(r, theme);
    SDL_SetRenderDrawColor(r, 205, 181, 140, 255);
    const SDL_Rect options_sheet{0, 0, 800, 600};
    SDL_RenderFillRect(r, &options_sheet);
    SDL_SetRenderDrawColor(r, 150, 121, 78, 255);
    SDL_RenderDrawRect(r, &options_sheet);
    const SDL_Color ink = {0, 0, 0, 255};
    DrawText(r, Text::kBlackletter28B, 400, 20, Get(9506), ink, ink, Align::Centre, false);
    DrawText(r, Text::kGeorgia10B, 280, 104, Get(9612), ink, ink, Align::Right, false);
    DrawTextField(r, theme, o.name);
    DrawText(r, Text::kGeorgia10B, 280, 166, Get(9521), ink, ink, Align::Right, false);
    for (int i = 0; i < 4; ++i) {
        State state = StateOf(o.sizes[i], S().mx, S().my, S().held);
        if (i == o.chosen_size && state == State::Normal) state = State::Selected;
        DrawButton(r, theme, o.sizes[i], state);
    }
    struct Labelled { int label; const Slider* s; int low; int high; };
    const Labelled sliders[] = {
        {9515, &o.music, 9517, 9516}, {9514, &o.sound, 9517, 9516}, {9518, &o.scroll, 9520, 9519},
    };
    for (const auto& l : sliders) {
        std::string label = Get(l.label);
        std::replace(label.begin(), label.end(), '\n', ' ');
        DrawText(r, Text::kGeorgia10B, 280, l.s->track.y + 2, label, ink, ink, Align::Right, false);
        DrawSlider(r, theme, *l.s);
        DrawText(r, Text::kArial8, l.s->track.x, l.s->track.y + 24, Get(l.low), ink, ink,
                 Align::Left, false);
        DrawText(r, Text::kArial8, l.s->track.x + l.s->track.w, l.s->track.y + 24, Get(l.high),
                 ink, ink, Align::Right, false);
    }
    struct Box { int label; const CheckBox* c; };
    const Box boxes[] = {{9526, &o.taunts}, {9527, &o.one_click}, {9528, &o.two_button}};
    for (const auto& b : boxes) {
        DrawCheckBox(r, theme, *b.c, S().mx, S().my, S().held);
        DrawText(r, Text::kGeorgia10B, b.c->box.x + b.c->box.w + 10, b.c->box.y + 5, Get(b.label),
                 ink, ink, Align::Left, false);
    }
    // The frame as wide as the screen (Profile::Options::widescreen); its
    // label is in no string table.
    DrawCheckBox(r, theme, o.widescreen, S().mx, S().my, S().held);
    DrawText(r, Text::kGeorgia10B, o.widescreen.box.x + o.widescreen.box.w + 10, o.widescreen.box.y + 5,
             "宽屏", ink, ink, Align::Left, false);
    // No selection limit (Profile::Options::no_selection_limit), likewise.
    DrawCheckBox(r, theme, o.no_selection_limit, S().mx, S().my, S().held);
    DrawText(r, Text::kGeorgia10B, o.no_selection_limit.box.x + o.no_selection_limit.box.w + 10,
             o.no_selection_limit.box.y + 5, "取消选择上限", ink, ink, Align::Left, false);
    // The interface's sizes (Profile::Options::top_bar_size...), likewise.
    DrawSizeSlider(r, theme, o.top_bar, "顶栏大小");
    DrawSizeSlider(r, theme, o.panel, "面板大小");
    DrawSizeSlider(r, theme, o.text, "文字大小");
    // The overview of what is being made (Profile::Options::production_queue),
    // likewise.
    DrawCheckBox(r, theme, o.production_queue, S().mx, S().my, S().held);
    DrawText(r, Text::kGeorgia10B, o.production_queue.box.x + o.production_queue.box.w + 10,
             o.production_queue.box.y + 5, "生产队列", ink, ink, Align::Left, false);
    DrawCheckBox(r, theme, o.english_voices, S().mx, S().my, S().held);
    DrawText(r, Text::kGeorgia10B, o.english_voices.box.x + o.english_voices.box.w + 10,
             o.english_voices.box.y + 5, "英文语音", ink, ink, Align::Left, false);
    DrawButton(r, theme, o.ok, StateOf(o.ok, S().mx, S().my, S().held));
    DrawButton(r, theme, o.cancel, StateOf(o.cancel, S().mx, S().my, S().held));
    DrawCloseBox(r, theme);
}

void OptionsEvent(const SDL_Event& e) {
    OptionsScreen& o = OptionsState();
    if (TypeIntoField(o.name, e)) return;
    if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
        for (Slider* s : {&o.music, &o.sound, &o.scroll, &o.top_bar, &o.panel, &o.text}) {
            if (DragSlider(*s, e.button.x, e.button.y)) return;
        }
        for (CheckBox* c : {&o.taunts, &o.one_click, &o.two_button, &o.widescreen, &o.no_selection_limit,
                            &o.production_queue, &o.english_voices}) {
            if (Hit(c->box, e.button.x, e.button.y)) {
                c->checked = !c->checked;
                Click();
                return;
            }
        }
        o.name.focused = Hit(o.name.rect, e.button.x, e.button.y);
    } else if (e.type == SDL_MOUSEMOTION && S().held) {
        for (Slider* s : {&o.music, &o.sound, &o.scroll, &o.top_bar, &o.panel, &o.text}) {
            DragSlider(*s, e.motion.x, e.motion.y);
        }
    } else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) {
        for (int i = 0; i < 4; ++i) {
            if (Hit(o.sizes[i].rect, e.button.x, e.button.y)) { o.chosen_size = i; Click(); }
        }
        if (Hit(o.ok.rect, e.button.x, e.button.y)) {
            Click();
            auto& profile = Core::Profile::Current();
            if (!o.name.text.empty()) profile.name = o.name.text;
            static const int kW[4] = {1536, 1024, 800, 1920};
            static const int kH[4] = {864, 768, 600, 1080};
            profile.screen_width = kW[o.chosen_size];
            profile.screen_height = kH[o.chosen_size];
            profile.music_volume = o.music.value;
            profile.sound_volume = o.sound.value;
            profile.scroll_speed = o.scroll.value;
            profile.audio_taunts = o.taunts.checked;
            profile.one_click_garrison = o.one_click.checked;
            profile.two_button_mouse = o.two_button.checked;
            profile.widescreen = o.widescreen.checked;
            profile.no_selection_limit = o.no_selection_limit.checked;
            profile.production_queue = o.production_queue.checked;
            profile.english_voices = o.english_voices.checked;
            profile.top_bar_size = SizeOf(o.top_bar);
            profile.panel_size = SizeOf(o.panel);
            profile.text_size = SizeOf(o.text);
            Core::Profile::Save(profile);
            HAL::Audio::SetVolume(static_cast<float>(profile.sound_volume) / 10.0f);
            Audio::Music::SetVolume(profile.music_volume);
            Open(Id::MainMenu);
        } else if (Hit(o.cancel.rect, e.button.x, e.button.y)) {
            Click();
            Open(Id::MainMenu);
        } else if (Hit(kCloseBox, e.button.x, e.button.y)) {
            Ask(Request::Kind::Quit);
        }
    } else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE) {
        Open(Id::MainMenu);
    }
}

// ---------------------------------------------------------------------------
// The history: the book of 50161, its topics down the left page and the one
// chosen on the right, from the CD's History text files, which list their
// own topics in history.txt.

// A piece of a line of the chosen topic, in one font, `x` pixels in.
struct HistoryRun {
    int font = 0;
    int x = 0;
    std::string text;
};

struct HistoryScreen {
    Theme theme;
    std::vector<std::string> titles;
    std::vector<std::string> files;
    int selected = 0;
    int scroll = 0;            // topic list
    int text_scroll = 0;       // lines of the chosen topic
    std::vector<std::vector<HistoryRun>> lines;   // the chosen topic, laid out
    Button back;
    // A press held and dragged up or down the list or the page scrolls it, as
    // a finger does on a touch screen; one that moved is no click.
    bool pressed = false;
    bool dragged = false;
    bool on_list = false;
    int press_y = 0;
    int press_scroll = 0;
    SDL_Texture* art = nullptr;
    int art_index = -1;
};

HistoryScreen& HistoryState() {
    static HistoryScreen history;
    return history;
}

std::string ReadFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream buffer;
    buffer << in.rdbuf();
    std::string text = buffer.str();
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF) {
        text.erase(0, 3);
    }
    // HD history files are UTF-8; the original CD's are Latin-1. Keep valid
    // UTF-8 as it is, and only widen the Latin-1 bytes that need it.
    bool utf8 = true;
    for (size_t i = 0; i < text.size() && utf8; ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c < 0x80) continue;
        int extra = 0;
        if ((c & 0xE0) == 0xC0) extra = 1;
        else if ((c & 0xF0) == 0xE0) extra = 2;
        else if ((c & 0xF8) == 0xF0) extra = 3;
        else { utf8 = false; break; }
        if (i + static_cast<size_t>(extra) >= text.size()) { utf8 = false; break; }
        for (int k = 1; k <= extra; ++k) {
            if ((static_cast<unsigned char>(text[i + k]) & 0xC0) != 0x80) {
                utf8 = false;
                break;
            }
        }
        i += static_cast<size_t>(extra);
    }
    std::string out;
    out.reserve(text.size() * (utf8 ? 1 : 2));
    for (unsigned char c : text) {
        if (c == '\r') continue;
        if (utf8 || c < 0x80) { out += static_cast<char>(c); continue; }
        out += static_cast<char>(0xC0 | (c >> 6));
        out += static_cast<char>(0x80 | (c & 0x3F));
    }
    return out;
}

constexpr const char* kHistoryDir = "../assets/original/History/";
// The right page's text: its width, where it starts, and how many lines show.
constexpr int kHistoryTextW = 400;
constexpr int kHistoryTextX = 330;
constexpr int kHistoryTextY = 80;
constexpr int kHistoryShown = 30;

std::string Lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return std::tolower(c); });
    return text;
}

// The file in `dir` named `name` in any case: history.txt names its files in
// lower case, the CD in mixed, and a phone's file system tells them apart.
std::string FileInAnyCase(const std::string& dir, const std::string& name) {
    const std::string want = Lower(name);
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (Lower(entry.path().filename().string()) == want) return entry.path().string();
    }
    return dir + name;
}

// Lays a topic's text out on the right page: paragraphs on their own lines,
// words wrapped to the page, and <b> and <i> (in either case) each turning
// bold or italic on and, the next time, off again.
void LayOutHistory(const std::string& text, std::vector<std::vector<HistoryRun>>& lines) {
    lines.clear();
    lines.emplace_back();
    bool bold = false, italic = false;
    auto font = [&]() {
        return bold ? (italic ? Text::kGeorgia9BI : Text::kGeorgia9B) : (italic ? Text::kGeorgia9I : Text::kGeorgia9);
    };
    int x = 0;
    // A word's pieces, each in the style it was written in, placed whole.
    std::vector<HistoryRun> word;
    int word_w = 0;
    int space_w = 0;   // the space before the word, in the style it came in
    auto place = [&]() {
        if (word.empty()) return;
        if (x > 0 && x + space_w + word_w > kHistoryTextW) {
            lines.emplace_back();
            x = 0;
        } else if (x > 0) {
            x += space_w;
        }
        for (HistoryRun& run : word) {
            run.x = x;
            x += Text::Width(run.font, run.text);
            lines.back().push_back(std::move(run));
        }
        word.clear();
        word_w = 0;
    };
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '<' && i + 2 < text.size() && text[i + 2] == '>' &&
            (text[i + 1] == 'b' || text[i + 1] == 'B' || text[i + 1] == 'i' || text[i + 1] == 'I')) {
            if (text[i + 1] == 'b' || text[i + 1] == 'B') bold = !bold;
            else italic = !italic;
            i += 2;
            continue;
        }
        if (c == '\n' || c == ' ' || c == '\t') {
            place();
            if (c == '\n') {
                lines.emplace_back();
                x = 0;
            }
            space_w = Text::Width(font(), " ");
            continue;
        }
        if (word.empty() || word.back().font != font()) word.push_back(HistoryRun{font(), 0, {}});
        word.back().text += c;
        word_w = 0;
        for (const HistoryRun& run : word) word_w += Text::Width(run.font, run.text);
    }
    place();
}

void LoadHistoryTopic(HistoryScreen& h) {
    h.lines.clear();
    h.text_scroll = 0;
    if (h.selected < 0 || h.selected >= static_cast<int>(h.files.size())) return;
    LayOutHistory(ReadFile(FileInAnyCase(kHistoryDir, h.files[h.selected])), h.lines);
}

void OpenHistory() {
    HistoryScreen& h = HistoryState();
    h.titles.clear();
    h.files.clear();
    // Fixed list: the HD data's history index may be older than the text
    // files installed beside it, and importers that copy by size can leave a
    // short index behind.
    static const std::pair<const char*, const char*> kHistory[] = {
        {"不列颠", "01-british.txt"}, {"法兰克", "02-franks.txt"},
        {"哥特", "03-goths.txt"}, {"条顿", "04-teutons.txt"},
        {"日本", "05-japanese.txt"}, {"中国", "06-chinese.txt"},
        {"拜占庭", "07-byzantines.txt"}, {"波斯", "08-persians.txt"},
        {"萨拉森", "09-saracens.txt"}, {"土耳其", "10-turks.txt"},
        {"维京", "11-vikings.txt"}, {"蒙古", "12-mongols.txt"},
        {"凯尔特", "13-celts.txt"}, {"西班牙", "14-spanish.txt"},
        {"阿兹特克", "15-aztecs.txt"}, {"玛雅", "16-mayans.txt"},
        {"匈奴", "17-huns.txt"}, {"高丽", "18-koreans.txt"},
        {"意大利", "19-italians.txt"}, {"印度", "20-indians.txt"},
        {"斯拉夫", "21-slavs.txt"}, {"马扎尔", "22-magyars.txt"},
        {"柏柏尔", "23-berbers.txt"}, {"葡萄牙", "24-portuguese.txt"},
        {"埃塞俄比亚", "25-ethiopians.txt"}, {"马里", "26-malians.txt"},
        {"高棉", "27-khmer.txt"}, {"马来", "28-malay.txt"},
        {"越南", "29-vietnamese.txt"}, {"缅甸", "30-burmese.txt"},
        {"印加", "31-incas.txt"},
    };
    for (const auto& [title, file] : kHistory) {
        h.titles.emplace_back(title);
        h.files.emplace_back(file);
    }
    h.selected = 0;
    h.scroll = 0;
    if (h.art != nullptr) SDL_DestroyTexture(h.art);
    h.art = nullptr;
    h.art_index = -1;
    LoadHistoryTopic(h);
    h.back = Button{SDL_Rect{564, 560, 196, 30}, Get(20300), Text::kBlackletter14};
}

constexpr SDL_Rect kHistoryList = {14, 16, 106, 480};
constexpr SDL_Rect kHistoryArt = {128, 24, 142, 310};
constexpr int kHistoryRowH = 15;

void DrawHistory(SDL_Renderer* r) {
    HistoryScreen& h = HistoryState();
    const Theme& theme = h.theme;
    DrawBackground(r, theme);
    const SDL_Color ink = {0, 0, 0, 255};
    const SDL_Color lit = theme.focus;
    if (h.art_index != h.selected) {
        if (h.art != nullptr) SDL_DestroyTexture(h.art);
        h.art = nullptr;
        h.art_index = h.selected;
        char path[256];
        std::snprintf(path, sizeof(path), "../assets/original/History/pics/picv5_%02d.png",
                      h.selected + 1);
        int aw = 0, ah = 0, an = 0;
        stbi_uc* pixels = stbi_load(path, &aw, &ah, &an, 4);
        if (pixels != nullptr) {
            h.art = SDL_CreateTexture(r, SDL_PIXELFORMAT_ABGR8888,
                                      SDL_TEXTUREACCESS_STATIC, aw, ah);
            if (h.art != nullptr) {
                SDL_SetTextureBlendMode(h.art, SDL_BLENDMODE_BLEND);
                SDL_UpdateTexture(h.art, nullptr, pixels, aw * 4);
            }
            stbi_image_free(pixels);
        }
    }
    if (h.art != nullptr) {
        int aw = 0, ah = 0;
        SDL_QueryTexture(h.art, nullptr, nullptr, &aw, &ah);
        const float scale = std::min(static_cast<float>(kHistoryArt.w) / aw,
                                     static_cast<float>(kHistoryArt.h) / ah);
        SDL_FRect dst{static_cast<float>(kHistoryArt.x) + (kHistoryArt.w - aw * scale) / 2.0f,
                      static_cast<float>(kHistoryArt.y) + (kHistoryArt.h - ah * scale) / 2.0f,
                      aw * scale, ah * scale};
        SDL_RenderCopyF(r, h.art, nullptr, &dst);
    }
    // One larger column down the whole left page: 31 topics at 15px.
    for (int i = 0; i < static_cast<int>(h.titles.size()) && i < 31; ++i) {
        const SDL_Rect cell{kHistoryList.x, kHistoryList.y + i * kHistoryRowH,
                            kHistoryList.w, kHistoryRowH};
        const bool over = Hit(cell, S().mx, S().my);
        Text::Draw(r, Text::kGeorgia10B, cell.x, cell.y, h.titles[i],
                   i == h.selected ? lit : over ? theme.text : ink);
    }
    // The chosen topic, laid out when it was chosen.
    const int line_h = Text::Height(Text::kGeorgia9);
    for (int i = 0; i < kHistoryShown && h.text_scroll + i < static_cast<int>(h.lines.size()); ++i) {
        for (const HistoryRun& run : h.lines[static_cast<size_t>(h.text_scroll + i)]) {
            Text::Draw(r, run.font, kHistoryTextX + run.x, kHistoryTextY + i * line_h, run.text, ink);
        }
    }
    DrawButton(r, theme, h.back, StateOf(h.back, S().mx, S().my, S().held));
}

// How far a press moves before it is a drag rather than a click, in pixels.
constexpr int kHistoryDragSlack = 6;

void HistoryEvent(const SDL_Event& e) {
    HistoryScreen& h = HistoryState();
    const int list_most = 0;
    const int text_most = std::max(0, static_cast<int>(h.lines.size()) - kHistoryShown);
    if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
        h.pressed = true;
        h.dragged = false;
        h.on_list = e.button.x < 300;
        h.press_y = e.button.y;
        h.press_scroll = h.on_list ? h.scroll : h.text_scroll;
        return;
    }
    if (e.type == SDL_MOUSEMOTION && h.pressed) {
        const int dy = e.motion.y - h.press_y;
        if (std::abs(dy) > kHistoryDragSlack) h.dragged = true;
        if (!h.dragged) return;
        if (h.on_list) {
            h.scroll = std::clamp(h.press_scroll - dy / kHistoryRowH, 0, list_most);
        } else {
            h.text_scroll = std::clamp(h.press_scroll - dy / Text::Height(Text::kGeorgia9), 0, text_most);
        }
        return;
    }
    if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) {
        const bool dragged = h.dragged;
        h.pressed = false;
        h.dragged = false;
        if (dragged) return;
        if (Hit(h.back.rect, e.button.x, e.button.y)) { Click(); Open(Id::MainMenu); return; }
        if (Hit(kHistoryList, e.button.x, e.button.y)) {
            const int index = (e.button.y - kHistoryList.y) / kHistoryRowH;
            if (index >= 0 && index < static_cast<int>(h.titles.size())) {
                h.selected = index;
                LoadHistoryTopic(h);
                Click();
            }
        }
    } else if (e.type == SDL_MOUSEWHEEL) {
        if (S().mx < 300) {
            h.scroll = std::clamp(h.scroll - e.wheel.y, 0, list_most);
        } else {
            h.text_scroll = std::clamp(h.text_scroll - e.wheel.y * 3, 0, text_most);
        }
    } else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE) {
        Open(Id::MainMenu);
    }
}

// ---------------------------------------------------------------------------
// Lists of files to choose from: saved games and recorded
// games, on the plain parchment.

struct FileList {
    Theme theme;
    Id which = Id::SavedGames;
    ListBox list;
    std::vector<std::string> paths;
    Button ok, cancel;
    // Chosen to host again as a network game, from the multiplayer screen.
    bool restoring = false;
};

FileList& Files() {
    static FileList files;
    return files;
}

} // namespace

std::vector<std::string> FilesIn(const std::string& dir, const std::vector<std::string>& exts) {
    std::vector<std::string> out;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file()) continue;
        std::string ext = entry.path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
        if (std::find(exts.begin(), exts.end(), ext) != exts.end()) {
            out.push_back(entry.path().string());
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::string ScenariosDir() {
    const std::string base = HAL::Platform::PrefPath("Scenario");
    return base.empty() ? "../assets/original/Scenario/" : base;
}

std::string AiDir() {
    const std::string base = HAL::Platform::PrefPath("AI");
    return base.empty() ? "../assets/original/AI/" : base;
}

std::string CampaignsDir() {
    const std::string base = HAL::Platform::PrefPath("Campaign");
    return base.empty() ? "../assets/original/Campaign/" : base;
}

std::string SavedGamesDir() {
    const std::string base = HAL::Platform::PrefPath("SaveGame");
    return base.empty() ? "../assets/original/SaveGame/" : base;
}

namespace {

void OpenFileList(Id which, bool restoring) {
    FileList& f = Files();
    f.which = which;
    f.restoring = restoring;
    f.paths = FilesIn(SavedGamesDir(), {".gam", ".mgl"});
    f.list = ListBox{SDL_Rect{120, 130, 360, 330}, {}, f.paths.empty() ? -1 : 0, 0,
                     Text::kGeorgia10B};
    for (const auto& path : f.paths) {
        f.list.items.push_back(std::filesystem::path(path).stem().string());
    }
    f.ok = Button{SDL_Rect{240, 480, 150, 34}, Get(4001), Text::kBlackletter14};
    f.cancel = Button{SDL_Rect{410, 480, 150, 34}, Get(4002), Text::kBlackletter14};
    Open(which);
}

void DrawFileList(SDL_Renderer* r) {
    FileList& f = Files();
    const Theme& theme = f.theme;
    SDL_SetRenderDrawColor(r, 10, 8, 6, 255);
    const SDL_Rect full{0, 0, kMenuWidth, kMenuHeight};
    SDL_RenderFillRect(r, &full);
    const SDL_Rect panel{60, 50, 680, 500};
    SDL_SetRenderDrawColor(r, 205, 180, 140, 255);
    SDL_RenderFillRect(r, &panel);
    DrawBevel(r, theme, panel, false);
    const SDL_Color ink = {0, 0, 0, 255};
    DrawText(r, Text::kBlackletter28B, 400, 88, Get(9223), ink, ink, Align::Centre, false);
    DrawListBox(r, theme, f.list, S().mx, S().my);
    // The selected save's thumbnail, captured when it was written.
    if (f.list.selected >= 0 && f.list.selected < static_cast<int>(f.paths.size())) {
        const std::string thumb = f.paths[static_cast<size_t>(f.list.selected)] + ".bmp";
        static std::unordered_map<std::string, SDL_Texture*> thumbs;
        SDL_Texture* tex = nullptr;
        auto it = thumbs.find(thumb);
        if (it != thumbs.end()) tex = it->second;
        else {
            int w = 0, h = 0, c = 0;
            unsigned char* px = stbi_load(thumb.c_str(), &w, &h, &c, 4);
            if (px != nullptr) {
                SDL_Surface* surf = SDL_CreateRGBSurfaceWithFormatFrom(
                    px, w, h, 32, w * 4, SDL_PIXELFORMAT_ABGR8888);
                if (surf != nullptr) {
                    tex = SDL_CreateTextureFromSurface(r, surf);
                    SDL_FreeSurface(surf);
                }
                stbi_image_free(px);
            }
            thumbs[thumb] = tex;
        }
        const SDL_Rect shot{500, 130, 220, 150};
        SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
        SDL_RenderFillRect(r, &shot);
        if (tex != nullptr) {
            SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
            SDL_RenderCopy(r, tex, nullptr, &shot);
        }
        const std::string& selected = f.paths[static_cast<size_t>(f.list.selected)];
        static std::unordered_map<std::string, std::vector<std::string>> info_cache;
        auto cached = info_cache.find(selected);
        if (cached == info_cache.end()) {
            std::vector<std::string> info;
            struct stat st {};
            if (stat(selected.c_str(), &st) == 0) {
                char when[64] = {};
                if (const std::tm* tm = std::localtime(&st.st_mtime))
                    std::strftime(when, sizeof(when), "%Y-%m-%d %H:%M", tm);
                info.push_back(when);
                char size[32];
                std::snprintf(size, sizeof(size), "%.1f MB",
                              static_cast<double>(st.st_size) / (1024.0 * 1024.0));
                info.push_back(size);
            }
            if (std::filesystem::path(selected).extension() == ".mgl") {
                Save::Recording rec;
                if (Save::ReadRecording(selected, rec)) {
                    uint64_t tick = 0;
                    if (!rec.turns.empty()) tick = rec.turns.back().tick;
                    if (!rec.checks.empty()) tick = std::max(tick, rec.checks.back().tick);
                    const int seconds = static_cast<int>(tick * 16 / 1000);
                    char duration[32];
                    std::snprintf(duration, sizeof(duration), "时长 %d:%02d", seconds / 60, seconds % 60);
                    info.push_back(duration);
                }
            }
            cached = info_cache.emplace(selected, std::move(info)).first;
        }
        int y = 292;
        for (const std::string& line : cached->second) {
            DrawText(r, Text::kArial9, 500, y, line, ink, ink, Align::Left, false);
            y += 22;
        }
    }
    Button ok = f.ok;
    ok.enabled = f.list.selected >= 0;
    DrawButton(r, theme, ok, StateOf(ok, S().mx, S().my, S().held));
    DrawButton(r, theme, f.cancel, StateOf(f.cancel, S().mx, S().my, S().held));
    DrawCloseBox(r, theme);
}

void FileListEvent(const SDL_Event& e) {
    FileList& f = Files();
    if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
        ClickListBox(f.list, e.button.x, e.button.y);
    } else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) {
        if (Hit(f.ok.rect, e.button.x, e.button.y) && f.list.selected >= 0) {
            Click();
            S().request.path = f.paths[f.list.selected];
            S().request.entry = -1;
            const std::string ext = std::filesystem::path(S().request.path).extension().string();
            if (f.restoring && ext == ".gam") {
                Multiplayer::Restore(S().request.path);
                S().request = Request{};
                return;
            }
            Ask(ext == ".mgl" ? Request::Kind::PlayRecording : Request::Kind::LoadGame);
        } else if (Hit(f.cancel.rect, e.button.x, e.button.y)) {
            Click();
            Open(Id::MainMenu);
        } else if (Hit(kCloseBox, e.button.x, e.button.y)) {
            Ask(Request::Kind::Quit);
        }
    } else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE) {
        Open(Id::MainMenu);
    }
}

// ---------------------------------------------------------------------------
// The loading screen: the setup screen's parchment while the game is made.

struct Loading {
    Theme theme;
};

Loading& LoadingState() {
    static Loading loading;
    return loading;
}

void DrawLoading(SDL_Renderer* r) {
    const Theme& theme = LoadingState().theme;
    DrawBackground(r, theme);
    const SDL_Color ink = {0, 0, 0, 255};
    // "~ Generating Map ~", and how far along.
    DrawText(r, Text::kBlackletter28B, 400, 250, Get(10661), ink, ink, Align::Centre, false);
    const SDL_Rect bar = {250, 320, 300, 20};
    DrawShaded(r, theme, bar);
    DrawBevel(r, theme, bar, true);
    const int filled = (bar.w - 6) * std::clamp(S().loading, 0, 100) / 100;
    SDL_SetRenderDrawColor(r, theme.focus.r, theme.focus.g, theme.focus.b, 255);
    const SDL_Rect fill = {bar.x + 3, bar.y + 3, filled, bar.h - 6};
    SDL_RenderFillRect(r, &fill);
}

// ---------------------------------------------------------------------------
// The credits: the team's drawings, one after another.

void DrawCredits(SDL_Renderer* r) {
    static Theme theme = MakeTheme(Sin::kCredits, kMenuWidth, kMenuHeight);
    DrawBackground(r, theme);

    // HD's own credits.txt, scrolled over the parchment. It lives in the
    // APK's assets so the screen also works before the data package has been
    // imported.
    static std::vector<std::string> lines;
    static Uint64 started = 0;
    if (lines.empty()) {
        SDL_RWops* file = SDL_RWFromFile("credits.txt", "rb");
        if (file != nullptr) {
            const Sint64 size = SDL_RWsize(file);
            if (size > 0) {
                std::string text(static_cast<size_t>(size), '\0');
                SDL_RWread(file, text.data(), 1, static_cast<size_t>(size));
                size_t at = 0;
                while (at <= text.size()) {
                    const size_t end = text.find('\n', at);
                    lines.push_back(text.substr(at, end == std::string::npos ? std::string::npos : end - at));
                    if (end == std::string::npos) break;
                    at = end + 1;
                }
            }
            SDL_RWclose(file);
        }
        started = SDL_GetTicks64();
    }
    if (lines.empty()) return;
    const int line_h = 14;
    const int view_top = 76, view_bottom = kMenuHeight - 70;
    const int span = static_cast<int>(lines.size()) * line_h + (view_bottom - view_top);
    const int scroll = static_cast<int>(((SDL_GetTicks64() - started) / 45) % static_cast<Uint64>(span));
    SDL_Rect clip{70, view_top, kMenuWidth - 140, view_bottom - view_top};
    SDL_RenderSetClipRect(r, &clip);
    for (size_t i = 0; i < lines.size(); ++i) {
        const int y = view_bottom - scroll + static_cast<int>(i) * line_h;
        if (y < view_top - line_h || y > view_bottom) continue;
        const std::string& line = lines[i];
        if (line.empty()) continue;
        const bool heading = !line.empty() && line[0] == '-';
        Text::Draw(r, heading ? Text::kGeorgia10B : Text::kArial9, 96, y, line,
                   heading ? SDL_Color{255, 226, 150, 255} : SDL_Color{235, 232, 218, 255});
    }
    SDL_RenderSetClipRect(r, nullptr);
}

} // namespace

void Init() {
    Menu().theme = MakeTheme(Sin::kMainMenu, kMenuWidth, kMenuHeight);
    Campaigns::Init();
    Setup::Init();
    Multiplayer::Init();
    OptionsState().theme = MakeTheme(Sin::kParchment, kMenuWidth, kMenuHeight);
    HistoryState().theme = MakeTheme(Sin::kHistory, kMenuWidth, kMenuHeight);
    Files().theme = MakeTheme(Sin::kParchment, kMenuWidth, kMenuHeight);
    LoadingState().theme = MakeTheme(Sin::kParchment, kMenuWidth, kMenuHeight);
    Menu().has_scenarios = !FilesIn("../assets/original/Scenario", {".scn", ".scx"}).empty() ||
                           !FilesIn(ScenariosDir(), {".scn", ".scx"}).empty() ||
                           !FilesIn("../original_game_1999/GOODIES", {".scn", ".scx"}).empty();
    Menu().has_saves = !FilesIn(SavedGamesDir(), {".gam", ".mgl"}).empty();
}

void Open(Id screen) {
    S().current = screen;
    if (screen == Id::MainMenu) {
        // A win's dialogs may have left the UI-only touch state, or a button
        // held, behind them; the menu starts clean.
        HAL::Touch::Reset();
        HAL::Touch::SetUiOnly(false);
        HAL::Pointer::Release(SDL_BUTTON_LEFT);
        // A multiplayer menu left open behind the game would keep eating the
        // menu's clicks, leaving only hover feedback.
        Multiplayer::CloseMenu();
        Menu().single_open = false;
        Menu().editor_open = false;
        S().held = false;
        S().mx = S().my = -1;
        S().request = Request{};
    }
    switch (screen) {
    case Id::MainMenu: Menu().single_open = Menu().single_open && true; break;
    case Id::Options: OpenOptions(); break;
    case Id::History: OpenHistory(); break;
    case Id::Campaigns: Campaigns::PrepareBook(); break;
    case Id::DlcCampaign: Campaigns::PrepareDlc(); break;
    case Id::ScenarioSelect: Campaigns::PrepareSelect(); break;
    case Id::CampaignEditor: Campaigns::PrepareCampaignEditor(); break;
    default: break;
    }
    if (screen != Id::MultiplayerSetup) {
        HAL::TextInput::Want(screen == Id::CampaignEditor ? HAL::TextInput::Kind::Fields
                                                          : HAL::TextInput::Kind::None);
    }
}

Id Current() { return S().current; }

void HandleEvent(const SDL_Event& raw) {
    SDL_Event e = raw;
    // The menu art is kRenderWidth wide, centred in the game frame; the
    // letterbox to its left and right is not part of the menu.
    int frame_w = kRenderWidth;
    if (const HAL::Window* window = HAL::MainWindow()) frame_w = window->GetWidth();
    const float menu_offx = (frame_w - kRenderWidth) * 0.5f;
    if (e.type == SDL_MOUSEMOTION) {
        e.motion.x = static_cast<int>((e.motion.x - menu_offx) / kUiScaleX);
        e.motion.y = static_cast<int>(e.motion.y / kUiScaleY);
    } else if (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP) {
        e.button.x = static_cast<int>((e.button.x - menu_offx) / kUiScaleX);
        e.button.y = static_cast<int>(e.button.y / kUiScaleY);
    }
    Shared& s = S();
    if (e.type == SDL_MOUSEMOTION) {
        s.mx = e.motion.x;
        s.my = e.motion.y;
    } else if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
        s.held = true;
        s.mx = e.button.x;
        s.my = e.button.y;
    } else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) {
        s.held = false;
    }
    if (TechTree::IsOpen()) {
        TechTree::HandleEvent(e, kMenuWidth, kMenuHeight);
        return;
    }
    switch (s.current) {
    case Id::MainMenu: MainMenuEvent(e); break;
    case Id::GameSetup:
    case Id::MultiplayerSetup: Setup::HandleEvent(e, Pointer{s.mx, s.my, s.held}, s.request); break;
    case Id::Options: OptionsEvent(e); break;
    case Id::History: HistoryEvent(e); break;
    case Id::Multiplayer: Multiplayer::WaitEvent(e, Pointer{s.mx, s.my, s.held}); break;
    case Id::Campaigns:
    case Id::CampaignMap:
    case Id::ScenarioSelect:
    case Id::Mission:
    case Id::Aftermath:
    case Id::CustomCampaigns:
    case Id::CampaignEditor:
    case Id::DlcCampaign:
        Campaigns::HandleEvent(s.current, e, Campaigns::Pointer{s.mx, s.my, s.held}, s.request);
        break;
    case Id::SavedGames: FileListEvent(e); break;
    case Id::Credits:
        if (e.type == SDL_MOUSEBUTTONUP || e.type == SDL_KEYDOWN) Open(Id::MainMenu);
        break;
    default: break;
    }
}

void Draw(SDL_Renderer* r) {
    SDL_RenderSetScale(r, kUiScaleX, kUiScaleY);
    if (TechTree::IsOpen()) {
        TechTree::Draw(r, nullptr, kMenuWidth, kMenuHeight);
        SDL_RenderSetScale(r, 1.0f, 1.0f);
        return;
    }
    switch (S().current) {
    case Id::MainMenu: DrawMainMenu(r); break;
    case Id::GameSetup:
    case Id::MultiplayerSetup: Setup::Draw(r, Pointer{S().mx, S().my, S().held}); break;
    case Id::Options: DrawOptions(r); break;
    case Id::History: DrawHistory(r); break;
    case Id::Multiplayer: Multiplayer::DrawWait(r, Pointer{S().mx, S().my, S().held}); break;
    case Id::Campaigns:
    case Id::CampaignMap:
    case Id::ScenarioSelect:
    case Id::Mission:
    case Id::Aftermath:
    case Id::CustomCampaigns:
    case Id::CampaignEditor:
    case Id::DlcCampaign:
        Campaigns::Draw(S().current, r, Campaigns::Pointer{S().mx, S().my, S().held});
        break;
    case Id::SavedGames: DrawFileList(r); break;
    case Id::Loading: DrawLoading(r); break;
    case Id::Credits: DrawCredits(r); break;
    default: break;
    }
    SDL_RenderSetScale(r, 1.0f, 1.0f);
}

Request TakeRequest() {
    Request request = S().request;
    S().request = Request{};
    return request;
}

void Update() {
    Multiplayer::Update(S().request);
    Setup::Update(S().request);
}

Net::Session TakeNetworkSession() { return Multiplayer::TakeSession(); }

void OpenRestoreList() { OpenFileList(Id::SavedGames, true); }

void OpenMultiplayerMenu() { Multiplayer::OpenMenu(); }

void SetLoadingProgress(int percent) { S().loading = percent; }

void OpenSavedGames() {
    OpenFileList(Id::SavedGames);
}

void OpenDlcMap() {
    S().current = Id::DlcCampaign;
    Campaigns::ShowDlcMap();
}

void OpenCampaignMap(int number, bool from_main_menu) {
    Campaigns::PrepareMap(number, from_main_menu);
    Open(Id::CampaignMap);
}

void OpenMission(const Scenario::File& file) {
    Campaigns::PrepareMission(file);
    Open(Id::Mission);
}

bool OpenAftermath(const Scenario::File& file, bool won) {
    if (!Campaigns::PrepareAftermath(file, won)) return false;
    Open(Id::Aftermath);
    return true;
}

void ReturnFromScenario() {
    Campaigns::Return();
}

} // namespace Screens
