#pragma once
// How a mod's species functions (`ss.species`, lua_species.h) fly a world: the fight of the call
// now running as `fight` and its objects reach it, and each world as the side of that world gives
// it. The shared part (lua_species.cpp) keeps the mod's functions, `fight` and its objects' proxies
// and how a call is run; the original games' side flies the flat world (lua_flat_fight.cpp), the
// wide side the wide one (lua_wide_fight.cpp), each with its species' rules over the mod's.

#include "games/common/combat/placed_ship.h"
#include "games/common/script/lua_species.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string_view>

struct lua_State;

namespace starspeed::games::combat {
class enemy_species;
class dos_species;
class wide_species;
} // namespace starspeed::games::combat

namespace starspeed::games::script {

/// The values `fight` has in both worlds, in the order `fight_names` gives them.
enum class fight_value { count, phase, level, size };
/// The functions `fight` has in both worlds, in that order after them.
enum class fight_function {
    object,
    aim_at,
    gap_to_player,
    paths_cross,
    flee,
    retarget_nearest,
    bumped,
    fire_bolt,
    allocate,
    remove,
    sound
};

class lua_world;

/// The fight of the call now running, made for the call by the side of its world.
class lua_fight {
public:
    virtual ~lua_fight() = default;
    /// The world it is in.
    virtual const lua_world& world() const = 0;
    /// How many objects its table has room for.
    virtual int capacity() const = 0;
    virtual int value(fight_value which) const = 0;
    /// Pushes the field whose name is at `name_at` of the object `i` (under `capacity()`); raises a
    /// Lua error for a name no object has.
    virtual void read_object(lua_State* l, int i, int name_at) const = 0;
    /// Sets that field to the value at `value_at`; raises a Lua error for a value out of its range.
    virtual void write_object(lua_State* l, int i, int name_at, int value_at) = 0;
    /// Does `fight.<which>` with its arguments on the stack; what it returns. `objects` is the
    /// registry's reference to the table of the objects' proxies, `sounds` what finds a sound's
    /// effect by its name.
    virtual int call(lua_State* l, fight_function which, int objects,
                     const sound_numbers& sounds) = 0;
    /// Pushes the value of `fight`'s that only its world has called `name`: false where it has
    /// none.
    virtual bool push_own_value(lua_State* l, std::string_view name) const = 0;
};

/// A mod's functions for a species, as the rules of each world call them.
class lua_species_functions {
public:
    virtual ~lua_species_functions() = default;
    /// Whether they still run (the program and the mod are on).
    virtual bool usable() const = 0;
    virtual bool has_think() const = 0;
    virtual bool has_spawn() const = 0;
    /// Whether it gives `placed`, and the kinds of ship it names (`kinds`).
    virtual bool has_placed() const = 0;
    virtual std::span<const combat::fleet_kind> kinds() const = 0;
    /// Calls `placed` with what `push` pushes (there is no `base` in it); `below` runs where it
    /// fails.
    virtual void run_placed(lua_fight& fight, const std::function<int(lua_State*)>& push,
                            const std::function<void()>& below) = 0;
    /// Calls `think` (or `spawn`) in `fight` with `base` and what `push` pushes. `asked` reads
    /// what `base` was given and says what the species underneath is then to do; `below` is what
    /// it does of itself, which runs once where the function does not ask for it and fails.
    virtual void run(lua_fight& fight, bool think, const std::function<int(lua_State*)>& push,
                     const std::function<std::function<void()>(lua_State*)>& asked,
                     const std::function<void()>& below) = 0;
};

/// One world as species' functions fly it, given by its side (a static object).
class lua_world {
public:
    virtual ~lua_world() = default;
    /// A function only this world's `fight` has: what it does with the fight of the call now
    /// running, which is in this world.
    struct own_function {
        const char* name;
        int (*call)(lua_State* l, lua_fight& fight, int objects);
    };
    virtual std::span<const own_function> own_functions() const = 0;
    /// What one of them says when it is called in a fight of another world.
    virtual const char* only_here() const = 0;
    /// The rules of the flat world of the species `number` whose ships `mine` fly over `below`
    /// (none: the species underneath flies none, or this is not the flat world).
    virtual std::shared_ptr<const combat::dos_species>
    flat_rules(std::shared_ptr<lua_species_functions> mine,
               std::shared_ptr<const combat::enemy_species> below, int number) const {
        (void)mine, (void)below, (void)number;
        return nullptr;
    }
    /// The same in the wide world.
    virtual std::shared_ptr<const combat::wide_species>
    wide_rules(std::shared_ptr<lua_species_functions> mine,
               std::shared_ptr<const combat::enemy_species> below, int number) const {
        (void)mine, (void)below, (void)number;
        return nullptr;
    }
};

// What both worlds' sides read and check alike.

/// The argument at `at` as a whole number from `low` to `high` (a Lua error naming `what` if not).
int number_in(lua_State* l, int at, int low, int high, const char* what);
/// The number of an object at `at`: from `lowest` to under `fight.capacity()`.
int index_at(lua_State* l, const lua_fight& fight, int at, int lowest = 0);
/// A 16-bit whole number at `at`.
std::int16_t word_at(lua_State* l, int at, const char* what);
/// Pushes the table of how one object sees another that `fight.aim_at` gives.
void push_aim(lua_State* l, std::int64_t dx, std::int64_t dy, std::int64_t dz,
              std::int64_t yaw_error, std::int64_t pitch_error, std::int64_t gap);
/// `fight.sound(n)` or `fight.sound(name)`: the effect asked for, or none (a name `sounds` does not
/// know).
std::optional<int> sound_asked(lua_State* l, const sound_numbers& sounds);

} // namespace starspeed::games::script
