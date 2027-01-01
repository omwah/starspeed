#include "games/builtin_modules.h"

#include "games/dos16/campaign/original_campaign.h"
#include "games/dos16/campaign/original_ending.h"
#include "games/dos16/combat/damage_unit.h"
#include "games/dos16/host/original_run.h"
#include "games/dos16/present/original_presentation.h"
#include "games/dos16/screens/dos_combat_screen.h"
#include "games/dos16/screens/opening_screen.h"
#include "games/hyperspeed/hyperspeed_module.h"
#include "games/lightspeed/lightspeed_module.h"
#include "games/long_ebb/long_ebb_module.h"
#include "games/original_module_ids.h"
#include "games/wide/campaign/wide_campaign.h"
#include "games/wide/combat/damage_unit.h"
#include "games/wide/combat/wide_alliance.h"
#include "games/wide/host/pack_run.h"
#include "games/wide/pack/pack_game.h"
#include "games/wide/pack/pack_module.h"
#include "games/wide/screens/wide_combat_screen.h"
#include "games/wide/screens/wide_fight_parts_maker.h"
#ifdef STARSPEED_HAVE_LUA
#include "games/dos16/script/lua_flat_fight.h"
#include "games/wide/script/lua_flight.h"
#include "games/wide/script/lua_room.h"
#include "games/wide/script/lua_scene3d.h"
#include "games/wide/script/lua_wide_fight.h"
#endif

namespace starspeed::games {

namespace {
#ifdef STARSPEED_HAVE_LUA
/// The parts of the scripts' API the wide side gives: the 3D scenes, the rooms, then
/// the models in flight.
constexpr script_part_maker wide_script_parts[] = {
    script::make_lua_scene3d_part, script::make_lua_room_part, script::make_lua_flight_part};
#endif

/// The cockpits of both worlds: the wide one's where the fight's assets ask for it, the original
/// games' otherwise.
class both_worlds_cockpits final : public screens::cockpit_maker {
public:
    bool flies(combat::fight_world::kind) const override { return true; }
    std::unique_ptr<screens::combat_screen> make(screens::combat_screen::assets a,
                                                 core::shared_rng chance) const override {
        if (a.world_numbers.world == combat::fight_world::kind::wide)
            return std::make_unique<screens::wide_combat_screen>(std::move(a), std::move(chance));
        return std::make_unique<screens::dos_combat_screen>(std::move(a), std::move(chance));
    }
    std::shared_ptr<const combat::enemy_species>
    place_ships(std::vector<combat::placed_species> species, std::size_t speaks) const override {
        return combat::make_alliance(std::move(species), speaks);
    }
};

/// What of the scripts the common module brings for a game of `kind`.
script_sides common_scripts(hooks::game_kind kind) {
#ifdef STARSPEED_HAVE_LUA
    static const script::lua_world* const flat[] = {&script::flat_lua_world()};
    static const script::lua_world* const wide[] = {&script::wide_lua_world()};
    if (kind == hooks::game_kind::pack)
        return {wide_script_parts, wide};
    return {{}, flat};
#else
    (void)kind;
    return {};
#endif
}
} // namespace

std::unique_ptr<screens::cockpit_maker> make_cockpit_maker() {
    return std::make_unique<both_worlds_cockpits>();
}

common::side_makers make_side_makers() {
    common::side_makers made;
    made.cockpits = make_cockpit_maker();
    made.openings = screens::make_original_opening_maker();
    made.saves = common::make_original_saves();
    made.wide_parts = screens::make_wide_fight_parts();
    made.scenes = common::make_wide_scenes_and_rooms();
    made.damage_unit = combat::player_damage_unit;
    made.endings = common::make_original_ending_reckoner();
    return made;
}

common::side_makers make_side_makers(hooks::game_kind kind) {
    common::side_makers made;
    if (kind == hooks::game_kind::original) {
        made.cockpits = screens::make_dos_cockpit_maker();
        made.openings = screens::make_original_opening_maker();
        made.saves = common::make_original_saves();
        made.damage_unit = combat::player_damage_unit;
        made.endings = common::make_original_ending_reckoner();
        return made;
    }
    made.cockpits = screens::make_wide_cockpit_maker();
    // (A pack that gives title models has the original games' opening movie made of them; it
    // flies no fight of their world.)
    made.openings = screens::make_original_opening_maker();
    made.wide_parts = screens::make_wide_fight_parts();
    made.scenes = common::make_wide_scenes_and_rooms();
    made.damage_unit = combat::wide::pack_damage_unit;
    made.endings = common::make_own_species_reckoner();
    return made;
}

void load_common_module(hooks::mod_host& host) {
    common::load_module(host, present::make_original_presentation(), make_side_makers(host.kind()));
}

std::span<const script_part_maker> builtin_script_parts() {
#ifdef STARSPEED_HAVE_LUA
    return wide_script_parts;
#else
    return {};
#endif
}

std::span<const script::lua_world* const> builtin_script_worlds() {
#ifdef STARSPEED_HAVE_LUA
    static const script::lua_world* const worlds[] = {&script::flat_lua_world(),
                                                      &script::wide_lua_world()};
    return worlds;
#else
    return {};
#endif
}

static_assert(original_module_ids[0] == lightspeed::module_id &&
              original_module_ids[1] == hyperspeed::module_id);

std::span<const builtin_module> builtin_modules() {
    static const builtin_module modules[] = {
        {common_module_id, load_common_module, false, common_scripts},
        {pack::pack_module_id, pack::load_module},
        {lightspeed::module_id, lightspeed::load_module},
        {hyperspeed::module_id, hyperspeed::load_module},
        {long_ebb::module_id, long_ebb::load_module, true},
    };
    return modules;
}

std::vector<std::string_view> pack_module_names(std::span<const builtin_module> table) {
    std::vector<std::string_view> names;
    for (const auto& entry : table)
        if (entry.for_packs)
            names.push_back(entry.id);
    return names;
}

// (A pack, a directory with a game.toml, is a game of its own; anything else is a game of an
// original. The cadence's test, tests/assets/cadence_loop_test.cpp, reads these lines.)
core::result<std::unique_ptr<host::run_policy>> run_policy_for(const vfs::vfs& files) {
    if (!pack::holds_pack(files))
        return host::make_original_run_policy();
    auto read = pack::read_manifest(files, pack_module_names());
    if (!read)
        return std::unexpected(read.error());
    return host::make_pack_run_policy(std::move(*read));
}

} // namespace starspeed::games
