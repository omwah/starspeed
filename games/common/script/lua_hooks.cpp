#include "games/common/script/lua_hooks.h"

#include "core/words.h"
#include "games/common/hooks/combat_rules.h"
#include "games/common/hooks/ending_rules.h"
#include "games/common/hooks/hook_points.h"
#include "games/common/hooks/mining_rules.h"
#include "games/common/hooks/species_rules.h"
#include "games/common/hooks/talk_actions.h"
#include "games/common/hooks/trade_rules.h"
#include "games/common/hooks/travel_rules.h"
#include "games/common/hooks/world_events.h"
#include "games/common/script/lua_store.h"
#include "games/common/script/lua_values.h"
#include "games/common/world/components.h"
#include "script/lua_fail.h"

#include <algorithm>
#include <exception>
#include <functional>
#include <lauxlib.h>
#include <lua.h>
#include <optional>
#include <starspeed_config.h>
#include <string>
#include <utility>
#include <vector>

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
                return starspeed::script::lua_fail(l, "lua_hooks.base_call_given");
            return (*self->serving_)(l);
        });
        return made;
    }

    /// The rule's answer to `args`: the mod's, or the layer below's (`below`). `check` says what is
    /// wrong with an answer ("" for nothing).
    /// `accept` says what is wrong with arguments given to `base` ("" for nothing).
    template <class Result, class Args>
    Result ask(const Args& args, const std::function<Result(const Args&)>& below,
               const std::function<std::string(const Result&)>& check = {},
               const std::function<std::string(const Args&)>& accept = {}) {
        if (there_.expired() || !mod_.active())
            return below(args);
        bool ran = false;
        std::optional<Result> from_base;
        std::exception_ptr failed_below;
        std::function<int(lua_State*)> serve = [&](lua_State* l) {
            if (ran)
                return starspeed::script::lua_fail(l, "lua_hooks.base_called_once");
            Args given{};
            std::string why;
            lua_settop(l, 1);
            if (!read_value(l, given, why))
                return starspeed::script::lua_fail(l, "lua_hooks.bases_argument", {why});
            if (accept)
                if (const std::string wrong = accept(given); !wrong.empty())
                    return starspeed::script::lua_fail(l, "lua_hooks.bases_argument_2", {wrong});
            ran = true;
            try {
                const lua_mod::program_work at_work(mod_);
                from_base = below(given);
            } catch (const starspeed_lua_unwind&) {
                throw; // (a Lua error from a call into this mod made below: only Lua may catch it)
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
            // (A rule that answers nothing takes whatever the function returns.)
            if (std::is_same_v<Result, points::nothing> || read_value(l, answer, why))
                why = check ? check(answer) : std::string();
            else
                why = core::tr("lua_hooks.answer", {why});
            lua_pop(l, 1);
            if (why.empty())
                return answer;
            mod_.switch_off({mod_.id(),
                             starspeed::script::script_error_kind::runtime,
                             core::tr("lua_hooks.override", {name_, why}),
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
                    return r.fuel < 0 || r.fuel > 0xFFFF ? core::tr("lua_hooks.fuel_not_0_65535")
                                                         : "";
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
                    return good ? "" : core::tr("lua_hooks.legs_not_list_lengths_from");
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
                {s.x, s.y, s.z, s.species, world.lives && world.lives(s.species), s.number});
        if (data_)
            for (const auto& species : data_->species_list)
                if (hooks::is_alien(species.number) && world.signed_treaty &&
                    world.signed_treaty(species.number))
                    args.treaties.push_back(species.number);
        args.forced = world.forced ? *world.forced : 0;
        args.met = world.met.value_or(true);

        const auto answer =
            layer_->ask<points::travel_roll_encounter_result, points::travel_roll_encounter_args>(
                args,
                [this, &world](const points::travel_roll_encounter_args& a) {
                    common::encounter_world below = world;
                    below.cluster = a.cluster;
                    below.position = a.position;
                    below.systems.clear();
                    for (const auto& s : a.systems)
                        below.systems.push_back({s.x, s.y, s.z, s.species, s.number});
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
                    if (world.met)
                        below.met = a.met;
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
                        return core::tr("lua_hooks.species_neither_1_nor_one");
                    if (r.forced != 0 && !known(r.forced))
                        return core::tr("lua_hooks.forced_neither_0_nor_one");
                    return r.level < 0 || r.level > 3 ? core::tr("lua_hooks.level_not_0_3") : "";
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

class hail_override final : public hooks::travel_rules_forward {
public:
    hail_override(std::unique_ptr<travel_rules> next, layer_ref l)
        : travel_rules_forward(std::move(next)), layer_(std::move(l)) {}
    bool answers_hail(int cluster, hooks::species_number species, bool attacks) const override {
        return layer_
            ->ask<points::travel_answers_hail_result, points::travel_answers_hail_args>(
                {cluster, species, attacks},
                [this](const auto& a) {
                    return points::travel_answers_hail_result{
                        base().answers_hail(a.cluster, a.species, a.attacks)};
                })
            .answers;
    }

private:
    layer_ref layer_;
};

class seconds_override final : public hooks::travel_rules_forward {
public:
    seconds_override(std::unique_ptr<travel_rules> next, layer_ref l)
        : travel_rules_forward(std::move(next)), layer_(std::move(l)) {}
    int meeting_seconds(int cluster, hooks::species_number species, int seconds) const override {
        return layer_
            ->ask<points::travel_meeting_seconds_result, points::travel_meeting_seconds_args>(
                {cluster, species, seconds},
                [this](const auto& a) {
                    return points::travel_meeting_seconds_result{
                        base().meeting_seconds(a.cluster, a.species, a.seconds)};
                },
                [](const auto& r) -> std::string {
                    return r.seconds < 1 || r.seconds > 600
                               ? core::tr("lua_hooks.seconds_not_1_600")
                               : "";
                })
            .seconds;
    }

private:
    layer_ref layer_;
};

/// Whether `species` is one of the game's aliens.
bool is_known(const hooks::game_data* data, int species) {
    return hooks::is_alien(species) && (!data || data->traits(species) != nullptr);
}

class prices_override final : public hooks::trade_rules_forward {
public:
    prices_override(std::unique_ptr<trade_rules> next, layer_ref l)
        : trade_rules_forward(std::move(next)), layer_(std::move(l)) {}
    trade::price_row prices(hooks::species_number species,
                            const trade::price_row& standard) const override {
        // (A price for each item of the game's list: the length of the row it is given.)
        const std::size_t items = standard.sells.size();
        const auto answer = layer_->ask<points::trade_prices_result, points::trade_prices_args>(
            {species, standard.sells, standard.buys},
            [this](const auto& a) {
                const auto row = base().prices(a.species, {a.sells, a.buys});
                return points::trade_prices_result{row.sells, row.buys};
            },
            [items](const points::trade_prices_result& r) -> std::string {
                return r.sells.size() == items && r.buys.size() == items
                           ? ""
                           : core::tr("lua_hooks.sells_buys_must_each_list",
                                      {std::to_string(items)});
            },
            [items](const points::trade_prices_args& a) -> std::string {
                return a.sells.size() == items && a.buys.size() == items
                           ? ""
                           : core::tr("lua_hooks.sells_buys_must_each_list",
                                      {std::to_string(items)});
            });
        return {answer.sells, answer.buys};
    }

private:
    layer_ref layer_;
};

class acceptable_override final : public hooks::trade_rules_forward {
public:
    acceptable_override(std::unique_ptr<trade_rules> next, layer_ref l)
        : trade_rules_forward(std::move(next)), layer_(std::move(l)) {}
    bool acceptable(int offered, int requested) const override {
        return layer_
            ->ask<points::trade_acceptable_result, points::trade_acceptable_args>(
                {offered, requested},
                [this](const auto& a) {
                    return points::trade_acceptable_result{
                        base().acceptable(a.offered, a.requested)};
                })
            .acceptable;
    }

private:
    layer_ref layer_;
};

class refuse_override final : public hooks::trade_rules_forward {
public:
    refuse_override(std::unique_ptr<trade_rules> next, layer_ref l, const hooks::game_data* data)
        : trade_rules_forward(std::move(next)), layer_(std::move(l)), data_(data) {}
    std::vector<trade::refusal>
    refusals(hooks::species_number species, const std::vector<int>& offered,
             const std::vector<int>& requested,
             const std::vector<trade::refusal>& standard) const override {
        const auto items = data_ && data_->items ? data_->items : trade::item_table::original();
        const auto ids = [&](const std::vector<int>& numbers) {
            std::vector<std::string> out;
            for (const int item : numbers)
                if (items->valid(item))
                    out.push_back(items->at(item).id);
            return out;
        };
        const auto named = [&](const std::vector<trade::refusal>& list) {
            std::vector<points::trade_refusal> out;
            for (const auto& r : list)
                if (items->valid(r.item))
                    out.push_back({items->at(r.item).id, r.message});
            return out;
        };
        const auto numbered = [&](const std::vector<points::trade_refusal>& list) {
            std::vector<trade::refusal> out;
            for (const auto& r : list)
                out.push_back({items->find(r.item), r.message});
            return out;
        };
        const std::string example = core::tr("lua_hooks.entry_refused_looks_like_item");
        const auto wrong = [&](const std::vector<points::trade_refusal>& list) -> std::string {
            for (std::size_t i = 0; i < list.size(); ++i) {
                const std::string at = core::tr("lua_hooks.entry_refused", {std::to_string(i + 1)});
                if (items->find(list[i].item) < 0)
                    return core::tr("lua_hooks.names_item_which_not_item",
                                    {at, list[i].item, example});
                if (list[i].message.empty())
                    return core::tr("lua_hooks.has_empty_message_give_words", {at, example});
            }
            return "";
        };
        const auto answer = layer_->ask<points::trade_refuse_result, points::trade_refuse_args>(
            {species, ids(offered), ids(requested), named(standard)},
            [&](const auto& a) {
                const auto numbers = [&](const std::vector<std::string>& list) {
                    std::vector<int> out;
                    for (const auto& id : list)
                        out.push_back(items->find(id));
                    return out;
                };
                return points::trade_refuse_result{named(base().refusals(
                    a.species, numbers(a.offered), numbers(a.requested), numbered(a.refused)))};
            },
            [&](const points::trade_refuse_result& r) { return wrong(r.refused); },
            [&](const points::trade_refuse_args& a) -> std::string {
                for (const auto* list : {&a.offered, &a.requested})
                    for (const auto& id : *list)
                        if (items->find(id) < 0)
                            return core::tr(
                                "lua_hooks.names_item_which_not_item_game",
                                {std::string(list == &a.offered ? "\"offered\"" : "\"requested\""),
                                 id});
                return wrong(a.refused);
            });
        return numbered(answer.refused);
    }

private:
    layer_ref layer_;
    const hooks::game_data* data_;
};

class damage_unit_override final : public hooks::combat_rules_forward {
public:
    damage_unit_override(std::unique_ptr<combat_rules> next, layer_ref l)
        : combat_rules_forward(std::move(next)), layer_(std::move(l)) {}
    std::int16_t damage_unit(int cluster, std::int64_t score) const override {
        const auto answer =
            layer_->ask<points::combat_damage_unit_result, points::combat_damage_unit_args>(
                {cluster, score},
                [this](const auto& a) {
                    return points::combat_damage_unit_result{
                        base().damage_unit(a.cluster, a.score)};
                },
                // (A fight divides by it.)
                [](const auto& r) {
                    return r.unit < 1 || r.unit > 0x7FFF ? core::tr("lua_hooks.unit_not_1_32767")
                                                         : "";
                });
        return static_cast<std::int16_t>(answer.unit);
    }

private:
    layer_ref layer_;
};

class hit_amount_override final : public hooks::combat_rules_forward {
public:
    hit_amount_override(std::unique_ptr<combat_rules> next, layer_ref l)
        : combat_rules_forward(std::move(next)), layer_(std::move(l)) {}
    int hit_amount(hooks::species_number species, int amount) const override {
        return layer_
            ->ask<points::combat_hit_amount_result, points::combat_hit_amount_args>(
                {species, amount},
                [this](const auto& a) {
                    return points::combat_hit_amount_result{base().hit_amount(a.species, a.amount)};
                },
                [](const auto& r) {
                    return r.amount < -0x8000 || r.amount > 0x7FFF
                               ? core::tr("lua_hooks.amount_not_32768_32767")
                               : "";
                })
            .amount;
    }

private:
    layer_ref layer_;
};

/// The names of what mining can come to, in the order of `survey::mine_result`.
constexpr std::string_view mining_words[] = {
    "mined", "not_in_view", "not_here", "no_pods", "not_minable", "no_deposit", "already_mined"};

class mine_override final : public hooks::mining_rules_forward {
public:
    mine_override(std::unique_ptr<mining_rules> next, layer_ref l)
        : mining_rules_forward(std::move(next)), layer_(std::move(l)) {}
    survey::mine_result mine(survey::mining_hold& hold, survey::mining_site& site,
                             trade::holdings* cargo) const override {
        static_assert(std::tuple_size_v<decltype(points::mining_mine_args::stock)> ==
                      survey::deposit_type_count);
        // (The function is told of the original games' five stocks; a game with other kinds of
        // deposit has the rules underneath.)
        if (hold.stock.size() != survey::deposit_type_count)
            return base().mine(hold, site, cargo);
        // (One count for each carried item of the game's list: the length of the hold's.)
        const trade::holdings none;
        const std::size_t carried = (cargo ? *cargo : none).resources.size();
        points::mining_mine_args args{site.deposit, hold.pods,       {},          {},
                                      site.in_view, site.is_current, site.minable};
        std::copy(hold.stock.begin(), hold.stock.end(), args.stock.begin());
        args.cargo.assign(carried, 0);
        if (cargo)
            std::copy(cargo->resources.begin(), cargo->resources.end(), args.cargo.begin());
        const auto cargo_wrong = [carried](const std::vector<int>& list) -> std::string {
            return list.size() == carried
                       ? ""
                       : core::tr("lua_hooks.cargo_must_list_counts", {std::to_string(carried)});
        };
        // (Where no deposit is chosen there is nowhere to put a mined one.)
        const bool chosen = site.deposit != survey::no_deposit;
        const auto write = [&](int deposit, int pods, const auto& stock, const auto& resources) {
            site.deposit = static_cast<std::uint8_t>(deposit);
            hold.pods = pods;
            hold.stock.assign(stock.begin(), stock.end());
            if (cargo)
                std::copy(resources.begin(), resources.end(), cargo->resources.begin());
        };
        const auto in_range = [](int deposit, int pods, const auto& stock) {
            return deposit >= 0 && deposit <= 0xFF && pods >= 0 && pods <= 0x7FFF &&
                   std::all_of(stock.begin(), stock.end(), [](int n) { return n >= 0; });
        };
        const auto answer = layer_->ask<points::mining_mine_result, points::mining_mine_args>(
            args,
            [&](const points::mining_mine_args& a) {
                survey::mining_hold given_hold{a.pods, {a.stock.begin(), a.stock.end()}};
                survey::mining_site given_site{
                    a.in_view,           a.is_current,
                    a.minable,           static_cast<std::uint8_t>(a.deposit),
                    site.yields_to_hold, site.yields_item};
                trade::holdings held = cargo ? *cargo : none;
                std::copy(a.cargo.begin(), a.cargo.end(), held.resources.begin());
                const auto came = base().mine(given_hold, given_site, cargo ? &held : nullptr);
                // (What the layer below did is done.)
                write(given_site.deposit, given_hold.pods, given_hold.stock, held.resources);
                points::mining_mine_result out{
                    std::string(mining_words[static_cast<std::size_t>(came)]),
                    given_site.deposit,
                    given_hold.pods,
                    {},
                    {}};
                std::copy(given_hold.stock.begin(), given_hold.stock.end(), out.stock.begin());
                out.cargo.assign(held.resources.begin(), held.resources.end());
                return out;
            },
            [&](const points::mining_mine_result& r) -> std::string {
                if (std::find(std::begin(mining_words), std::end(mining_words), r.result) ==
                    std::end(mining_words))
                    return core::tr("lua_hooks.result_not_one_mining_comes");
                if (r.result == mining_words[0] && !chosen)
                    return core::tr("lua_hooks.result_mined_where_no_deposit");
                if (const auto wrong = cargo_wrong(r.cargo); !wrong.empty())
                    return wrong;
                return in_range(r.deposit, r.pods, r.stock)
                           ? ""
                           : core::tr("lua_hooks.deposit_pods_stock_out_range");
            },
            [&](const points::mining_mine_args& a) -> std::string {
                if (const auto wrong = cargo_wrong(a.cargo); !wrong.empty())
                    return wrong;
                return in_range(a.deposit, a.pods, a.stock)
                           ? ""
                           : core::tr("lua_hooks.deposit_pods_stock_out_range");
            });
        write(answer.deposit, answer.pods, answer.stock, answer.cargo);
        return static_cast<survey::mine_result>(
            std::find(std::begin(mining_words), std::end(mining_words), answer.result) -
            std::begin(mining_words));
    }

private:
    layer_ref layer_;
};

/// The system at a place in the cluster's file (null: none).
entt::entity system_at(const entt::registry& world, int index) {
    for (const auto e : world.view<const star_system_info>())
        if (world.get<star_system_info>(e).index == index)
            return e;
    return entt::null;
}
int index_of(const entt::registry& world, entt::entity system) {
    const auto* const info =
        world.valid(system) ? world.try_get<star_system_info>(system) : nullptr;
    return info ? info->index : -1;
}

class ends_at_override final : public hooks::ending_rules_forward {
public:
    ends_at_override(std::unique_ptr<ending_rules> next, layer_ref l)
        : ending_rules_forward(std::move(next)), layer_(std::move(l)) {}
    bool ends_at(const entt::registry& world, entt::entity system) const override {
        const int index = index_of(world, system);
        return layer_
            ->ask<points::ending_ends_at_result, points::ending_ends_at_args>(
                {index},
                [&](const auto& a) {
                    return points::ending_ends_at_result{base().ends_at(
                        world, a.system == index ? system : system_at(world, a.system))};
                },
                {},
                [&](const auto& a) {
                    return a.system == index || system_at(world, a.system) != entt::null
                               ? ""
                               : core::tr("lua_hooks.there_no_such_system");
                })
            .ends;
    }

private:
    layer_ref layer_;
};

bool is_follow_up(const std::string& name) {
    return name.empty() || name == "trade" || name == "ending" ||
           name.starts_with("trade_special:");
}

class talk_action_override final : public hooks::talk_actions_forward {
public:
    talk_action_override(std::unique_ptr<talk_actions> next, layer_ref l)
        : talk_actions_forward(std::move(next)), layer_(std::move(l)) {}
    hooks::talk_result run(hooks::campaign_view& view, const hooks::talk_call& call) override {
        // What the layer beneath answered, when it was asked: the Lua answer has no room for the
        // arguments of the follow-up screen, so they come from here.
        std::optional<hooks::talk_result> lower;
        const auto answer = layer_->ask<points::talk_action_result, points::talk_action_args>(
            {call.species, call.name, call.arg},
            [&](const auto& a) {
                hooks::talk_call given = call;
                given.species = a.species;
                given.name = a.name;
                given.arg = a.arg;
                lower = base().run(view, given);
                return points::talk_action_result{lower->handled, lower->follow_up};
            },
            [](const auto& r) {
                return is_follow_up(r.follow_up) ? ""
                                                 : core::tr("lua_hooks.follow_up_not_trade_trade");
            },
            // (The game's actions work on the species that is spoken to.)
            [&](const auto& a) {
                return a.species == call.species ? ""
                                                 : core::tr("lua_hooks.species_not_one_spoken");
            });
        // An answer that agrees with the layer beneath keeps all of its fields; one that changes
        // the screen to follow starts with no arguments.
        if (lower && lower->handled == answer.handled && lower->follow_up == answer.follow_up)
            return *lower;
        return {answer.handled, answer.follow_up, {}};
    }

private:
    layer_ref layer_;
};

/// A mod's handling of one action of its own name (`ss.action`).
class talk_action_handler final : public hooks::talk_actions_forward {
public:
    talk_action_handler(std::unique_ptr<talk_actions> next, lua_mod& mod,
                        std::weak_ptr<const void> there, std::string name, int function)
        : talk_actions_forward(std::move(next)), mod_(mod), there_(std::move(there)),
          name_(std::move(name)), function_(function) {}
    hooks::talk_result run(hooks::campaign_view& view, const hooks::talk_call& call) override {
        if (call.name != name_ || there_.expired() || !mod_.active())
            return base().run(view, call);
        lua_State* const l = mod_.state();
        luaL_checkstack(l, 8, nullptr);
        lua_rawgeti(l, LUA_REGISTRYINDEX, function_);
        push_value(l, points::talk_action_args{call.species, call.name, call.arg});
        if (const auto called = mod_.call(1, 1); !called) {
            mod_.switch_off(called.error());
            return base().run(view, call);
        }
        points::talk_action_result answer;
        std::string why;
        // `{open = "<screen>"}` asks the flow to open a screen of the game's catalogue; the game
        // checks that it exists and can be made when it comes to it.
        bool opens = false;
        if (lua_istable(l, -1)) {
            lua_getfield(l, -1, "open");
            if (!lua_isnil(l, -1)) {
                opens = true;
                std::size_t size = 0;
                const char* const text =
                    lua_type(l, -1) == LUA_TSTRING ? lua_tolstring(l, -1, &size) : nullptr;
                const std::string_view screen =
                    text ? std::string_view(text, size) : std::string_view();
                // (Only the pages a conversation may hand over to.)
                static constexpr std::string_view allowed[] = {
                    "trade", "engine_room", "system_page", "status_page", "ship_view", "ending"};
                lua_getfield(l, -2, "follow_up");
                const bool mixed = !lua_isnil(l, -1);
                lua_pop(l, 1);
                lua_getfield(l, -2, "handled");
                const bool mixed_handled = !lua_isnil(l, -1);
                lua_pop(l, 1);
                if (mixed || mixed_handled)
                    why = core::tr("lua_hooks.open_may_not_given_handled");
                else if (std::ranges::find(allowed, screen) == std::end(allowed))
                    why = core::tr("lua_hooks.open_not_one_trade_engine");
                else {
                    answer.handled = true;
                    answer.follow_up = std::string(screen);
                }
            }
            lua_pop(l, 1);
        }
        if (opens) {
            // (answered above)
        } else if (!read_value(l, answer, why))
            why = core::tr("lua_hooks.answer", {why});
        else if (!is_follow_up(answer.follow_up))
            why = core::tr("lua_hooks.follow_up_not_trade_trade");
        lua_pop(l, 1);
        if (!why.empty()) {
            mod_.switch_off({mod_.id(),
                             starspeed::script::script_error_kind::runtime,
                             core::tr("lua_hooks.action", {name_, why}),
                             {}});
            return base().run(view, call);
        }
        return answer.handled ? hooks::talk_result{true, answer.follow_up, {}}
                              : base().run(view, call);
    }

private:
    lua_mod& mod_;
    std::weak_ptr<const void> there_;
    std::string name_;
    int function_;
};

/// A mod's answers for the lines of one name of its own (`ss.answers`).
class talk_answers_handler final : public hooks::talk_actions_forward {
public:
    talk_answers_handler(std::unique_ptr<talk_actions> next, lua_mod& mod,
                         std::weak_ptr<const void> there, std::string name, int function)
        : talk_actions_forward(std::move(next)), mod_(mod), there_(std::move(there)),
          name_(std::move(name)), function_(function) {}
    std::optional<std::vector<dialog::given_answer>>
    answers(hooks::campaign_view& view, const hooks::answers_call& call) override {
        if (call.asked != name_ || there_.expired() || !mod_.active())
            return base().answers(view, call);
        lua_State* const l = mod_.state();
        luaL_checkstack(l, 8, nullptr);
        lua_rawgeti(l, LUA_REGISTRYINDEX, function_);
        push_json(l, {{"species", call.species},
                      {"talk", call.name},
                      {"graph", call.graph},
                      {"state", call.state},
                      {"name", call.asked},
                      {"arg", call.arg}});
        if (const auto called = mod_.call(1, 1); !called) {
            mod_.switch_off(called.error());
            return std::vector<dialog::given_answer>();
        }
        std::string why;
        std::vector<dialog::given_answer> out;
        if (!lua_isnil(l, -1)) {
            if (const auto given = store_to_json(l, -1, false); !given) {
                why = given.error();
            } else if (auto read = dialog::read_answers(*given, name_); !read) {
                why = read.error().message;
            } else {
                out = std::move(*read);
            }
        }
        lua_pop(l, 1);
        if (!why.empty())
            mod_.switch_off({mod_.id(),
                             starspeed::script::script_error_kind::runtime,
                             core::tr("lua_hooks.answers", {name_, why}),
                             {}});
        return out;
    }

private:
    lua_mod& mod_;
    std::weak_ptr<const void> there_;
    std::string name_;
    int function_;
};

class talk_insert_override final : public hooks::talk_actions_forward {
public:
    talk_insert_override(std::unique_ptr<talk_actions> next, layer_ref l)
        : talk_actions_forward(std::move(next)), layer_(std::move(l)) {}
    std::function<std::string(int)> insert(hooks::campaign_view& view,
                                           hooks::species_number species) override {
        // (Asked of the layer below now, once, as the talk opens: it may draw as it is made.)
        auto below = base().insert(view, species);
        // (A talk with no word to insert keeps its text as it is.)
        if (!below)
            return below;
        return [layer = layer_, below = std::move(below), species](int node) {
            return layer
                ->template ask<points::talk_insert_result, points::talk_insert_args>(
                    {species, node},
                    [&](const points::talk_insert_args& a) {
                        return points::talk_insert_result{below(a.node)};
                    },
                    {},
                    [&](const points::talk_insert_args& a) {
                        return a.species == species ? ""
                                                    : core::tr("lua_hooks.species_not_one_spoken");
                    })
                .text;
        };
    }

private:
    layer_ref layer_;
};

class leg_flown_override final : public hooks::world_events_forward {
public:
    leg_flown_override(std::unique_ptr<world_events> next, layer_ref l)
        : world_events_forward(std::move(next)), layer_(std::move(l)) {}
    void leg_flown(hooks::campaign_view& view, int time) override {
        layer_->ask<points::nothing, points::world_leg_flown_args>(
            {time},
            [&](const auto& a) {
                base().leg_flown(view, a.time);
                return points::nothing{};
            },
            {},
            [](const auto& a) {
                return a.time < 0 || a.time > 0x7FFF ? core::tr("lua_hooks.time_not_0_32767") : "";
            });
    }

private:
    layer_ref layer_;
};

class arrived_override final : public hooks::world_events_forward {
public:
    arrived_override(std::unique_ptr<world_events> next, layer_ref l)
        : world_events_forward(std::move(next)), layer_(std::move(l)) {}
    void arrived(hooks::campaign_view& view, entt::entity system) override {
        const int index = index_of(view.world(), system);
        layer_->ask<points::nothing, points::world_arrived_args>(
            {index},
            [&](const auto& a) {
                base().arrived(view,
                               a.system == index ? system : system_at(view.world(), a.system));
                return points::nothing{};
            },
            {},
            [&](const auto& a) {
                return a.system == index || system_at(view.world(), a.system) != entt::null
                           ? ""
                           : core::tr("lua_hooks.there_no_such_system");
            });
    }

private:
    layer_ref layer_;
};

class fight_won_override final : public hooks::world_events_forward {
public:
    fight_won_override(std::unique_ptr<world_events> next, layer_ref l,
                       const hooks::game_data* data)
        : world_events_forward(std::move(next)), layer_(std::move(l)), data_(data) {}
    bool fight_won(hooks::campaign_view& view, hooks::species_number species, int level) override {
        return layer_
            ->ask<points::world_fight_won_result, points::world_fight_won_args>(
                {species, level},
                [&](const auto& a) {
                    return points::world_fight_won_result{
                        base().fight_won(view, a.species, a.level)};
                },
                {},
                [&](const auto& a) -> std::string {
                    if (a.species != species && !is_known(data_, a.species))
                        return core::tr("lua_hooks.species_not_one_games_aliens");
                    return a.level == level || (a.level >= 0 && a.level <= 3)
                               ? ""
                               : core::tr("lua_hooks.level_not_0_3");
                })
            .mend;
    }

private:
    layer_ref layer_;
    const hooks::game_data* data_;
};

class take_stock_override final : public hooks::species_rules_forward {
public:
    take_stock_override(std::unique_ptr<species_rules> next, layer_ref l)
        : species_rules_forward(std::move(next)), layer_(std::move(l)) {}
    void take_stock(hooks::campaign_view& view, hooks::variable_map& vars) override {
        layer_->ask<points::nothing, points::nothing>({}, [&](const auto&) {
            base().take_stock(view, vars);
            return points::nothing{};
        });
    }

private:
    layer_ref layer_;
};

class settle_tally_override final : public hooks::species_rules_forward {
public:
    settle_tally_override(std::unique_ptr<species_rules> next, layer_ref l,
                          const hooks::game_data* data)
        : species_rules_forward(std::move(next)), layer_(std::move(l)), data_(data) {}
    void settle_tally(hooks::campaign_view& view, hooks::variable_map& vars,
                      hooks::species_number species) override {
        layer_->ask<points::nothing, points::species_settle_tally_args>(
            {species},
            [&](const auto& a) {
                base().settle_tally(view, vars, a.species);
                return points::nothing{};
            },
            {},
            [&](const auto& a) {
                return a.species == species || is_known(data_, a.species)
                           ? ""
                           : core::tr("lua_hooks.species_not_one_games_aliens");
            });
    }

private:
    layer_ref layer_;
    const hooks::game_data* data_;
};

} // namespace

void lay_action(hooks::mod_host& host, lua_mod& mod, std::weak_ptr<const void> there,
                std::string name, int function) {
    lua_State* const l = mod.state();
    lua_pushvalue(l, function);
    host.decorate<talk_action_handler, hooks::talk_actions>(
        std::ref(mod), std::move(there), std::move(name), luaL_ref(l, LUA_REGISTRYINDEX));
}

void lay_answers(hooks::mod_host& host, lua_mod& mod, std::weak_ptr<const void> there,
                 std::string name, int function) {
    lua_State* const l = mod.state();
    lua_pushvalue(l, function);
    host.decorate<talk_answers_handler, hooks::talk_actions>(
        std::ref(mod), std::move(there), std::move(name), luaL_ref(l, LUA_REGISTRYINDEX));
}

namespace {

using using_layer = void (*)(hooks::mod_host&, layer_ref, const hooks::game_data*);

template <class Override, class Rules>
void plain(hooks::mod_host& host, layer_ref of, const hooks::game_data*) {
    host.decorate<Override, Rules>(std::move(of));
}
/// For the overrides that also look things up in the game's data.
template <class Override, class Rules>
void with_data(hooks::mod_host& host, layer_ref of, const hooks::game_data* data) {
    host.decorate<Override, Rules>(std::move(of), data);
}

struct rule_name {
    std::string_view name;
    using_layer lay;
};
constexpr rule_name rules[] = {
    {"travel.fuel_for", &plain<fuel_override, hooks::travel_rules>},
    {"travel.legs", &plain<legs_override, hooks::travel_rules>},
    {"travel.roll_encounter", &with_data<encounter_override, hooks::travel_rules>},
    {"travel.attacks", &plain<attacks_override, hooks::travel_rules>},
    {"travel.answers_hail", &plain<hail_override, hooks::travel_rules>},
    {"travel.meeting_seconds", &plain<seconds_override, hooks::travel_rules>},
    {"trade.prices", &plain<prices_override, hooks::trade_rules>},
    {"trade.acceptable", &plain<acceptable_override, hooks::trade_rules>},
    {"trade.refuse", &with_data<refuse_override, hooks::trade_rules>},
    {"combat.damage_unit", &plain<damage_unit_override, hooks::combat_rules>},
    {"combat.hit_amount", &plain<hit_amount_override, hooks::combat_rules>},
    {"mining.mine", &plain<mine_override, hooks::mining_rules>},
    {"ending.ends_at", &plain<ends_at_override, hooks::ending_rules>},
    {"talk.action", &plain<talk_action_override, hooks::talk_actions>},
    {"talk.insert", &plain<talk_insert_override, hooks::talk_actions>},
    {"world.leg_flown", &plain<leg_flown_override, hooks::world_events>},
    {"world.arrived", &plain<arrived_override, hooks::world_events>},
    {"world.fight_won", &with_data<fight_won_override, hooks::world_events>},
    {"species.take_stock", &plain<take_stock_override, hooks::species_rules>},
    {"species.settle_tally", &with_data<settle_tally_override, hooks::species_rules>},
};

} // namespace

std::vector<std::string_view> override_names() {
    std::vector<std::string_view> names;
    for (const auto& rule : rules)
        names.push_back(rule.name);
    return names;
}

bool lay_override(hooks::mod_host& host, lua_mod& mod, std::weak_ptr<const void> there,
                  const hooks::game_data* data, std::string_view hook, int function) {
    for (const auto& rule : rules) {
        if (rule.name != hook)
            continue;
        lua_State* const l = mod.state();
        lua_pushvalue(l, function);
        rule.lay(host, layer::make(mod, std::move(there), hook, luaL_ref(l, LUA_REGISTRYINDEX)),
                 data);
        return true;
    }
    return false;
}

} // namespace starspeed::games::script
