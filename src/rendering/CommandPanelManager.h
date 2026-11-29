#pragma once

#include <SDL2/SDL.h>
#include <array>
#include <cstdint>
#include <string>

namespace Rendering {

enum class ActionId : int {
    None = 0,
    Build,
    Repair,
    Cancel,
    Delete,
    Stop,
    Move,
    Attack,
    Patrol,
    RallyPoint,
    Garrison,
    TrainMilitia,
    TrainSpearman,
    TrainArcher,
    TrainCavalry,
    TrainSiege,
    TrainMonk,
    Research,
    Farm,
    Stance,
    Formation,
    CivilisationSpecial,
};

enum class SelectedKind {
    None,
    Villager,
    Barracks,
    ArcheryRange,
    Stable,
    SiegeWorkshop,
    TownCenter,
    MilitaryUnit,
    BuildingWithQueue,
};

struct Selection {
    SelectedKind kind = SelectedKind::None;
    bool queue_busy = false;
    bool can_rally = false;
};

struct ActionSlot {
    int icon_index = -1;   // 0..14 in the 5x3 atlas
    ActionId action = ActionId::None;
    bool enabled = false;
    bool selected = false;
};

struct TooltipInfo {
    std::string name;
    std::string cost;
    std::string description;
    bool valid = false;
};

struct PanelGeometry {
    int columns = 5;
    int rows = 3;
    int cell = 64;
    int gap = 2;
    int source_stride_x = 64;
    int source_stride_y = 64;
    int source_size = 64;
};

class CommandPanelManager {
public:
    static constexpr int kSlotCount = 15;

    void SetGeometry(const PanelGeometry& geometry) { geometry_ = geometry; }
    const PanelGeometry& Geometry() const { return geometry_; }

    void Update(const Selection& selection);
    const std::array<ActionSlot, kSlotCount>& Slots() const { return slots_; }

    // Draws the uniform parchment/wood base for every cell first, then the
    // transparent icon atlas; disabled slots get a 50% black overlay and a
    // selected slot gets a gold double border.
    void Draw(SDL_Renderer* renderer, SDL_Texture* icon_atlas, int origin_x, int origin_y) const;
    void DrawSlot(SDL_Renderer* renderer, SDL_Texture* icon_atlas, const SDL_Rect& cell,
                  const ActionSlot& slot) const;

    int HitTest(int origin_x, int origin_y, int x, int y) const;
    ActionId ActionAt(int origin_x, int origin_y, int x, int y) const;

    // Hover/long-press tooltip. `press_started` is SDL ticks of the press.
    TooltipInfo Tooltip(ActionId action) const;
    bool LongPressElapsed(uint32_t press_started, uint32_t now, uint32_t hold_ms = 450) const;

private:
    PanelGeometry geometry_{};
    std::array<ActionSlot, kSlotCount> slots_{};
};

} // namespace Rendering
