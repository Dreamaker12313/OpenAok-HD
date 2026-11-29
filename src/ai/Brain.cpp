#include "ai/Brain.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <cctype>
#include <charconv>
#include <iostream>

#include "ai/Census.h"
#include "ai/Executor.h"
#include "ai/Facts.h"
#include "ai/Interpreter.h"
#include "ecs/Chat.h"
#include "ecs/Orders.h"
#include "ecs/Techs.h"
#include "ecs/Triggers.h"
#include "hal/GraphicCache.h"
#include "scenario/Scenario.h"

namespace AI {

namespace {

bool ReadLooseAi(const std::string& name, std::string& text);

// How often a brain runs a rules pass and its executor, and the stagger
// between seats so they do not all think on the same tick.
constexpr int32_t kThinkMs = 1000;
// The name a scenario's own script is compiled under.
constexpr const char* kScenarioScript = "scenario";
constexpr const char* kMissingCampaignFile = "File open failed: scenario ";
constexpr int32_t kStaggerMs = 125;

// The AI files ("data\load\<name>.per") by gamedata.drs id, from 60001:
// 60026 is "randomgame", the computer player of a random map game, 60027 the
// constants it loads first, 60001 the rules it loads last.
constexpr const char* kFiles[] = {
    "ai petersen rules",       "petersen deathmatch",      "petersen upgrades",
    "petersen fishboat",       "petersen dip liar",        "petersen warboat",
    "petersen supplement",     "petersen difficulty loads", "petersen full tech",
    "petersen map loads",      "petersen civ loads",       "petersen tower",
    "petersen diplomacy",      "petersen castle",          "petersen resign",
    "petersen wonder",         "petersen market",          "petersen dip boomer",
    "petersen gather",         "petersen dip feeder",      "petersen groups",
    "petersen dip insult",     "petersen dip bully",       "petersen warboat island",
    "petersen rush",           "randomgame",               "petersen constants",
};
constexpr uint32_t kFirstFile = 60001;

// The largest population limit the game's scripts are written for: they
// define pop-cap, unit-max and their shares of the population for each limit
// from 25 to 200. At a larger limit they load as at this one, those constants
// scaled from it to the limit.
constexpr int kScriptPopulationMost = 200;
const char* const kPopulationConstants[] = {
    "pop-cap",          "unit-max",            "deathmatch-unit-max", "five-percent-pop",
    "ten-percent-pop",  "fifteen-percent-pop", "twenty-percent-pop",  "thirty-percent-pop",
};

// The scaling of the population constants for `setup`'s limit.
void ScalePopulation(const Core::GameSetup& setup, Script::Environment& env) {
    if (setup.population_limit <= kScriptPopulationMost) return;
    env.scaled.assign(std::begin(kPopulationConstants), std::end(kPopulationConstants));
    env.scale_by = setup.population_limit;
    env.scale_over = kScriptPopulationMost;
}

std::string Lower(const std::string& s) {
    std::string out = s;
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string Plain(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (std::isalpha(static_cast<unsigned char>(c))) out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

void Think(entt::registry& registry, Physics::Grid& grid, Brains& table, Brain& brain) {
    Census census = Take(registry, brain.player);
    // A player with nothing left thinks no more.
    if (census.villagers.empty() && census.military.empty() && census.buildings.empty() &&
        census.fishing_ships.empty() && census.scout == entt::null) {
        return;
    }
    Mind& mind = brain.mind;
    // Where the player stands toward each seat is the game's diplomacy, the
    // rules' own set-stance included.
    for (int p = 0; p < Core::kMaxPlayers; ++p) {
        mind.stance[static_cast<size_t>(p)] = static_cast<uint8_t>(
            p == brain.player ? Lang::Stance::Ally
                              : Facts::StanceIn(registry, brain.player, static_cast<Core::PlayerId>(p)));
    }
    // A scenario's "AI Script Goal" effects, each an event the rules detect
    // (event-detected trigger N).
    for (int id = 0; id < Lang::kEvents; ++id) {
        if (ECS::Triggers::TakeGoal(registry, brain.player, id)) mind.events.set(static_cast<size_t>(id));
    }
    // A taunt a person types (a chat line that is a number) reaches the
    // rules; the computer players' own are handed over as they are said.
    if (const ECS::Chat::Log* chat = ECS::Chat::Read(registry)) {
        const auto* setup = registry.ctx().find<Core::GameSetup>();
        uint64_t latest = brain.chat_tick;
        for (const ECS::Chat::Line& line : chat->lines) {
            if (line.tick <= brain.chat_tick) continue;
            latest = std::max(latest, line.tick);
            if (line.from == brain.player || !line.Heard(brain.player) || line.from >= Core::kMaxPlayers) continue;
            if (setup != nullptr && setup->players[line.from].computer) continue;
            int taunt = -1;
            const auto r = std::from_chars(line.text.data(), line.text.data() + line.text.size(), taunt);
            if (r.ec == std::errc() && r.ptr == line.text.data() + line.text.size() && taunt >= 0 && taunt < 256) {
                mind.taunts[line.from].set(static_cast<size_t>(taunt));
            }
        }
        brain.chat_tick = latest;
    }
    bool allied[Core::kMaxPlayers] = {};
    for (int p = 0; p < Core::kMaxPlayers; ++p) {
        allied[p] = mind.stance[static_cast<size_t>(p)] == static_cast<uint8_t>(Lang::Stance::Ally);
    }
    Take(registry, brain.player, allied, table.age_since.data(), table.world);
    for (const Brain& b : table.brains) table.world.seats[b.player].resigned = b.resigned;

    // Escrow: its share of whatever has come in since the last pass.
    for (int r = 0; r < 4; ++r) {
        const size_t k = static_cast<size_t>(r);
        if (mind.stock_seen) {
            const int income = census.stock[r] - mind.last_stock[k];
            if (income > 0) mind.escrow[k] += income * mind.escrow_percent[k] / 100;
        }
        mind.escrow[k] = std::clamp(mind.escrow[k], 0, census.stock[r]);
    }
    if (census.age != mind.age) {
        mind.age = census.age;
        mind.age_since_ms = table.now_ms;
    }

    Turn turn;
    turn.registry = &registry;
    turn.grid = &grid;
    turn.brains = &table;
    turn.brain = &brain;
    turn.program = &brain.program;
    turn.mind = &mind;
    turn.world = &table.world;
    turn.census = &census;
    turn.setup = registry.ctx().find<Core::GameSetup>();
    turn.player = brain.player;
    turn.now_ms = table.now_ms;
    Pass(turn);
    Executor::Run(turn);

    Executor::Refresh(turn);
    for (int r = 0; r < 4; ++r) mind.last_stock[static_cast<size_t>(r)] = census.stock[r];
    mind.stock_seen = true;
}

} // namespace

uint32_t FileId(const std::string& name) {
    const std::string want = Lower(name);
    for (uint32_t i = 0; i < sizeof(kFiles) / sizeof(kFiles[0]); ++i) {
        if (want == kFiles[i]) return kFirstFile + i;
    }
    return 0;
}

std::vector<std::string> Symbols(const Core::GameSetup& setup, Core::PlayerId seat) {
    std::vector<std::string> out;
    static const char* kDifficulty[] = {"DIFFICULTY-HARDEST", "DIFFICULTY-HARD", "DIFFICULTY-MODERATE",
                                        "DIFFICULTY-EASY", "DIFFICULTY-EASIEST"};
    out.emplace_back(kDifficulty[std::clamp(setup.difficulty, 0, 4)]);
    // The map, by its script's name: "Black Forest" is BLACK-FOREST-MAP.
    const std::string map = Plain(setup.map_script);
    for (int i = 0; i < Lang::kMapTypes; ++i) {
        const std::string type(Lang::MapTypeName(i));
        if (Plain(type) != map) continue;
        std::string symbol;
        for (char c : type) symbol.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
        out.push_back(symbol + "-MAP");
    }
    for (const Core::MapSize& size : Core::kMapSizes) {
        if (size.tiles != setup.map_size) continue;
        std::string symbol;
        for (const char* c = size.name; *c; ++c) symbol.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(*c))));
        out.push_back(symbol + "-MAP");
    }
    out.push_back("POPULATION-CAP-" + std::to_string(std::min(setup.population_limit, kScriptPopulationMost)));
    static const char* kAges[] = {"DARK-AGE-START", "FEUDAL-AGE-START", "CASTLE-AGE-START",
                                  "IMPERIAL-AGE-START", "POST-IMPERIAL-AGE-START"};
    out.emplace_back(kAges[std::clamp(setup.starting_age, 0, 4)]);
    if (setup.death_match) {
        out.emplace_back("DEATH-MATCH");
    } else {
        switch (setup.resources) {
        case Core::StartingResources::Medium: out.emplace_back("MEDIUM-RESOURCES-START"); break;
        case Core::StartingResources::High:   out.emplace_back("HIGH-RESOURCES-START"); break;
        default:                              out.emplace_back("LOW-RESOURCES-START"); break;
        }
    }
    if (setup.regicide) out.emplace_back("REGICIDE");
    if (setup.wonder_race) out.emplace_back("WONDER-RACE");
    if (setup.defend_wonder) out.emplace_back("DEFEND-WONDER");
    if (setup.king_of_the_hill) out.emplace_back("KING-OF-THE-HILL");
    switch (setup.victory) {
    case Core::VictoryKind::Conquest:  out.emplace_back("VICTORY-CONQUEST"); break;
    case Core::VictoryKind::TimeLimit: out.emplace_back("VICTORY-TIME-LIMIT"); break;
    case Core::VictoryKind::Score:     out.emplace_back("VICTORY-SCORE"); break;
    case Core::VictoryKind::Custom:    out.emplace_back("VICTORY-CUSTOM"); break;
    default:                           out.emplace_back("VICTORY-STANDARD"); break;
    }
    if (setup.lock_teams) out.emplace_back("TEAMS-LOCKED");
    out.emplace_back(Lang::CivSymbol(setup.players[seat].civ));
    return out;
}

