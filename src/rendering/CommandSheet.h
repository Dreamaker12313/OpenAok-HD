#pragma once

#include <SDL2/SDL.h>
#include <array>
#include <cstdint>
#include <string>

// A 5x3 command-sheet atlas used as an icon library. It does not replace the
// context-sensitive command panel: the HUD asks for a context, gets the slots
// that context enables, and maps a touch to an action.
namespace Rendering {

enum class CommandContext {
    None,
    SelectedVillager,
    SelectedBarracks,
    SelectedArcheryRange,
    SelectedStable,
    SelectedSiegeWorkshop,
    SelectedUnit,
    BuildingWithQueue,
};

enum class CommandAction : int {
    None = 0,
    Build,
    Delete,
    Stop,
    RallyPoint,
    Garrison,
    TrainInfantry,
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

struct CommandSlot {
    // Index into the 5x3 sheet: 0..14, column + row * 5.
    int icon_index = -1;
    CommandAction action = CommandAction::None;
    bool enabled = false;
    bool selected = false;
};

struct CommandSheetGeometry {
    int columns = 5;
    int rows = 3;
    int cell = 64;       // destination cell, square
    int stride_x = 64;   // atlas frame pitch
    int stride_y = 64;
    int icon_size = 64;  // source icon size inside each atlas cell
    int source_size = 64; // pixels copied from the atlas frame
};

// The fixed indices in the atlas.
enum CommandIcon : int {
    // The atlas is the four interfac.drs icon sheets laid out in order:
    // command 0..68, buildings 69..120, research 121..238, units 239..372.
    kCommandIconBase = 0,
    kBuildingIconBase = 69,
    kResearchIconBase = 121,
    kUnitIconBase = 239,
    kSheetBuild = 31,
    kSheetDelete = 59,
    kSheetStop = 3,
    kSheetRally = 64,
    kSheetGarrison = 2,
    kSheetInfantry = kUnitIconBase + 104,
    kSheetArcher = kUnitIconBase + 17,
    kSheetCavalry = kUnitIconBase + 1,
    kSheetSiege = kUnitIconBase + 101,
    kSheetMonk = kUnitIconBase + 33,
    kSheetResearch = kResearchIconBase + 57,
    kSheetFarm = kBuildingIconBase + 35,
    kSheetRepair = 33,
    kSheetStance = 43,
    kSheetFormation = 43,
    kSheetSpecial = 58,
    kSheetScale = 0,
    kSheetGate = 47,
    kSheetBell = 49,
    kSheetMove = 6,
    kSheetHand = 3,
    kSheetBuildEconomic = 30,
    kSheetBuildMilitary = 31,
    kSheetAge = kResearchIconBase + 57,
    kSheetBlacksmith = kBuildingIconBase + 4,
    kSheetUniversity = kBuildingIconBase + 33,
    kSheetUngarrison = 14,
    kSheetHeal = 15,
    kSheetEye = 58,
    kSheetGateClosed = 48,
    kSheetBellRung = 61,
    kCommandSlotCount = 15,
};

std::array<CommandSlot, kCommandSlotCount> SlotsForContext(CommandContext context);

// Atlas loading. The texture is owned by the caller.
SDL_Texture* LoadCommandSheet(SDL_Renderer* renderer, const std::string& path);

// Draws a context's slots at `origin`, `gap` pixels between cells. Disabled
// slots are dimmed by 50%; selected slots get a gold border.
void DrawCommandSlots(SDL_Renderer* renderer, SDL_Texture* sheet,
                      const CommandSheetGeometry& geometry, int origin_x, int origin_y,
                      int gap, const std::array<CommandSlot, kCommandSlotCount>& slots);

// Which slot a touch at (x, y) hit, or -1.
int HitTestCommandSlots(const CommandSheetGeometry& geometry, int origin_x, int origin_y,
                        int gap, int x, int y);

} // namespace Rendering
