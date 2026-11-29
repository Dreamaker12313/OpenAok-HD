#include "Slides.h"

#include "hal/Audio.h"
#include "core/Profile.h"
#include "hal/GraphicCache.h"
#include "hal/SlpFile.h"
#include "hal/stb/stb_image.h"
#include "rendering/Text.h"

#include <algorithm>
#include <android/log.h>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <vector>

namespace Screens::Slides {

std::string g_debug_narration;

namespace Text = Rendering::Text;

namespace {

constexpr int kW = 800;
constexpr int kH = 600;
constexpr int kLevels = 20;      // the .bln's tables
constexpr uint32_t kSlides = 1;  // the one entry of a loose SLP's archive

// The script's item types and an item's states.
enum Type : int { kText = 0, kPict = 1, kSnd = 2, kWnd = 3, kMult = 4, kNone = -1 };
enum Phase : int { kWaiting = 0, kFadingIn = 1, kShown = 2, kFadingOut = 3, kOver = 4 };

struct Item {
    int type = kNone;
    int x = 0, y = 0, w = 0, h = 0;
    int start = 0;
    int display = 0;
    int frame = 0;
    std::string text;            // UTF-8
    std::string sound;           // an SND line's file
    SDL_Color colour{0, 0, 0, 255};
    int phase = kWaiting;
    int alpha = 0;               // 0..100, in steps of ten
    uint32_t checked = 0;        // when a sound was last asked whether it plays
};

struct State {
    bool loaded = false;
    bool done = true;
    bool sound = false;
    bool scale_pictures = false;
    int fade = 400;              // ms
    int mode = 1;                // 1 a region each, 2 one region
    int end = -1;                // the WND line's time
    std::vector<HAL::PaletteColor> palette;
    std::vector<uint8_t> blend;  // kLevels x 256 x 256
    std::vector<uint8_t> bak, pic, screen;   // palette indexes, kW x kH
    HAL::DrsArchive slides;
    std::vector<Item> items;
    SDL_Texture* texture = nullptr;
    SDL_Texture* backdrop = nullptr;
    std::vector<uint32_t> argb;
    bool dirty = true;
};

State& S() {
    static State state;
    return state;
}

std::string Upper(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}
std::string Lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

// Where a file of the show is looked for: the installed game's
// campaign/media, then the CD's GAME/CAMPAIGN/MEDIA. Either spelling, for
// case-sensitive disks.
std::string FindIn(const std::vector<std::string>& dirs, const std::string& name) {
    std::vector<std::string> variants{Lower(name), Upper(name), name};
    const size_t dot = name.find_last_of('.');
    if (dot != std::string::npos) {
        const std::string stem = name.substr(0, dot);
        const std::string ext = Lower(name.substr(dot));
        if (ext == ".slp") { variants.push_back(stem + ".SLP"); variants.push_back(stem + ".Slp"); }
        if (ext == ".mm") { variants.push_back(stem + ".MM"); }
    }
    for (const std::string& dir : dirs) {
        for (const std::string& n : variants) {
            std::error_code ignored;
            if (std::filesystem::exists(dir + n, ignored)) return dir + n;
        }
        // Imported files can keep mixed case on a case-sensitive internal
        // filesystem (x3s1_bEG.slp); match the directory entry by its lower
        // case name.
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
            if (ec || !entry.is_regular_file()) continue;
            const std::string found = entry.path().filename().string();
            if (Lower(found) == Lower(name)) return entry.path().string();
        }
    }
    return {};
}
std::string Media(const std::string& name) {
    return FindIn({"../assets/original/Campaign/media_intro/",
                   "../assets/original/Campaign/media/",
                   "../original_game_1999/GAME/CAMPAIGN/MEDIA/"},
                  name);
}
// A script's sound: "campaign\c1s1.mp3" of the game's sound folder.
std::string Narration(const std::string& name) {
    std::string file = name;
    std::replace(file.begin(), file.end(), '\\', '/');
    const size_t slash = file.find_last_of('/');
    if (slash != std::string::npos) file = file.substr(slash + 1);
    std::error_code ec;
    const std::string stem = file.size() > 4 && file.substr(file.size() - 4) == ".mp3"
                                 ? file.substr(0, file.size() - 4) : file;
    const std::string cn[] = {
        "../assets/original/Sound/campaign/" + stem + "_cn.mp3",
        "../assets/original/Campaign/Sound/" + stem + "_cn.mp3",
    };
    std::string chosen;
    if (!Core::Profile::Current().english_voices) {
        for (const std::string& path : cn) {
            if (std::filesystem::exists(path, ec)) { chosen = path; break; }
        }
    }
    if (chosen.empty()) {
        chosen = FindIn({"../assets/original/Sound/campaign/",
                         "../original_game_1999/GAME/SOUND/CAMPAIGN/"}, file);
    }
    g_debug_narration = chosen;
    std::ofstream log("/dev/null", std::ios::app);
    if (log) log << "NARRATION name=" << name << " stem=" << stem
                 << " chosen=" << chosen << "\n";
    return chosen;
}

bool ReadAll(const std::string& path, std::vector<uint8_t>& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

// An SLP on disk as an archive of one, for the archive reader.
bool LoadSlp(const std::string& path, HAL::DrsArchive& out) {
    out = HAL::DrsArchive{};
    if (path.empty() || !ReadAll(path, out.data)) return false;
    out.entries[kSlides] = HAL::DrsEntry{0, static_cast<uint32_t>(out.data.size())};
    return true;
}

// Windows-1252, as the scripts are written, to UTF-8 for the fonts.
bool ValidUtf8(const std::string& text) {
    for (size_t i = 0; i < text.size();) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        int n = 0;
        if (c < 0x80) n = 1;
        else if ((c & 0xE0) == 0xC0) n = 2;
        else if ((c & 0xF0) == 0xE0) n = 3;
        else if ((c & 0xF8) == 0xF0) n = 4;
        else return false;
        if (i + n > text.size()) return false;
        for (int k = 1; k < n; ++k)
            if ((static_cast<unsigned char>(text[i + k]) & 0xC0) != 0x80) return false;
        i += n;
    }
    return true;
}

std::string Utf8(const std::string& text) {
    if (ValidUtf8(text)) return text;
    static const uint16_t kHigh[32] = {
        0x20AC, 0x81,   0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160,
        0x2039, 0x0152, 0x8D,   0x017D, 0x8F,   0x90,   0x2018, 0x2019, 0x201C, 0x201D, 0x2022,
        0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x9D,   0x017E, 0x0178};
    std::string out;
    for (unsigned char c : text) {
        uint32_t u = c >= 0x80 && c < 0xA0 ? kHigh[c - 0x80] : c;
        if (u < 0x80) {
            out += static_cast<char>(u);
        } else if (u < 0x800) {
            out += static_cast<char>(0xC0 | (u >> 6));
            out += static_cast<char>(0x80 | (u & 0x3F));
        } else {
            out += static_cast<char>(0xE0 | (u >> 12));
            out += static_cast<char>(0x80 | ((u >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (u & 0x3F));
        }
    }
    return out;
}

// The palette entry nearest a colour.
uint8_t Nearest(const std::vector<HAL::PaletteColor>& palette, SDL_Color c) {
    int best = 0, best_d = 1 << 30;
    for (size_t i = 0; i < palette.size(); ++i) {
        const int dr = palette[i].r - c.r, dg = palette[i].g - c.g, db = palette[i].b - c.b;
        const int d = dr * dr + dg * dg + db * db;
        if (d < best_d) { best_d = d; best = static_cast<int>(i); }
    }
    return static_cast<uint8_t>(best);
}

// The .sin's art, palette and text colour, from its own lines: a name with
// id -1 is a file beside it (campaign\media\backgrd1 -> backgrd1.slp, .pal),
// a palette with an id the interface archive's.
struct Look {
    std::string background;
    std::string palette_file;
    uint32_t palette_id = 0;
    SDL_Color text{0, 0, 0, 255};
};

std::string BaseName(const std::string& path) {
    const size_t slash = path.find_last_of("\\/");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

bool ReadSin(const std::string& path, Look& look) {
    std::vector<uint8_t> bytes;
    if (path.empty() || !ReadAll(path, bytes)) return false;
    std::istringstream lines(std::string(bytes.begin(), bytes.end()));
    std::string line;
    while (std::getline(lines, line)) {
        std::istringstream in(line);
        std::string key, name;
        in >> key;
        if (key == "background1_files") {
            std::string none;
            in >> name >> none;
            look.background = BaseName(name) + ".slp";
        } else if (key == "palette_file") {
            long id = -1;
            in >> name >> id;
            if (id > 0) look.palette_id = static_cast<uint32_t>(id);
            else look.palette_file = BaseName(name) + ".pal";
        } else if (key == "text_color1") {
            int r = 0, g = 0, b = 0;
            in >> r >> g >> b;
            look.text = SDL_Color{static_cast<uint8_t>(r), static_cast<uint8_t>(g),
                                  static_cast<uint8_t>(b), 255};
        }
    }
    return !look.background.empty();
}

// A .bln: a float, then the twenty tables, deflated.
bool ReadBlend(const std::string& path, std::vector<uint8_t>& out) {
    std::vector<uint8_t> packed;
    if (path.empty() || !ReadAll(path, packed)) return false;
    int size = 0;
    char* raw = stbi_zlib_decode_noheader_malloc(reinterpret_cast<const char*>(packed.data()),
                                                 static_cast<int>(packed.size()), &size);
    if (raw == nullptr) return false;
    const size_t want = static_cast<size_t>(kLevels) * 256 * 256;
    const bool ok = static_cast<size_t>(size) >= 4 + want;
    if (ok) out.assign(raw + 4, raw + 4 + want);
    std::free(raw);
    return ok;
}

// The script: a line's words by their place, the text in quotes.
std::vector<Item> ReadScript(const std::string& path, const Look& look, int fade) {
    std::vector<Item> items;
    std::vector<uint8_t> bytes;
    if (!ReadAll(path, bytes)) return items;
    std::istringstream lines(std::string(bytes.begin(), bytes.end()));
    std::string line;
    while (std::getline(lines, line)) {
        // The words, a quoted run counting as one.
        std::vector<std::string> words;
        for (size_t i = 0; i < line.size();) {
            const unsigned char c = static_cast<unsigned char>(line[i]);
            if (c == ' ' || c == '\t' || c == '\r') { ++i; continue; }
            if (c == '"') {
                const size_t close = line.find('"', i + 1);
                words.push_back(line.substr(i + 1, close == std::string::npos ? std::string::npos
                                                                              : close - i - 1));
                i = close == std::string::npos ? line.size() : close + 1;
                continue;
            }
            size_t end = i;
            while (end < line.size() && line[end] != ' ' && line[end] != '\t' && line[end] != '\r') ++end;
            words.push_back(line.substr(i, end - i));
            i = end;
        }
        if (words.size() < 9 || !std::isdigit(static_cast<unsigned char>(words[0][0]))) continue;
        Item item;
        const std::string& type = words[1];
        item.type = type == "TEXT" ? kText : type == "PICT" ? kPict : type == "SND" ? kSnd
                  : type == "WND" ? kWnd : type == "MULT" ? kMult : kNone;
        if (item.type == kNone) continue;
        auto number = [&](size_t i) { return i < words.size() ? std::atoi(words[i].c_str()) : 0; };
        item.x = number(2);
        item.y = number(3);
        item.w = number(4);
        item.h = number(5);
        item.start = number(6);
        item.display = number(7);
        item.frame = number(8);
        const std::string str = words.size() > 9 ? words[9] : std::string{};
        if (item.type == kText) item.text = Utf8(str);
        if (item.type == kSnd) item.sound = str;
        item.colour = SDL_Color{static_cast<uint8_t>(number(10)), static_cast<uint8_t>(number(11)),
                                static_cast<uint8_t>(number(12)), 255};
        // Kept on the screen, faded out early, and in the screen's own text
        // colour when the script gives black.
        if (item.x + item.w - 1 > kW) item.w = kW - item.x;
        if (item.y + item.h - 1 > kH) item.h = kH - item.y;
        if (fade > 1 && (item.type == kText || item.type == kPict)) item.display -= 100 + fade;
        if (item.colour.r == 0 && item.colour.g == 0 && item.colour.b == 0) item.colour = look.text;
        if (item.type == kText && item.colour.r + item.colour.g + item.colour.b < 180)
            item.colour = SDL_Color{242, 235, 214, 255};
        items.push_back(std::move(item));
    }
    return items;
}

// An SLP frame's opaque pixels into a buffer of indexes, its hotspot on the point.
void Stamp(const HAL::DrsArchive& slp, int frame, int x, int y, std::vector<uint8_t>& into,
           int* w = nullptr, int* h = nullptr, bool scale = false) {
    HAL::SlpFrame f;
    if (!HAL::SlpDecodeFrame(slp, kSlides, static_cast<uint32_t>(frame), f)) return;
    const int target_w = scale && w != nullptr && *w > 0 ? *w : static_cast<int>(f.width);
    const int target_h = scale && h != nullptr && *h > 0 ? *h : static_cast<int>(f.height);
    if (w != nullptr) *w = static_cast<int>(f.width);
    if (h != nullptr) *h = static_cast<int>(f.height);
    const int left = x - f.hotspot_x, top = y - f.hotspot_y;
    for (int row = 0; row < target_h; ++row) {
        const int sy = top + row;
        if (sy < 0 || sy >= kH) continue;
        const uint32_t src_row = static_cast<uint32_t>(
            static_cast<uint64_t>(row) * f.height / static_cast<uint32_t>(target_h));
        for (int col = 0; col < target_w; ++col) {
            const int sx = left + col;
            if (sx < 0 || sx >= kW) continue;
            const uint32_t src_col = static_cast<uint32_t>(
                static_cast<uint64_t>(col) * f.width / static_cast<uint32_t>(target_w));
            const size_t i = static_cast<size_t>(src_row) * f.width + src_col;
            if (f.alpha[i] != 0) into[static_cast<size_t>(sy) * kW + sx] = f.indexes[i];
        }
    }
}

// A text's font, by the script's frame: the game's fonts 15, 16,
// 20, 21 and 23 -- Lucida Blackletter 12 bold, Viner Hand 16, Lucida
// Calligraphy 14, Poor Richard 14, Lucida Bright 12 bold italic.
int FontOf(int frame) {
    static constexpr int kGame[5] = {15, 16, 20, 21, 23};
    return Text::GameFont(frame >= 0 && frame < 5 ? kGame[frame] : 15);
}

// The text drawn into the pictures' buffer: from the rectangle's top left, a
// line the font's height, words wrapped to the rectangle less a pixel,
// clipped to it.
void Write(SDL_Renderer* r, const Item& item, std::vector<uint8_t>& into, uint8_t index) {
    const int font = FontOf(item.frame);
    const int w = std::max(1, item.w - 1), h = std::max(1, item.h - 1);
    std::vector<std::string_view> lines;
    Text::Wrap(font, item.text, w, lines);
    SDL_Texture* target = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w, h);
    if (target == nullptr) return;
    SDL_Texture* previous = SDL_GetRenderTarget(r);
    SDL_Rect viewport;
    SDL_RenderGetViewport(r, &viewport);
    SDL_SetRenderTarget(r, target);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 0);
    SDL_RenderClear(r);
    const int pitch = Text::GdiHeight(font);
    const int drop = Text::GdiAscent(font) - Text::Ascent(font);
    for (size_t i = 0; i < lines.size(); ++i) {
        Text::Draw(r, font, 0, static_cast<int>(i) * pitch + drop, lines[i],
                   SDL_Color{255, 255, 255, 255});
    }
    std::vector<uint32_t> pixels(static_cast<size_t>(w) * h);
    SDL_RenderReadPixels(r, nullptr, SDL_PIXELFORMAT_ARGB8888, pixels.data(), w * 4);
    SDL_SetRenderTarget(r, previous);
    SDL_RenderSetViewport(r, &viewport);
    SDL_DestroyTexture(target);
    for (int py = 0; py < h; ++py) {
        const int sy = item.y + py;
        if (sy < 0 || sy >= kH) continue;
        for (int px = 0; px < w; ++px) {
            const int sx = item.x + px;
            if (sx < 0 || sx >= kW) continue;
            if ((pixels[static_cast<size_t>(py) * w + px] >> 24) >= 0x80) {
                into[static_cast<size_t>(sy) * kW + sx] = index;
            }
        }
    }
}

SDL_Rect Clip(const SDL_Rect& r) {
    const int x0 = std::max(0, r.x), y0 = std::max(0, r.y);
    const int x1 = std::min(kW, r.x + r.w), y1 = std::min(kH, r.y + r.h);
    return SDL_Rect{x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0)};
}

void Copy(const std::vector<uint8_t>& from, std::vector<uint8_t>& to, const SDL_Rect& rect) {
    const SDL_Rect r = Clip(rect);
    for (int y = r.y; y < r.y + r.h; ++y) {
        std::copy_n(from.begin() + static_cast<size_t>(y) * kW + r.x, r.w,
                    to.begin() + static_cast<size_t>(y) * kW + r.x);
    }
}

// The pictures over the art at a strength, through the .bln's table of it:
// a fifth of the strength, the twentieth table at most.
void Blend(State& s, const SDL_Rect& rect, int alpha) {
    const int level = std::min(alpha / 5, kLevels - 1);
    const uint8_t* table = s.blend.data() + static_cast<size_t>(level) * 256 * 256;
    const SDL_Rect r = Clip(rect);
    for (int y = r.y; y < r.y + r.h; ++y) {
        for (int x = r.x; x < r.x + r.w; ++x) {
            const size_t i = static_cast<size_t>(y) * kW + x;
            s.screen[i] = table[s.pic[i] * 256 + s.bak[i]];
        }
    }
}

SDL_Rect RectOf(const Item& item) { return SDL_Rect{item.x, item.y, item.w, item.h}; }

void StartSound(State& s, Item& item, uint32_t now) {
    const std::string path = s.sound ? Narration(item.sound) : std::string{};
    __android_log_print(ANDROID_LOG_INFO, "OpenAokHD", "SLIDE SND name=%s path=%s sound=%d",
                        item.sound.c_str(), path.c_str(), s.sound ? 1 : 0);
    if (!path.empty() && HAL::Audio::PlayNarration(path)) {
        item.phase = kShown;
        item.checked = now;
    } else {
        item.phase = kOver;
    }
}

// The items' times.
void Update(State& s, uint32_t now) {
    const int t = static_cast<int>(now);
    for (Item& item : s.items) {
        if (item.start <= t && item.phase == kWaiting) {
            switch (item.type) {
            case kText:
            case kPict: item.phase = kFadingIn; item.alpha = 0; break;
            case kSnd: StartSound(s, item, now); break;
            default: item.phase = kShown; break;
            }
        }
        // A sound is asked once a second whether it still plays.
        if (item.type == kSnd && item.phase == kShown && now - item.checked >= 1000) {
            if (!HAL::Audio::NarrationPlaying()) item.phase = kOver;
            item.checked = now;
        }
        const int end = item.start + item.display;
        if (end <= t && (item.phase == kFadingIn || item.phase == kShown)) {
            if (item.type == kText || item.type == kPict) {
                item.phase = kFadingOut;
                item.alpha = 100;
            } else if (item.type != kSnd) {
                item.phase = kOver;
            }
        }
        if (item.phase == kFadingIn && item.alpha > 0) {
            item.alpha = (t - item.start) * 10 / s.fade * 10 + 1;
        }
        if (item.phase == kFadingOut && item.alpha < 100) {
            const int since = t - end;
            item.alpha = since >= s.fade ? 0 : 99 - since * 10 / s.fade * 10;
        }
    }
    if (s.end >= 0 && t > s.end) s.done = true;
}

// The screen: what fades out, what is new drawn into the
// pictures' buffer, what fades in.
void Compose(State& s, SDL_Renderer* r) {
    const bool fades = s.fade > 1;
    if (s.mode == 1) {
        for (Item& item : s.items) {
            if (item.phase != kFadingOut) continue;
            if (item.alpha == 100) item.alpha = fades ? 99 : 0;
            if (item.alpha > 0) {
                Blend(s, RectOf(item), item.alpha);
            } else {
                Copy(s.bak, s.screen, RectOf(item));
                Copy(s.bak, s.pic, RectOf(item));
                item.phase = kOver;
            }
            s.dirty = true;
        }
    }
    bool showing = false;
    for (Item& item : s.items) {
        if (item.phase != kFadingIn || item.type != kPict) continue;
        showing = true;
        if (item.alpha != 0) continue;
        if (s.mode == 2) s.pic = s.bak;
        Stamp(s.slides, item.frame, item.x, item.y, s.pic, &item.w, &item.h,
              s.scale_pictures);
        item.alpha = fades ? 1 : 100;
    }
    for (Item& item : s.items) {
        if (item.phase != kFadingIn || item.type != kText) continue;
        showing = true;
        if (item.alpha != 0) continue;
        if (r != nullptr) Write(r, item, s.pic, Nearest(s.palette, item.colour));
        item.alpha = fades ? 1 : 100;
    }
    if (!showing) return;
    if (s.mode == 1) {
        for (Item& item : s.items) {
            if (item.phase != kFadingIn || item.alpha <= 1) continue;
            if (item.alpha < 100) {
                Blend(s, RectOf(item), item.alpha);
            } else {
                Copy(s.pic, s.screen, RectOf(item));
                item.phase = kShown;
            }
            s.dirty = true;
        }
        return;
    }
    // Mode 2: the region of everything fading in, at the last one's strength.
    int x0 = -1, y0 = -1, x1 = -1, y1 = -1, alpha = -1;
    for (Item& item : s.items) {
        if (item.phase != kFadingIn || item.alpha <= 1) continue;
        if (x0 == -1 || item.x < x0) x0 = item.x;
        if (y0 == -1 || item.y < y0) y0 = item.y;
        if (x1 == -1 || item.x + item.w - 1 > x1) x1 = item.x + item.w - 1;
        if (y1 == -1 || item.y + item.h - 1 > y1) y1 = item.y + item.h - 1;
        if (item.alpha >= 100) item.phase = kShown;
        alpha = item.alpha;
    }
    if (alpha < 0) return;
    const SDL_Rect region = {x0, y0, x1 - x0 + 1, y1 - y0 + 1};
    if (alpha >= 100) Copy(s.pic, s.screen, region);
    else Blend(s, region, alpha);
    s.dirty = true;
}

std::string g_last_error;

bool LoadShow(State& s, const Show& show) {
    g_last_error.clear();
    const bool custom = show.campaign == 0;
    Look look;
    std::string sin = custom ? show.name + ".sin"
                             : "backgrd" + std::to_string(show.campaign) + ".sin";
    // HD ships backgrd1..4 and 8, but not the Conquerors' 5..7. Their x1s*.mm
    // shows still exist; use the Conquerors' own 4 layout rather than fail.
    if (!custom && ((show.campaign >= 5 && show.campaign <= 7) || show.campaign == 9))
        sin = "backgrd4.sin";
    if (!ReadSin(Media(sin), look)) { g_last_error = "sin " + sin; return false; }
    // The palette: the .sin's own file, or the interface archive's.
    std::string background = look.background;
    std::string palette_file = look.palette_file;
    // The HD backgrdN.slp files are not 8-bit palette art; the original
    // 800x600 backgrd.slp is, and makes the show visible.
    if (!custom) { background = "backgrd.slp"; palette_file = "backgrd1.pal"; }
    if (look.palette_id != 0) {
        s.palette = HAL::GraphicCache::Get().InterfacePalette(look.palette_id);
    } else if (!HAL::LoadJascPalette(Media(palette_file), s.palette)) {
        g_last_error = "pal " + palette_file; return false;
    }
    if (s.palette.size() < 256) s.palette.resize(256);
    HAL::DrsArchive art;
    if (!LoadSlp(Media(background), art)) { g_last_error = "bg " + background; return false; }
    s.bak.assign(static_cast<size_t>(kW) * kH, 0);
    Stamp(art, 0, 0, 0, s.bak);
    std::string blend_file;
    if (custom) blend_file = show.name + ".bln";
    else if ((show.campaign >= 5 && show.campaign <= 7) || show.campaign == 9)
        blend_file = "cam4.bln";
    else blend_file = "cam" + std::to_string(show.campaign) + ".bln";
    if (!ReadBlend(Media(blend_file), s.blend)) { g_last_error = "bln " + blend_file; return false; }
    if (!LoadSlp(Media(show.name + ".slp"), s.slides)) { g_last_error = "slp " + show.name + ".slp"; return false; }
    s.fade = custom ? 500 : 400;
    s.mode = custom ? 2 : 1;
    s.items = ReadScript(Media(show.name + ".mm"), look, s.fade);
    if (s.items.empty()) { g_last_error = "mm " + show.name + ".mm"; return false; }
    s.end = -1;
    for (const Item& item : s.items) {
        if (item.type == kWnd) s.end = item.display;
    }
    s.pic = s.bak;
    s.screen = s.bak;
    return true;
}

SDL_Renderer* g_renderer = nullptr;

} // namespace

