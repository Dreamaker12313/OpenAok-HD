#include "rendering/CommandSheet.h"

#include <algorithm>
#include <cmath>

#include "hal/stb/stb_image.h"

namespace Rendering {

namespace {

CommandSlot Slot(int icon, CommandAction action) {
    return CommandSlot{icon, action, true, false};
}

} // namespace

std::array<CommandSlot, kCommandSlotCount> SlotsForContext(CommandContext context) {
    std::array<CommandSlot, kCommandSlotCount> out{};
    switch (context) {
    case CommandContext::SelectedVillager:
        out[0] = Slot(kSheetBuild, CommandAction::Build);
        out[1] = Slot(kSheetDelete, CommandAction::Delete);
        out[2] = Slot(kSheetStop, CommandAction::Stop);
        out[3] = Slot(kSheetFarm, CommandAction::Farm);
        break;
    case CommandContext::SelectedBarracks:
        out[0] = Slot(kSheetInfantry, CommandAction::TrainInfantry);
        out[1] = Slot(kSheetArcher, CommandAction::TrainArcher);
        out[2] = Slot(kSheetStop, CommandAction::Stop);
        out[3] = Slot(kSheetRally, CommandAction::RallyPoint);
        break;
    case CommandContext::SelectedArcheryRange:
        out[0] = Slot(kSheetArcher, CommandAction::TrainArcher);
        out[1] = Slot(kSheetStop, CommandAction::Stop);
        out[2] = Slot(kSheetRally, CommandAction::RallyPoint);
        break;
    case CommandContext::SelectedStable:
        out[0] = Slot(kSheetCavalry, CommandAction::TrainCavalry);
        out[1] = Slot(kSheetStop, CommandAction::Stop);
        out[2] = Slot(kSheetRally, CommandAction::RallyPoint);
        break;
    case CommandContext::SelectedSiegeWorkshop:
        out[0] = Slot(kSheetSiege, CommandAction::TrainSiege);
        out[1] = Slot(kSheetStop, CommandAction::Stop);
        out[2] = Slot(kSheetRally, CommandAction::RallyPoint);
        break;
    case CommandContext::SelectedUnit:
        out[0] = Slot(kSheetStop, CommandAction::Stop);
        out[1] = Slot(kSheetStance, CommandAction::Stance);
        out[2] = Slot(kSheetFormation, CommandAction::Formation);
        out[3] = Slot(kSheetDelete, CommandAction::Delete);
        break;
    case CommandContext::BuildingWithQueue:
        out[0] = Slot(kSheetStop, CommandAction::Stop);
        out[1] = Slot(kSheetRally, CommandAction::RallyPoint);
        out[2] = Slot(kSheetDelete, CommandAction::Delete);
        break;
    case CommandContext::None:
    default:
        break;
    }
    return out;
}

SDL_Texture* LoadCommandSheet(SDL_Renderer* renderer, const std::string& path) {
    if (renderer == nullptr) return nullptr;
    int w = 0, h = 0, channels = 0;
    unsigned char* pixels = stbi_load(path.c_str(), &w, &h, &channels, 4);
    if (pixels == nullptr) return nullptr;
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormatFrom(
        pixels, w, h, 32, w * 4, SDL_PIXELFORMAT_ABGR8888);
    SDL_Texture* texture = surface != nullptr ? SDL_CreateTextureFromSurface(renderer, surface) : nullptr;
    if (surface != nullptr) SDL_FreeSurface(surface);
    stbi_image_free(pixels);
    return texture;
}

void DrawCommandSlots(SDL_Renderer* renderer, SDL_Texture* sheet,
                      const CommandSheetGeometry& geometry, int origin_x, int origin_y,
                      int gap, const std::array<CommandSlot, kCommandSlotCount>& slots) {
    if (renderer == nullptr || sheet == nullptr) return;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    for (int i = 0; i < kCommandSlotCount; ++i) {
        const CommandSlot& slot = slots[static_cast<size_t>(i)];
        const int col = i % geometry.columns;
        const int row = i / geometry.columns;
        const SDL_Rect dst{origin_x + col * (geometry.cell + gap),
                           origin_y + row * (geometry.cell + gap),
                           geometry.cell, geometry.cell};
        if (slot.icon_index >= 0) {
            const int sx = (slot.icon_index % geometry.columns) * geometry.stride_x;
            const int sy = (slot.icon_index / geometry.columns) * geometry.stride_y;
            const int source = geometry.source_size > 0 ? geometry.source_size : geometry.icon_size;
            const int dest = std::min(geometry.cell, source);
            const SDL_Rect src{sx, sy, source, source};
            const int inset = (geometry.cell - dest) / 2;
            const SDL_Rect at{dst.x + inset, dst.y + inset, dest, dest};
            SDL_RenderCopy(renderer, sheet, &src, &at);
        }
        if (!slot.enabled) {
            SDL_SetRenderDrawColor(renderer, 0, 0, 0, 128);
            SDL_RenderFillRect(renderer, &dst);
        }
        if (slot.selected) {
            SDL_SetRenderDrawColor(renderer, 220, 180, 96, 255);
            SDL_RenderDrawRect(renderer, &dst);
            SDL_Rect inner{dst.x + 1, dst.y + 1, dst.w - 2, dst.h - 2};
            SDL_RenderDrawRect(renderer, &inner);
        }
    }
}

int HitTestCommandSlots(const CommandSheetGeometry& geometry, int origin_x, int origin_y,
                        int gap, int x, int y) {
    for (int i = 0; i < kCommandSlotCount; ++i) {
        const int col = i % geometry.columns;
        const int row = i / geometry.columns;
        const int left = origin_x + col * (geometry.cell + gap);
        const int top = origin_y + row * (geometry.cell + gap);
        if (x >= left && x < left + geometry.cell && y >= top && y < top + geometry.cell) {
            return i;
        }
    }
    return -1;
}

} // namespace Rendering
