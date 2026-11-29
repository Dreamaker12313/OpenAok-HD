#include "rendering/CommandPanelManager.h"

#include <algorithm>

namespace Rendering {

namespace {

ActionSlot Slot(int icon, ActionId action, bool enabled = true) {
    ActionSlot s;
    s.icon_index = icon;
    s.action = action;
    s.enabled = enabled;
    return s;
}

void Fill(std::array<ActionSlot, CommandPanelManager::kSlotCount>& slots, int index,
          int icon, ActionId action, bool enabled = true) {
    if (index >= 0 && index < CommandPanelManager::kSlotCount)
        slots[static_cast<size_t>(index)] = Slot(icon, action, enabled);
}

TooltipInfo Tip(const char* name, const char* cost, const char* description) {
    TooltipInfo t;
    t.name = name ? name : "";
    t.cost = cost ? cost : "";
    t.description = description ? description : "";
    t.valid = true;
    return t;
}

} // namespace

void CommandPanelManager::Update(const Selection& selection) {
    slots_.fill(ActionSlot{});
    switch (selection.kind) {
    case SelectedKind::Villager:
        Fill(slots_, 0, 0, ActionId::Build);
        Fill(slots_, 1, 1, ActionId::Delete);
        Fill(slots_, 2, 2, ActionId::Stop);
        Fill(slots_, 3, 3, ActionId::Farm);
        Fill(slots_, 4, 11, ActionId::Repair);
        Fill(slots_, 5, 5, ActionId::TrainMilitia);
        Fill(slots_, 6, 10, ActionId::Research);
        break;
    case SelectedKind::Barracks:
        Fill(slots_, 0, 5, ActionId::TrainMilitia);
        Fill(slots_, 1, 5, ActionId::TrainSpearman);
        Fill(slots_, 2, 6, ActionId::TrainArcher);
        Fill(slots_, 3, 2, ActionId::Stop);
        Fill(slots_, 4, 3, ActionId::RallyPoint, selection.can_rally);
        Fill(slots_, 5, 1, ActionId::Delete);
        break;
    case SelectedKind::ArcheryRange:
        Fill(slots_, 0, 6, ActionId::TrainArcher);
        Fill(slots_, 1, 2, ActionId::Stop);
        Fill(slots_, 2, 3, ActionId::RallyPoint, selection.can_rally);
        Fill(slots_, 3, 1, ActionId::Delete);
        break;
    case SelectedKind::Stable:
        Fill(slots_, 0, 7, ActionId::TrainCavalry);
        Fill(slots_, 1, 2, ActionId::Stop);
        Fill(slots_, 2, 3, ActionId::RallyPoint, selection.can_rally);
        Fill(slots_, 3, 1, ActionId::Delete);
        break;
    case SelectedKind::SiegeWorkshop:
        Fill(slots_, 0, 8, ActionId::TrainSiege);
        Fill(slots_, 1, 2, ActionId::Stop);
        Fill(slots_, 2, 3, ActionId::RallyPoint, selection.can_rally);
        Fill(slots_, 3, 1, ActionId::Delete);
        break;
    case SelectedKind::TownCenter:
        Fill(slots_, 0, 11, ActionId::TrainMilitia);
        Fill(slots_, 1, 10, ActionId::Research);
        Fill(slots_, 2, 3, ActionId::RallyPoint, selection.can_rally);
        Fill(slots_, 3, 2, ActionId::Stop);
        break;
    case SelectedKind::MilitaryUnit:
        Fill(slots_, 0, 2, ActionId::Stop);
        Fill(slots_, 1, 12, ActionId::Stance);
        Fill(slots_, 2, 13, ActionId::Formation);
        Fill(slots_, 3, 1, ActionId::Delete);
        break;
    case SelectedKind::BuildingWithQueue:
        Fill(slots_, 0, 2, ActionId::Cancel);
        Fill(slots_, 1, 3, ActionId::RallyPoint, selection.can_rally);
        Fill(slots_, 2, 1, ActionId::Delete);
        break;
    case SelectedKind::None:
    default:
        break;
    }
    for (ActionSlot& slot : slots_) {
        if (slot.action == ActionId::Cancel && selection.queue_busy) {
            slot.action = ActionId::Cancel;
            slot.enabled = true;
        }
    }
}

void CommandPanelManager::DrawSlot(SDL_Renderer* renderer, SDL_Texture* icon_atlas,
                                   const SDL_Rect& cell, const ActionSlot& slot) const {
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    const Uint8 base_alpha = slot.icon_index >= 0 ? 255 : 204;
    SDL_SetRenderDrawColor(renderer, 5, 8, 11, base_alpha);
    SDL_RenderFillRect(renderer, &cell);
    SDL_Rect inner{cell.x + 2, cell.y + 2, cell.w - 4, cell.h - 4};
    SDL_SetRenderDrawColor(renderer, 12, 18, 24, base_alpha);
    SDL_RenderFillRect(renderer, &inner);
    SDL_SetRenderDrawColor(renderer, 198, 164, 95, 195);
    SDL_RenderDrawRect(renderer, &cell);
    SDL_Rect gold{cell.x + 3, cell.y + 3, cell.w - 6, cell.h - 6};
    SDL_SetRenderDrawColor(renderer, 54, 44, 28, 255);
    SDL_RenderDrawRect(renderer, &gold);
    SDL_SetRenderDrawColor(renderer, 255, 238, 190, 22);
    SDL_RenderDrawLine(renderer, inner.x + 1, inner.y + 1,
                       inner.x + inner.w - 2, inner.y + 1);
    if (icon_atlas != nullptr && slot.icon_index >= 0) {
        const int sx = (slot.icon_index % geometry_.columns) * geometry_.source_stride_x;
        const int sy = (slot.icon_index / geometry_.columns) * geometry_.source_stride_y;
        const SDL_Rect src{sx, sy, geometry_.source_size, geometry_.source_size};
        SDL_Rect icon_cell{inner.x + 4, inner.y + 4, inner.w - 8, inner.h - 8};
        SDL_RenderCopy(renderer, icon_atlas, &src, &icon_cell);
    }
    if (!slot.enabled) {
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 128);
        SDL_RenderFillRect(renderer, &cell);
    }
    if (slot.selected) {
        SDL_SetRenderDrawColor(renderer, 236, 198, 104, 255);
        SDL_RenderDrawRect(renderer, &cell);
        SDL_Rect glow{cell.x - 1, cell.y - 1, cell.w + 2, cell.h + 2};
        SDL_RenderDrawRect(renderer, &glow);
    }
}

