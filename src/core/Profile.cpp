#include "Profile.h"

#include "hal/Platform.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace Core::Profile {

namespace {

std::string Path() {
    const std::string base = HAL::Platform::PrefPath("Profile");
    return base.empty() ? "profile.txt" : base + "profile.txt";
}

} // namespace

Options Load() {
    Options options;
    std::ifstream in(Path());
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream row(line);
        std::string key;
        row >> key;
        std::string rest;
        std::getline(row, rest);
        while (!rest.empty() && rest.front() == ' ') rest.erase(rest.begin());
        const int value = std::atoi(rest.c_str());
        if (key == "name") options.name = rest;
        else if (key == "screen_width") options.screen_width = value;
        else if (key == "screen_height") options.screen_height = value;
        else if (key == "music_volume") options.music_volume = value;
        else if (key == "sound_volume") options.sound_volume = value;
        else if (key == "scroll_speed") options.scroll_speed = value;
        else if (key == "game_speed") options.game_speed = value;
        else if (key == "two_button_mouse") options.two_button_mouse = value != 0;
        else if (key == "one_click_garrison") options.one_click_garrison = value != 0;
        else if (key == "audio_taunts") options.audio_taunts = value != 0;
        else if (key == "graphics_detail") options.graphics_detail = value;
        else if (key == "widescreen") options.widescreen = value != 0;
        else if (key == "widescreen_overlay") options.widescreen_overlay = value != 0;
        else if (key == "show_groups") options.show_groups = value != 0;
        else if (key == "show_side_buttons") options.show_side_buttons = value != 0;
        else if (key == "lishu_font") options.lishu_font = value != 0;
        else if (key == "simulated_mouse") options.simulated_mouse = value != 0;
        else if (key == "mouse_dpi") options.mouse_dpi = std::max(100, std::min(2000, value));
        else if (key == "english_voices") options.english_voices = value != 0;
        else if (key == "no_selection_limit") options.no_selection_limit = value != 0;
        else if (key == "production_queue") options.production_queue = value != 0;
        else if (key == "vsync") options.vsync = value != 0;
        else if (key == "fps_limit") options.fps_limit = value;
        else if (key == "hud_revision") options.hud_revision = value;
        else if (key == "layout_revision") options.layout_revision = value;
        else if (key == "top_bar_size") options.top_bar_size = value;
        else if (key == "panel_size") options.panel_size = value;
        else if (key == "text_size") options.text_size = value;
        else if (key == "connection") options.connection = value;
        else if (key == "recent_game" && options.recent_games.size() < kRecentGames) {
            // The address, then the host's name.
            const size_t space = rest.find(' ');
            if (space != std::string::npos) {
                options.recent_games.push_back({rest.substr(space + 1), rest.substr(0, space)});
            }
        }
    }
    // 30 fps is no longer offered: old profiles are moved to the default.
    options.fps_limit = options.fps_limit >= 120 ? 120 : options.fps_limit >= 60 ? 60 : 120;
    // Older profiles kept HUD scales that now occupy most of a handheld
    // screen. One-time migration back to 100%.
    if (options.hud_revision < 1) {
        options.top_bar_size = 100;
        options.panel_size = 100;
        options.text_size = 100;
        options.hud_revision = 1;
    }
    // Older profiles defaulted to the saved 4:3 size; the stock layout is
    // now the adaptive, full-width one.
    if (options.layout_revision < 1) {
        options.widescreen = true;
        options.widescreen_overlay = false;
        options.layout_revision = 2;
    } else if (options.layout_revision < 2) {
        // First launch of the B-HUD build: start at the High profile, never
        // at an old 1024/1280 layout that would look like the official HUD.
        options.screen_width = 1536;
        options.screen_height = 864;
        options.widescreen = true;
        options.widescreen_overlay = false;
        options.layout_revision = 2;
    }
    for (int* size : {&options.top_bar_size, &options.panel_size, &options.text_size}) {
        *size = std::clamp(*size, kInterfaceSizeLeast, kInterfaceSizeMost);
    }
    // No name yet: the machine's user name.
    if (options.name.empty()) {
        if (const char* user = std::getenv("USER")) options.name = user;
        else if (const char* user_name = std::getenv("USERNAME")) options.name = user_name;
    }
    // The four screen sizes.
    if (!((options.screen_width == 800 && options.screen_height == 600) ||
          (options.screen_width == 1024 && options.screen_height == 768) ||
          (options.screen_width == 1280 && options.screen_height == 1024) ||
          (options.screen_width == 1536 && options.screen_height == 864) ||
          (options.screen_width == 1920 && options.screen_height == 1080))) {
        options.screen_width = 1024;
        options.screen_height = 768;
    }
    return options;
}

void Save(const Options& options) {
    std::ofstream out(Path());
    out << "name " << options.name << "\n"
        << "screen_width " << options.screen_width << "\n"
        << "screen_height " << options.screen_height << "\n"
        << "music_volume " << options.music_volume << "\n"
        << "sound_volume " << options.sound_volume << "\n"
        << "scroll_speed " << options.scroll_speed << "\n"
        << "game_speed " << options.game_speed << "\n"
        << "two_button_mouse " << (options.two_button_mouse ? 1 : 0) << "\n"
        << "one_click_garrison " << (options.one_click_garrison ? 1 : 0) << "\n"
        << "audio_taunts " << (options.audio_taunts ? 1 : 0) << "\n"
        << "graphics_detail " << options.graphics_detail << "\n"
        << "widescreen " << (options.widescreen ? 1 : 0) << "\n"
        << "widescreen_overlay " << (options.widescreen_overlay ? 1 : 0) << "\n"
        << "show_groups " << (options.show_groups ? 1 : 0) << "\n"
        << "show_side_buttons " << (options.show_side_buttons ? 1 : 0) << "\n"
        << "lishu_font " << (options.lishu_font ? 1 : 0) << "\n"
        << "simulated_mouse " << (options.simulated_mouse ? 1 : 0) << "\n"
        << "mouse_dpi " << options.mouse_dpi << "\n"
        << "english_voices " << (options.english_voices ? 1 : 0) << "\n"
        << "no_selection_limit " << (options.no_selection_limit ? 1 : 0) << "\n"
        << "production_queue " << (options.production_queue ? 1 : 0) << "\n"
        << "vsync " << (options.vsync ? 1 : 0) << "\n"
        << "fps_limit " << options.fps_limit << "\n"
        << "hud_revision " << options.hud_revision << "\n"
        << "layout_revision " << options.layout_revision << "\n"
        << "top_bar_size " << options.top_bar_size << "\n"
        << "panel_size " << options.panel_size << "\n"
        << "text_size " << options.text_size << "\n"
        << "connection " << options.connection << "\n";
    for (const RecentGame& game : options.recent_games) {
        out << "recent_game " << game.address << " " << game.name << "\n";
    }
}

Options& Current() {
    static Options options = Load();
    return options;
}

} // namespace Core::Profile
