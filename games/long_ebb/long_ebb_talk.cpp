#include "games/long_ebb/long_ebb_talk.h"

#include "games/common/combat/ship_shape.h"
#include "games/common/hooks/campaign_view.h"
#include "games/common/hooks/game_data.h"
#include "games/common/hooks/species_layout.h"
#include "games/common/trade/item_table.h"
#include "games/common/trade/trade_components.h"
#include "games/common/world/components.h"
#include "games/long_ebb/long_ebb_story.h"

#include <algorithm>
#include <cstdint>
#include <entt/entt.hpp>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::long_ebb {

namespace {

using hooks::variable_map;

/// The standing every talk keeps a species' grievance within, and the last day.
constexpr int last_day = 40;

/// The player's entity (null in a world with none).
entt::entity player_of(entt::registry& world) {
    for (const auto e : world.view<player_tag>())
        return e;
    return entt::null;
}

/// `text` cut at each ':'.
std::vector<std::string> pieces(std::string_view text) {
    std::vector<std::string> out;
    std::size_t from = 0;
    while (true) {
        const auto at = text.find(':', from);
        out.emplace_back(text.substr(from, at == std::string_view::npos ? at : at - from));
        if (at == std::string_view::npos)
            return out;
        from = at + 1;
    }
}

/// A whole number from `text` (a count or a species); nothing if it is not one.
std::optional<int> number_of(const std::string& text) {
    if (text.empty() || text.size() > 6 ||
        !std::ranges::all_of(text, [](char c) { return c >= '0' && c <= '9'; }))
        return std::nullopt;
    return std::stoi(text);
}

/// What the tug holds of an item: the hold's count, and what is fitted in its sockets.
int fitted_of(const combat::declared_ship* ship, int item) {
    int found = 0;
    if (ship)
        for (const auto& bay : ship->bays)
            for (const auto& socket : bay)
                if (socket.part == item)
                    ++found;
    return found;
}

/// What the tug has of an item that works: the fitted parts that are not knocked out (a loose one
/// is not counted, nor one that was hit).
int working_of(const combat::declared_ship* ship, int item) {
    int found = 0;
    if (ship)
        for (const auto& bay : ship->bays)
            for (const auto& socket : bay)
                if (socket.part == item && socket.working)
                    ++found;
    return found;
}

/// Keeps the engine room's spares of a part in step with what the hold counts of it (the hold's
/// count is the one store of loose parts).
void keep_spares(hooks::campaign_view& view, int item) {
    auto* const ship = view.player_model().declared();
    if (!ship || !view.data().items->valid(item) ||
        view.data().items->at(item).kind != trade::item_kind::fitted ||
        static_cast<std::size_t>(item) >= ship->spares.size())
        return;
    ship->spares[static_cast<std::size_t>(item)] =
        std::clamp(static_cast<int>(view.cargo().count(item)), 0, combat::ship_shape::most_count);
}

/// Makes afresh the variables of what the tug holds: `have.<item>` for every item (fitted and loose
/// together), `have.working.<item>` for the fitted parts of it that work, `have.giveable.<item>`
/// for how many of it can go (as `take_from_tug` takes them: the loose ones first, then fitted
/// ones, of which any may be a working one) and leave one that works, `have.spares` for the loose
/// parts of the ship's sockets, and the day.
void fill_have(hooks::campaign_view& view, variable_map& vars) {
    const auto& items = *view.data().items;
    const auto* const ship = view.player_model().declared();
    for (int i = 0; i < static_cast<int>(items.size()); ++i) {
        if (items.is_tank(i))
            continue;
        vars["have." + items.at(i).id] = view.cargo().count(i) + fitted_of(ship, i);
        const auto working = working_of(ship, i);
        vars["have.working." + items.at(i).id] = working;
        vars["have.giveable." + items.at(i).id] =
            working >= 1 ? std::max(view.cargo().count(i), 0) + working - 1 : 0;
    }
    std::int64_t spares = 0;
    if (ship && ship->layout)
        for (const int part : ship->layout->parts)
            spares += view.cargo().count(part);
    vars["have.spares"] = spares;
    const auto day = vars.find(day_variable);
    vars["ebb.day"] = std::clamp<std::int64_t>(day == vars.end() ? 0 : day->second, 0, last_day);
}

/// Takes up to `count` of an item from the tug, the hold's first and then the fitted ones; how
/// many were taken.
int take_from_tug(hooks::campaign_view& view, int item, int count) {
    auto& cargo = view.cargo();
    int taken = std::min<int>(count, std::max<int>(cargo.count(item), 0));
    if (taken > 0) {
        cargo.add(item, -taken);
        keep_spares(view, item);
    }
    if (auto* const ship = view.player_model().declared(); ship && taken < count) {
        for (int bay = 0; bay < ship->bay_count() && taken < count; ++bay)
            for (int socket = 0;
                 socket < static_cast<int>(ship->bays[static_cast<std::size_t>(bay)].size()) &&
                 taken < count;
                 ++socket)
                if (ship->bays[static_cast<std::size_t>(bay)][static_cast<std::size_t>(socket)]
                        .part == item) {
                    view.player_model().take(bay, socket);
                    ++taken;
                }
    }
    return taken;
}

/// What a species values a part at: what the Sesh pay for it, else what they ask, else the dearest
/// there is.
int value_of(hooks::campaign_view& view, int item) {
    const auto row = view.data().prices.find("sesh");
    if (row == view.data().prices.end() ||
        static_cast<std::size_t>(item) >= row->second.buys.size())
        return std::numeric_limits<int>::max();
    if (row->second.buys[static_cast<std::size_t>(item)] > 0)
        return row->second.buys[static_cast<std::size_t>(item)];
    if (row->second.sells[static_cast<std::size_t>(item)] > 0)
        return row->second.sells[static_cast<std::size_t>(item)];
    return std::numeric_limits<int>::max();
}

/// The Warden sends the Gunner aboard, once in a run, at the first visit to Harbour (a game saved
/// before there was one gets it at its next visit). A tug that has one already gets no other.
void give_gunner(hooks::campaign_view& view) {
    auto& vars = view.vars();
    const std::string given(story::gunner_given_variable);
    const int item = view.data().items->find(std::string(story::gunner_item));
    if (item < 0 || (vars.contains(given) && vars[given] != 0))
        return;
    vars[given] = 1;
    if (view.cargo().count(item) + fitted_of(view.player_model().declared(), item) > 0)
        return;
    view.cargo().add(item, 1);
    keep_spares(view, item);
}

/// Where a talk is: `ebb.place` (0 for a fleet met on a journey, else the system's number plus
/// one), `ebb.drowned` (whether that system has drowned) and `ebb.day`; and the variables of what
/// the tug holds. A system is where the talk is when the tug is at it and its people are the ones
/// spoken to.
void where(hooks::campaign_view& view, variable_map& vars, int species) {
    story::reconcile(view);
    int place = 0, drowned = 0;
    const auto meeting = vars.find(meeting_variable);
    const auto player = player_of(view.world());
    if ((meeting == vars.end() || meeting->second == 0) && player != entt::null) {
        if (const auto* const at = view.world().try_get<location>(player);
            at && at->system != entt::null && view.world().valid(at->system)) {
            if (const auto* const info = view.world().try_get<star_system_info>(at->system);
                info && info->species == species) {
                place = info->index + 1;
                if (const auto* const fields = view.world().try_get<system_fields>(at->system)) {
                    const auto found = fields->values.find("drowned");
                    drowned = found != fields->values.end() && found->second != 0 ? 1 : 0;
                }
            }
        }
    }
    vars["ebb.place"] = place;
    vars["ebb.drowned"] = drowned;
    // (The Warden's own place is Harbour.)
    if (species == story::warden && place != 0)
        give_gunner(view);
    fill_have(view, vars);
}

/// Marks the species spoken to as met and keeps its grievance within its field's range.
void settle(hooks::campaign_view& view, variable_map& vars, int species) {
    vars[hooks::species_layout::named(species, "met")] = 1;
    const auto standing = hooks::species_layout::named(species, "standing");
    if (const auto found = vars.find(standing); found != vars.end())
        found->second = view.data().layout.clamped("standing", static_cast<int>(found->second));
}

/// What `ebb:give:<item>:<count>` and `ebb:gift:<item>:<count>` name: the item's number and the
/// count, or nothing if the game has no such item or the count is not one.
struct stack {
    int item = -1;
    int count = 0;
};
std::optional<stack> stack_of(hooks::campaign_view& view, const std::vector<std::string>& parts) {
    if (parts.size() != 3)
        return std::nullopt;
    const auto count = number_of(parts[2]);
    const int item = view.data().items->find(parts[1]);
    if (!count || item < 0 || view.data().items->is_tank(item))
        return std::nullopt;
    return stack{item, *count};
}

/// The conversations' actions.
class ebb_talk_actions final : public hooks::talk_actions {
public:
    hooks::talk_result run(hooks::campaign_view& view, const hooks::talk_call& call) override {
        hooks::talk_result result;
        if (call.name == "trade") {
            result.handled = true;
            result.follow_up = "trade";
        } else if (call.name == "trade_special" && !call.arg.empty()) {
            result.handled = true;
            result.follow_up = "trade_special:" + call.arg;
        } else if (call.name == "ending") {
            // (The run ends: the loans go to the Warden, or a people is asked to take the ark in.)
            story::end_by_talk(view);
            result.handled = true;
            result.follow_up = "ending";
        } else if (call.name == "ebb" && call.vars) {
            result.handled = ebb_action(view, call);
        }
        return result;
    }
    void opened(hooks::campaign_view&, hooks::species_number) override {}
    std::function<std::string(int)> insert(hooks::campaign_view&, hooks::species_number) override {
        return {};
    }
    void refresh(hooks::campaign_view& view, variable_map& vars) override {
        story::reconcile(view);
        fill_have(view, vars);
    }

private:
    /// One of the game's own actions; false if it is none of them (or is asked for wrongly).
    static bool ebb_action(hooks::campaign_view& view, const hooks::talk_call& call) {
        auto& vars = *call.vars;
        const auto parts = pieces(call.arg);
        const std::string& what = parts.front();
        const int species = call.species;
        if (what == "where" && parts.size() == 1) {
            where(view, vars, species);
        } else if (what == "settle" && parts.size() == 1) {
            settle(view, vars, species);
        } else if (what == "give") {
            const auto asked = stack_of(view, parts);
            if (!asked)
                return false;
            take_from_tug(view, asked->item, asked->count);
            fill_have(view, vars);
        } else if (what == "gift") {
            const auto asked = stack_of(view, parts);
            if (!asked)
                return false;
            // (A loan is lent once: a gift of one the tug already holds, in the hold or fitted, is
            // not made again, so a second route to it, an oath and a bounty, does not double it.)
            const auto& id = view.data().items->at(asked->item).id;
            const bool held = view.cargo().count(asked->item) +
                                  fitted_of(view.player_model().declared(), asked->item) >=
                              1;
            if (!(held && !story::loan_of(id).empty())) {
                view.cargo().add(asked->item, asked->count);
                keep_spares(view, asked->item);
                if (asked->count > 0)
                    story::note_loan(view, id);
            }
            fill_have(view, vars);
        } else if (what == "treaty" && parts.size() == 3) {
            const auto who = number_of(parts[1]), made = number_of(parts[2]);
            if (!who || !made || *made > 1 || !view.data().layout.is_alien(*who))
                return false;
            vars[hooks::species_layout::named(*who, "treaty")] = *made;
        } else if (what == "toll_part" && parts.size() == 1) {
            toll_part(view);
            fill_have(view, vars);
        } else if (what == "refuel" && parts.size() == 1) {
            const auto player = player_of(view.world());
            if (player == entt::null)
                return false;
            auto& cargo = view.world().get_or_emplace<trade::ship_cargo>(player);
            cargo.fuel = std::max<std::int32_t>(cargo.fuel, view.data().numbers.tank);
        } else if (what == "attack" && parts.size() == 1) {
            vars["hostile"] = 2;
        } else if (what == "peace" && parts.size() == 1) {
            vars["hostile"] = 0;
        } else {
            return false;
        }
        return true;
    }

    /// One loose part of the kind the Sesh value least goes (none, if the tug has none loose).
    static void toll_part(hooks::campaign_view& view) {
        const auto* const ship = view.player_model().declared();
        if (!ship || !ship->layout)
            return;
        int cheapest = -1;
        for (const int part : ship->layout->parts)
            if (view.cargo().count(part) > 0 &&
                (cheapest < 0 || value_of(view, part) < value_of(view, cheapest)))
                cheapest = part;
        if (cheapest >= 0)
            take_from_tug(view, cheapest, 1);
    }
};

} // namespace

std::unique_ptr<hooks::talk_actions> make_talk_actions() {
    return std::make_unique<ebb_talk_actions>();
}

} // namespace starspeed::games::long_ebb