void CommandPanelManager::Draw(SDL_Renderer* renderer, SDL_Texture* icon_atlas,
                               int origin_x, int origin_y) const {
    if (renderer == nullptr) return;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    for (int i = 0; i < kSlotCount; ++i) {
        const int col = i % geometry_.columns;
        const int row = i / geometry_.columns;
        const SDL_Rect cell{origin_x + col * (geometry_.cell + geometry_.gap),
                            origin_y + row * (geometry_.cell + geometry_.gap),
                            geometry_.cell, geometry_.cell};
        // Dark glass, matching the rest of the B HUD.
        SDL_SetRenderDrawColor(renderer, 5, 8, 11, 255);
        SDL_RenderFillRect(renderer, &cell);
        SDL_Rect inner{cell.x + 2, cell.y + 2, cell.w - 4, cell.h - 4};
        SDL_SetRenderDrawColor(renderer, 12, 18, 24, 255);
        SDL_RenderFillRect(renderer, &inner);
        SDL_SetRenderDrawColor(renderer, 198, 164, 95, 195);
        SDL_RenderDrawRect(renderer, &cell);
        SDL_Rect gold{cell.x + 3, cell.y + 3, cell.w - 6, cell.h - 6};
        SDL_SetRenderDrawColor(renderer, 54, 44, 28, 255);
        SDL_RenderDrawRect(renderer, &gold);
        SDL_SetRenderDrawColor(renderer, 255, 238, 190, 22);
        SDL_RenderDrawLine(renderer, inner.x + 1, inner.y + 1,
                           inner.x + inner.w - 2, inner.y + 1);

        const ActionSlot& slot = slots_[static_cast<size_t>(i)];
        if (icon_atlas != nullptr && slot.icon_index >= 0) {
            const int sx = (slot.icon_index % geometry_.columns) * geometry_.source_stride_x;
            const int sy = (slot.icon_index / geometry_.columns) * geometry_.source_stride_y;
            const SDL_Rect src{sx, sy, geometry_.source_size, geometry_.source_size};
            SDL_Rect icon_cell{inner.x + 4, inner.y + 4, inner.w - 8, inner.h - 8};
        SDL_RenderCopy(renderer, icon_atlas, &src, &icon_cell);
        }
        if (!slot.enabled) {
            SDL_SetRenderDrawColor(renderer, 0, 0, 0, 128);
            SDL_RenderFillRect(renderer, &cell);
        }
        if (slot.selected) {
            SDL_SetRenderDrawColor(renderer, 236, 198, 104, 255);
            SDL_RenderDrawRect(renderer, &cell);
            SDL_Rect glow{cell.x - 1, cell.y - 1, cell.w + 2, cell.h + 2};
            SDL_RenderDrawRect(renderer, &glow);
        }
    }
}

