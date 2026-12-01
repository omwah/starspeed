#include "games/common/script/lua_hooks.h"

#include "games/common/hooks/hook_points.h"
#include "games/common/hooks/travel_rules.h"
#include "games/common/script/lua_values.h"

#include <algorithm>
#include <exception>
#include <functional>
#include <lauxlib.h>
#include <lua.h>
#include <optional>
#include <string>
#include <utility>

namespace starspeed::games::script {

namespace {

using starspeed::script::lua_mod;
namespace points = hooks::points;

/// One override: the mod's function, and the `base` it is given.
class layer {
public:
    layer(lua_mod& mod, std::weak_ptr<const void> there, std::string name, int function)
        : mod_(mod), there_(std::move(there)), name_(std::move(name)), function_(function) {}

    /// Makes `base`: one function for every call, which serves the call that is running.
    static std::shared_ptr<layer> make(lua_mod& mod, std::weak_ptr<const void> there,
                                       std::string_view name, int function) {
        auto made = std::make_shared<layer>(mod, std::move(there), std::string(name), function);
        made->base_ = mod.make_function([weak = std::weak_ptr<layer>(made)](lua_State* l) {
            const auto self = weak.lock();
            if (!self || !self->serving_)
                return luaL_error(l, "base is for the call it was given to");
            return (*self->serving_)(l);
        });
        return made;
    }

    /// The rule's answer to `args`: the mod's, or the layer below's (`below`). `check` says what is
    /// wrong with an answer ("" for nothing).
    template <class Result, class Args>
    Result ask(const Args& args, const std::function<Result(const Args&)>& below,
               const std::function<std::string(const Result&)>& check = {}) {
        if (there_.expired() || !mod_.active())
            return below(args);
        bool ran = false;
        std::optional<Result> from_base;
        std::exception_ptr failed_below;
        std::function<int(lua_State*)> serve = [&](lua_State* l) {
            if (ran)
                return luaL_error(l, "base is called once");
            Args given{};
            std::string why;
            lua_settop(l, 1);
            if (!read_value(l, given, why))
                return luaL_error(l, "%s", ("base's argument " + why).c_str());
            ran = true;
            try {
                from_base = below(given);
            } catch (...) {
                failed_below = std::current_exception();
                throw;
            }
            push_value(l, *from_base);
            return 1;
        };
        /// (Put back however the call ends: a layer may be asked again from inside its own call.)
        struct serving {
            layer& of;
            std::function<int(lua_State*)>* outer;
            ~serving() { of.serving_ = outer; }
        } while_asked{*this, std::exchange(serving_, &serve)};
        lua_State* const l = mod_.state();
        luaL_checkstack(l, 16,
                        nullptr); // (asked from inside a call, it has that function's few places)
        lua_rawgeti(l, LUA_REGISTRYINDEX, function_);
        lua_rawgeti(l, LUA_REGISTRYINDEX, base_);
        push_value(l, args);
        const auto called = mod_.call(2, 1);
        // (A failure of the program's own below is not the mod's to answer for.)
        if (failed_below)
            std::rethrow_exception(failed_below);
        std::string why;
        if (called) {
            Result answer{};
            if (read_value(l, answer, why))
                why = check ? check(answer) : std::string();
            else
                why = "its answer " + why;
            lua_pop(l, 1);
            if (why.empty())
                return answer;
            mod_.switch_off({mod_.id(),
                             starspeed::script::script_error_kind::runtime,
                             "its override of " + name_ + ": " + why,
                             {}});
        } else {
            mod_.switch_off(called.error());
        }
        return from_base ? std::move(*from_base) : below(args);
    }

private:
    lua_mod& mod_;
    std::weak_ptr<const void> there_;
    std::string name_;
    int function_;
    int base_ = 0;
    std::function<int(lua_State*)>* serving_ =
        nullptr; ///< what `base` does in the call now running
};

using layer_ref = std::shared_ptr<layer>;

class fuel_override final : public hooks::travel_rules_forward {
public:
    fuel_override(std::unique_ptr<travel_rules> next, layer_ref l)
        : travel_rules_forward(std::move(next)), layer_(std::move(l)) {}
    int fuel_for(int length, int working_pairs) const override {
        return layer_
            ->ask<points::travel_fuel_for_result, points::travel_fuel_for_args>(
                {length, working_pairs},
                [this](const auto& a) {
                    return points::travel_fuel_for_result{
                        base().fuel_for(a.length, a.working_pairs)};
                },
                [](const auto& r) {
                    return r.fuel < 0 || r.fuel > 0xFFFF ? "fuel is not 0 to 65535" : "";
                })
            .fuel;
    }

private:
    layer_ref layer_;
};

class legs_override final : public hooks::travel_rules_forward {
public:
    legs_override(std::unique_ptr<travel_rules> next, layer_ref l)
        : travel_rules_forward(std::move(next)), layer_(std::move(l)) {}
    std::vector<int> legs(int distance) const override {
        return layer_
            ->ask<points::travel_legs_result, points::travel_legs_args>(
                {distance},
                [this](const auto& a) {
                    return points::travel_legs_result{base().legs(a.distance)};
                },
                [](const auto& r) {
                    const bool good =
                        !r.legs.empty() && std::all_of(r.legs.begin(), r.legs.end(), [](int leg) {
                            return leg >= 0 && leg <= 0x7FFF;
                        });
                    return good ? "" : "legs is not a list of lengths from 0 to 32767";
                })
            .legs;
    }

private:
    layer_ref layer_;
};

class encounter_override final : public hooks::travel_rules_forward {
public:
    encounter_override(std::unique_ptr<travel_rules> next, layer_ref l,
                       const hooks::game_data* data)
        : travel_rules_forward(std::move(next)), layer_(std::move(l)), data_(data) {}
    common::encounter roll_encounter(const common::encounter_world& world) override {
        points::travel_roll_encounter_args args;
        args.cluster = world.cluster;
        args.position = world.position;
        for (const auto& s : world.systems)
            args.systems.push_back(
                {s.x, s.y, s.z, s.species, world.lives && world.lives(s.species)});
        if (data_)
            for (const auto& species : data_->species_list)
                if (hooks::is_alien(species.number) && world.signed_treaty &&
                    world.signed_treaty(species.number))
                    args.treaties.push_back(species.number);
        args.forced = world.forced ? *world.forced : 0;

        const auto answer =
            layer_->ask<points::travel_roll_encounter_result, points::travel_roll_encounter_args>(
                args,
                [this, &world](const points::travel_roll_encounter_args& a) {
                    common::encounter_world below = world;
                    below.cluster = a.cluster;
                    below.position = a.position;
                    below.systems.clear();
                    for (const auto& s : a.systems)
                        below.systems.push_back({s.x, s.y, s.z, s.species});
                    below.lives = [&a, &world](int species) {
                        for (const auto& s : a.systems)
                            if (s.species == species)
                                return s.lives;
                        return world.lives && world.lives(species);
                    };
                    below.signed_treaty = [&a](int species) {
                        return std::find(a.treaties.begin(), a.treaties.end(), species) !=
                               a.treaties.end();
                    };
                    int forced = a.forced;
                    below.forced = &forced;
                    const auto met = base().roll_encounter(below);
                    // (What the layer below did is done: a meeting it served stays served.)
                    if (world.forced)
                        *world.forced = forced;
                    return points::travel_roll_encounter_result{met.species, met.level, forced};
                },
                [this](const points::travel_roll_encounter_result& r) -> std::string {
                    if (r.species != common::no_meeting && !known(r.species))
                        return "species is neither -1 nor one of the game's aliens";
                    if (r.forced != 0 && !known(r.forced))
                        return "forced is neither 0 nor one of the game's aliens";
                    return r.level < 0 || r.level > 3 ? "level is not 0 to 3" : "";
                });
        if (world.forced)
            *world.forced = answer.forced;
        return {answer.species, answer.level};
    }

private:
    bool known(int species) const {
        return hooks::is_alien(species) && (!data_ || data_->traits(species) != nullptr);
    }