Show OfScenario(int campaign, int scenario, bool beginning) {
    char name[32];
    if (campaign >= 9 && campaign <= 12)
        std::snprintf(name, sizeof(name), beginning ? "x%ds%d_beg" : "x%ds%d_end",
                      campaign - 8, scenario);
    else if (campaign >= 5 && campaign <= 8)
        std::snprintf(name, sizeof(name), beginning ? "x%ds%d_beg" : "x%ds%d_end",
                      campaign - 4, scenario);
    else
        std::snprintf(name, sizeof(name), beginning ? "c%ds%d_beg" : "c%ds%d_end",
                      campaign, scenario);
    return Show{name, campaign};
}

Show Custom(const std::string& name) { return Show{name, 0}; }
Show Named(const std::string& name, int campaign) { return Show{name, campaign}; }
const std::string& LastError() { return g_last_error; }
const std::string& DebugNarration() { return g_debug_narration; }

bool Start(const Show& show, bool sound, SDL_Renderer* r) {
    Stop();
    g_renderer = r;
    State& s = S();
    SDL_Texture* texture = s.texture;
    s = State{};
    s.texture = texture;
    s.sound = sound;
    s.scale_pictures = show.name == "intro";
    s.loaded = LoadShow(s, show);
    __android_log_print(ANDROID_LOG_INFO, "OpenAokHD", "SLIDES start name=%s ok=%d error=%s",
                        show.name.c_str(), s.loaded ? 1 : 0, g_last_error.c_str());
    {
        std::ofstream log("/dev/null", std::ios::app);
        if (log) log << "SLIDES start name=" << show.name << " ok=" << s.loaded
                     << " error=" << g_last_error << "\n";
    }
    s.done = !s.loaded;
    s.dirty = true;
    {
        int w = 0, h = 0, channels = 0;
        std::string backdrop_path = "../assets/extracted_data/campaign_menu/background.png";
        if (show.campaign >= 5 && show.campaign <= 9 && show.campaign != 8) {
            const int x = show.campaign == 9 ? 4 : show.campaign - 4;
            backdrop_path = "../assets/extracted_data/campaign_menu/xcam/xcam" +
                            std::to_string(x) + "_map.png";
        }
        stbi_uc* pixels = stbi_load(backdrop_path.c_str(), &w, &h, &channels, 4);
        if (pixels != nullptr) {
            SDL_Surface* surface = SDL_CreateRGBSurfaceFrom(pixels, w, h, 32, w * 4,
                                                            0x000000FF, 0x0000FF00, 0x00FF0000,
                                                            0xFF000000);
            if (surface != nullptr) {
                s.backdrop = SDL_CreateTextureFromSurface(r, surface);
                SDL_FreeSurface(surface);
            }
            stbi_image_free(pixels);
        }
    }
    return s.loaded;
}