int CommandPanelManager::HitTest(int origin_x, int origin_y, int x, int y) const {
    for (int i = 0; i < kSlotCount; ++i) {
        const int col = i % geometry_.columns;
        const int row = i / geometry_.columns;
        const int left = origin_x + col * (geometry_.cell + geometry_.gap);
        const int top = origin_y + row * (geometry_.cell + geometry_.gap);
        if (x >= left && x < left + geometry_.cell && y >= top && y < top + geometry_.cell)
            return i;
    }
    return -1;
}

ActionId CommandPanelManager::ActionAt(int origin_x, int origin_y, int x, int y) const {
    const int index = HitTest(origin_x, origin_y, x, y);
    return index >= 0 ? slots_[static_cast<size_t>(index)].action : ActionId::None;
}

TooltipInfo CommandPanelManager::Tooltip(ActionId action) const {
    switch (action) {
    case ActionId::Build: return Tip("建造", "", "打开建造菜单。");
    case ActionId::Repair: return Tip("修理", "", "修理受损建筑。");
    case ActionId::Cancel: return Tip("取消", "", "取消当前生产/建造队列。");
    case ActionId::Delete: return Tip("删除", "", "销毁选中的单位或建筑。");
    case ActionId::Stop: return Tip("停止", "", "停止当前动作。");
    case ActionId::Move: return Tip("移动", "", "移动到指定位置。");
    case ActionId::Attack: return Tip("攻击", "", "攻击目标。");
    case ActionId::Patrol: return Tip("巡逻", "", "在两点之间巡逻。");
    case ActionId::RallyPoint: return Tip("集结点", "", "设置建筑产出单位的集结点。");
    case ActionId::Garrison: return Tip("驻扎", "", "进驻建筑或冲车。");
    case ActionId::TrainMilitia: return Tip("训练步兵", "食物 60 / 黄金 20", "训练步兵单位。");
    case ActionId::TrainSpearman: return Tip("训练长矛兵", "食物 35 / 木材 25", "训练反骑兵步兵。");
    case ActionId::TrainArcher: return Tip("训练弓箭手", "木材 25 / 黄金 45", "训练远程单位。");
    case ActionId::TrainCavalry: return Tip("训练骑兵", "食物 60 / 黄金 75", "训练骑兵单位。");
    case ActionId::TrainSiege: return Tip("训练攻城武器", "木材 160 / 黄金 75", "训练攻城单位。");
    case ActionId::TrainMonk: return Tip("训练僧侣", "黄金 100", "训练僧侣。");
    case ActionId::Research: return Tip("研究科技", "", "在建筑中研究科技。");
    case ActionId::Farm: return Tip("农田", "木材 60", "建造农田。");
    case ActionId::Stance: return Tip("姿态", "", "切换攻击姿态。");
    case ActionId::Formation: return Tip("队形", "", "切换编队队形。");
    case ActionId::CivilisationSpecial: return Tip("文明特色", "", "文明特色能力。");
    case ActionId::None:
    default: return {};
    }
}

bool CommandPanelManager::LongPressElapsed(uint32_t press_started, uint32_t now,
                                           uint32_t hold_ms) const {
    return now >= press_started && now - press_started >= hold_ms;
}

} // namespace Rendering