    layer_ref layer_;
    const hooks::game_data* data_;
};

class attacks_override final : public hooks::travel_rules_forward {
public:
    attacks_override(std::unique_ptr<travel_rules> next, layer_ref l)
        : travel_rules_forward(std::move(next)), layer_(std::move(l)) {}
    bool attacks(int cluster, hooks::species_number species, const common::attack_rule& rule,
                 const hooks::standing_fn& standing, const hooks::random15_fn& random) override {
        return layer_
            ->ask<points::travel_attacks_result, points::travel_attacks_args>(
                {cluster, species},
                [&](const auto& a) {
                    return points::travel_attacks_result{
                        base().attacks(a.cluster, a.species, rule, standing, random)};
                })
            .attacks;
    }

private:
    layer_ref layer_;
};

} // namespace

bool lay_override(hooks::mod_host& host, lua_mod& mod, std::weak_ptr<const void> there,
                  const hooks::game_data* data, std::string_view hook, int function) {
    const auto of = [&] {
        lua_State* const l = mod.state();
        lua_pushvalue(l, function);
        return layer::make(mod, std::move(there), hook, luaL_ref(l, LUA_REGISTRYINDEX));
    };
    using hooks::travel_rules;
    if (hook == "travel.fuel_for")
        host.decorate<fuel_override, travel_rules>(of());
    else if (hook == "travel.legs")
        host.decorate<legs_override, travel_rules>(of());
    else if (hook == "travel.roll_encounter")
        host.decorate<encounter_override, travel_rules>(of(), data);
    else if (hook == "travel.attacks")
        host.decorate<attacks_override, travel_rules>(of());
    else
        return false;
    return true;
}

} // namespace starspeed::games::script