void Advance(uint32_t ms) {
    State& s = S();
    if (!s.loaded || s.done) return;
    Update(s, ms);
    Compose(s, g_renderer);
    if (s.sound) HAL::Audio::PumpNarration();
}

void Skip() { S().done = true; }

bool Done() { return S().done; }

void Draw(SDL_Renderer* r) {
    State& s = S();
    if (!s.loaded) return;
    if (s.texture == nullptr) {
        s.texture = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, kW, kH);
        s.dirty = true;
    }
    if (s.texture == nullptr) return;
    if (s.dirty) {
        s.argb.resize(static_cast<size_t>(kW) * kH);
        for (size_t i = 0; i < s.argb.size(); ++i) {
            const uint8_t index = s.screen[i];
            const HAL::PaletteColor& c = s.palette[index];
            const uint32_t a = s.screen[i] == s.bak[i] ? 0u : 0xFF000000u;
            s.argb[i] = a | (uint32_t(c.r) << 16) | (uint32_t(c.g) << 8) | c.b;
        }
        SDL_UpdateTexture(s.texture, nullptr, s.argb.data(), kW * 4);
        s.dirty = false;
    }
    int out_w = kW, out_h = kH;
    SDL_GetRendererOutputSize(r, &out_w, &out_h);
    const float scale = std::min(static_cast<float>(out_w) / kW,
                                 static_cast<float>(out_h) / kH);
    const int w = static_cast<int>(kW * scale);
    const int h = static_cast<int>(kH * scale);
    if (s.backdrop != nullptr) {
        int bw = 0, bh = 0;
        SDL_QueryTexture(s.backdrop, nullptr, nullptr, &bw, &bh);
        const float cover = std::max(static_cast<float>(out_w) / std::max(1, bw),
                                     static_cast<float>(out_h) / std::max(1, bh));
        const int cw = static_cast<int>(bw * cover), ch = static_cast<int>(bh * cover);
        const SDL_Rect back = {(out_w - cw) / 2, (out_h - ch) / 2, cw, ch};
        SDL_RenderCopy(r, s.backdrop, nullptr, &back);
    }
    SDL_SetTextureBlendMode(s.texture, SDL_BLENDMODE_BLEND);
    const SDL_Rect dst = {(out_w - w) / 2, (out_h - h) / 2, w, h};
    SDL_RenderCopy(r, s.texture, nullptr, &dst);
}

namespace {
bool g_intro_armed = true;
}

void ArmIntro() { g_intro_armed = true; }

bool TakeIntro() {
    const bool armed = g_intro_armed;
    g_intro_armed = false;
    return armed;
}

void Stop() {
    State& s = S();
    if (s.backdrop != nullptr) SDL_DestroyTexture(s.backdrop);
    s.backdrop = nullptr;
    if (s.sound) HAL::Audio::StopNarration();
    s.sound = false;
    s.loaded = false;
    s.done = true;
}

} // namespace Screens::Slides