Script::Program Load(const Core::GameSetup& setup, Core::PlayerId seat, Core::Random& rng,
                     const std::function<bool(uint32_t, std::string&)>& read) {
    Script::Environment env;
    env.symbols = Symbols(setup, seat);
    env.constants = {{"my-player-number", seat}, {"my-civ", setup.players[seat].civ}};
    ScalePopulation(setup, env);
    env.read = [&](const std::string& name, std::string& text) {
        const uint32_t id = FileId(name);
        if (id != 0 && read(id, text)) return true;
        // DLC and custom AI files are not in gamedata.drs: load them from
        // assets/original/AI, case- and folder-insensitively.
        return ReadLooseAi(name, text);
    };
    env.percent = [&]() { return static_cast<int>(rng.NextInt(100)); };
    // The HD expansions ship a stronger official randomgame beside the base
    // one; use it when present, with the base script as the fallback.
    std::string probe;
    const bool dlc = ReadLooseAi("DLC/randomgame", probe);
    return Script::Compile(dlc ? "DLC/randomgame" : "randomgame", env);
}

namespace {
bool ReadLooseAi(const std::string& name, std::string& text) {
    if (name.empty()) return false;
    // The campaigns name their includes with Windows separators.
    std::string normal = name;
    std::replace(normal.begin(), normal.end(), '\\', '/');
    std::string lower = normal;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    std::string stem = std::filesystem::path(normal).stem().string();
    std::transform(stem.begin(), stem.end(), stem.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    std::error_code ec;
    const std::filesystem::path root = "../assets/original/AI";
    if (!std::filesystem::is_directory(root, ec)) return false;
    // An explicit relative path ("DLC/randomgame") picks that exact file;
    // a bare stem keeps the old search.
    const bool has_dir = lower.find('/') != std::string::npos ||
                         lower.find('\\') != std::string::npos;
    for (const auto& item : std::filesystem::recursive_directory_iterator(root, ec)) {
        if (ec || !item.is_regular_file()) continue;
        const std::string ext = item.path().extension().string();
        if (ext != ".ai" && ext != ".per" && ext != ".AI" && ext != ".PER") continue;
        std::string rel = std::filesystem::relative(item.path(), root, ec).string();
        std::transform(rel.begin(), rel.end(), rel.begin(),
                       [](unsigned char c) { return std::tolower(c); });
        bool match = false;
        if (has_dir) {
            match = rel == lower ||
                    std::filesystem::path(rel).replace_extension().string() == lower ||
                    std::filesystem::path(rel).replace_extension().string() ==
                        std::filesystem::path(lower).replace_extension().string();
        } else {
            match = std::filesystem::path(rel).stem().string() == stem;
        }
        if (!match) continue;
        std::ifstream in(item.path(), std::ios::binary);
        if (!in) continue;
        text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        return !text.empty();
    }
    return false;
}
} // namespace


// The AI's own load report, for validating the official scripts on a device
// where stderr goes to logcat rather than to a file.
void LogProgram(int player, const char* master, const Script::Program& program) {
    std::ofstream log("/dev/null", std::ios::app);
    if (!log) return;
    log << "player " << player << " master=" << master
        << " rules=" << program.rules.size()
        << " files=" << program.files.size()
        << " errors=" << program.errors.size() << "\n";
    for (const auto& f : program.files) log << "  load " << f << "\n";
    for (const auto& e : program.errors) log << "  ERR " << e << "\n";
}

void UseScenario(entt::registry& registry, const Core::GameSetup& setup) {
    Brains* table = registry.ctx().find<Brains>();
    const Scenario::File* file = registry.ctx().find<Scenario::File>();
    if (table == nullptr || file == nullptr) return;
    {
        std::ofstream log("/dev/null", std::ios::app);
        if (log) {
            int bad_conditions = 0, bad_effects = 0;
            std::vector<int> bad_condition_types, bad_effect_types;
            for (const auto& t : file->triggers) {
                for (const auto& c : t.conditions) {
                    if (!ECS::Triggers::ConditionSupported(c.type)) {
                        ++bad_conditions;
                        if (std::find(bad_condition_types.begin(), bad_condition_types.end(),
                                      c.type) == bad_condition_types.end()) {
                            bad_condition_types.push_back(c.type);
                        }
                    }
                }
                for (const auto& e : t.effects) {
                    if (!ECS::Triggers::EffectSupported(e.type)) {
                        ++bad_effects;
                        if (std::find(bad_effect_types.begin(), bad_effect_types.end(),
                                      e.type) == bad_effect_types.end()) {
                            bad_effect_types.push_back(e.type);
                        }
                    }
                }
            }
            log << "scenario players=" << file->enabled_players
                << " triggers=" << file->triggers.size()
                << " unsupported_conditions=" << bad_conditions
                << " unsupported_effects=" << bad_effects << "\n";
            for (int type : bad_condition_types) {
                log << "  unsupported-condition " << type << " " << Scenario::ConditionName(type)
                    << "\n";
            }
            for (int type : bad_effect_types) {
                log << "  unsupported-effect " << type << " " << Scenario::EffectName(type)
                    << "\n";
            }
            for (int p = 1; p < Core::kMaxPlayers; ++p) {
                if (!setup.players[p].active || !setup.players[p].computer) continue;
                log << "  player " << p << " ai=" << file->players[p].ai_name
                    << " script_bytes=" << file->players[p].ai_script.size() << "\n";
            }
        }
    }
    for (Brain& brain : table->brains) {
        std::string script = file->players[brain.player].ai_script;
        if (script.empty()) ReadLooseAi(file->players[brain.player].ai_name, script);
        if (script.empty()) continue;
        // The scenario's script is the master file; what it loads comes from
        // the game's own, as the random map's does.
        Script::Environment env;
        env.symbols = Symbols(setup, brain.player);
        env.constants = {{"my-player-number", brain.player}, {"my-civ", setup.players[brain.player].civ}};
        ScalePopulation(setup, env);
        env.read = [&](const std::string& name, std::string& text) {
            if (name == kScenarioScript) {
                text = script;
                return true;
            }
            const uint32_t id = FileId(name);
            if (id != 0 && HAL::GraphicCache::Get().ReadGameDataText(id, text)) return true;
            return ReadLooseAi(name, text);
        };
        env.percent = [&]() { return static_cast<int>(brain.rng.NextInt(100)); };
        const Script::Program base_program = brain.program;
        Script::Program scenario_program = Script::Compile(kScenarioScript, env);
        // The campaigns' scripts load helper files named "scenario ..."
        // ("scenario difficulty", "scenario market", ...) that the game data
        // does not contain; those errors are dropped and the rest plays.
        // Some HD campaigns ship a declaration-only .per (defconsts and
        // comments, no defrule): the AI would stand still. Fall back to the
        // standard random-map AI, as the compatibility guidance says, while
        // keeping the scenario's triggers and goals.
        if (scenario_program.rules.size() < 5) {
            brain.program = base_program;
            LogProgram(int{brain.player}, "standard-fallback (scenario had no rules)",
                       brain.program);
            Reset(brain.mind, brain.program.rules.size(), &setup);
            continue;
        }
        brain.program = std::move(scenario_program);
        auto& errors = brain.program.errors;
        errors.erase(std::remove_if(errors.begin(), errors.end(),
                                    [](const std::string& e) {
                                        return e.find(kMissingCampaignFile) != std::string::npos;
                                    }),
                     errors.end());
        if (!brain.program.errors.empty()) {
            std::cerr << "[AI] Player " << int{brain.player} << " (" << file->players[brain.player].ai_name
                      << "): " << brain.program.errors.size()
                      << " script errors, the first: " << brain.program.errors.front() << std::endl;
        }
        LogProgram(int{brain.player}, file->players[brain.player].ai_name.c_str(), brain.program);
        Reset(brain.mind, brain.program.rules.size(), &setup);
    }
}

void Setup(entt::registry& registry, const Core::GameSetup& setup) {
    Brains table;
    const auto read = [](uint32_t id, std::string& out) {
        return HAL::GraphicCache::Get().ReadGameDataText(id, out);
    };
    for (int seat = 1; seat < Core::kMaxPlayers; ++seat) {
        if (!setup.players[seat].active || !setup.players[seat].computer) continue;
        Brain brain;
        brain.player = static_cast<Core::PlayerId>(seat);
        brain.rng = Core::Random((static_cast<uint64_t>(setup.seed) << 8) ^ (0xA1u + seat));
        brain.think_ms = kStaggerMs * seat;
        brain.program = Load(setup, brain.player, brain.rng, read);
        if (!brain.program.errors.empty() && std::getenv("AOE_AI_ERRORS"))
            for (const auto& e : brain.program.errors) std::cerr << "[AIERR] " << e << std::endl;
        if (!brain.program.errors.empty()) {
            std::cerr << "[AI] Player " << seat << ": " << brain.program.errors.size()
                      << " script errors, the first: " << brain.program.errors.front() << std::endl;
        }
        LogProgram(seat, brain.program.files.empty() ? "randomgame"
                                                       : brain.program.files.front().c_str(),
                   brain.program);
        Reset(brain.mind, brain.program.rules.size(), &setup);
        // Where each player stands at the start: allied to its team, an
        // enemy to the rest. The scripts change it when teams are not locked.
        for (int p = 0; p < Core::kMaxPlayers; ++p) {
            const bool team = setup.players[p].team != 0 && setup.players[p].team == setup.players[seat].team;
            brain.mind.stance[static_cast<size_t>(p)] = static_cast<uint8_t>(
                p == seat || team ? Lang::Stance::Ally : Lang::Stance::Enemy);
        }
        table.brains.push_back(std::move(brain));
    }
    registry.ctx().insert_or_assign(std::move(table));
}

void Give(entt::registry& registry, Physics::Grid& grid, const Core::Command& command) {
    ECS::Orders::Execute(registry, grid, command);
}

void Update(entt::registry& registry, Physics::Grid& grid, int32_t dt_ms) {
    Brains* table = registry.ctx().find<Brains>();
    if (table == nullptr || table->brains.empty()) return;
    table->now_ms += dt_ms;
    for (int p = 1; p < Core::kMaxPlayers; ++p) {
        const int age = ECS::Techs::Age(registry, static_cast<Core::PlayerId>(p));
        if (age != table->ages[static_cast<size_t>(p)]) {
            table->ages[static_cast<size_t>(p)] = age;
            table->age_since[static_cast<size_t>(p)] = table->now_ms;
        }
    }
    for (Brain& brain : table->brains) {
        brain.think_ms -= dt_ms;
        if (brain.think_ms > 0) continue;
        brain.think_ms += kThinkMs;
        if (brain.resigned) continue;
        Think(registry, grid, *table, brain);
    }
}

} // namespace AI
