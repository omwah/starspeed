// What the campaign tells by comparing what is with what it last told: the ship's parts, the hold,
// the species' standings and the systems' fields. Each change is told once: by the cause that made
// it, where the cause tells (a trade, mining, the engine room, a talk...), or else as the tick's
// screens settle.
#include "games/common/campaign/game_internal.h"
#include "games/common/hooks/tick_settling.h"

namespace starspeed::games::common {

namespace {

/// The fields a conversation may set on a system (`system.<n>.<field>`), as `system_changed` names
/// them, in the order they are told.
constexpr std::string_view conversation_fields[] = {"species",  "color", "visited",
                                                    "surveyed", "taken", "kind"};

std::int64_t conversation_field(const star_system_info& info, std::size_t field) {
    switch (field) {
    case 0:
        return info.species;
    case 1:
        return info.header_fields[2];
    case 2:
        return info.trailer[1];
    case 3:
        return info.trailer[2];
    case 4:
        return info.trailer[3];
    default:
        return info.trailer[5];
    }
}

} // namespace

void campaign::use_events(ext::event_bus& events) {
    if (events_)
        events_->unsubscribe<hooks::tick_settling>(settling_token_);
    events_ = &events;
    settling_token_ = events.subscribe<hooks::tick_settling>(
        [this](hooks::tick_settling&) { tell_compared("game"); });
}

campaign::~campaign() {
    if (events_)
        events_->unsubscribe<hooks::tick_settling>(settling_token_);
}

void campaign::tell_compared(std::string_view why) {
    if (!events_)
        return;
    const bool parts_heard =
        events_->heard<hooks::part_fitted>() || events_->heard<hooks::part_removed>();
    const bool hold_heard = events_->heard<hooks::hold_changed>();
    const bool standings_heard = events_->heard<hooks::standing_changed>();
    const bool systems_heard = events_->heard<hooks::system_changed>();
    if (!parts_heard && !hold_heard && !standings_heard && !systems_heard) {
        compared_.taken = false; // (taken afresh, untold, once someone listens)
        return;
    }
    const auto players = world_.view<player_tag, variables>();
    if (players.begin() == players.end()) {
        compared_.taken = false;
        return;
    }
    const auto player = *players.begin();
    compared now;
    now.taken = true;
    now.cluster = current_cluster_;
    // The ship's parts, as `ss.ship.socket` reads them.
    if (has_subsystem(subsystem_names::ship))
        if (const auto* const ship = ships().player_model()->declared(); ship && ship->layout) {
            const auto& layout = *ship->layout;
            for (std::size_t b = 0; b < layout.bays.size() && b < ship->bays.size(); ++b) {
                now.bays.push_back(layout.bays[b].name);
                auto& bay = now.parts.emplace_back();
                for (const auto& socket : ship->bays[b])
                    bay.push_back(socket.part >= 0 && static_cast<std::size_t>(socket.part) <
                                                          layout.item_ids.size()
                                      ? layout.item_ids[static_cast<std::size_t>(socket.part)]
                                      : std::string());
            }
        }
    // The hold, as `ss.hold.count` reads it.
    if (!has_subsystem(subsystem_names::trade)) {
        // (The loose parts alone, which the ship keeps itself.)
        now.items = data().items;
        for (int i = 0; now.items && now.items->valid(i); ++i)
            now.hold.push_back(ship_spares_of(i).value_or(0));
    } else if (const auto* const cargo = world_.try_get<trade::ship_cargo>(player)) {
        now.items = cargo->goods.shared_items();
        for (std::size_t i = 0; i < cargo->goods.items().size(); ++i)
            now.hold.push_back(cargo->goods.count(static_cast<int>(i)));
    }
    // The standings.
    const auto& vars = world_.get<variables>(player).values;
    if (const auto* const standing = data().layout.field("standing")) {
        const bool same_names = compared_.taken && compared_.cluster == now.cluster &&
                                !compared_.standing_names.empty();
        if (same_names)
            now.standing_names = compared_.standing_names;
        else
            for (int s = data().layout.first_alien; s <= data().layout.last_species(); ++s)
                now.standing_names.push_back(data().layout.variable(s, standing->offset));
        for (const auto& name : now.standing_names) {
            const auto at = vars.find(name);
            now.standings.push_back(at == vars.end() ? 0 : at->second);
        }
    }
    // The systems' fields: those a conversation may set, then the game's own.
    const auto& declared = data().systems.fields;
    for (const auto e : systems_in_file_order(world_)) {
        const auto& info = world_.get<star_system_info>(e);
        now.system_numbers.push_back(info.index);
        auto& fields = now.systems.emplace_back();
        for (std::size_t f = 0; f < std::size(conversation_fields); ++f)
            fields.push_back(conversation_field(info, f));
        const auto* const own = world_.try_get<system_fields>(e);
        for (const auto& field : declared) {
            std::int64_t value = 0;
            if (own)
                if (const auto at = own->values.find(field.name); at != own->values.end())
                    value = at->second;
            fields.push_back(value);
        }
    }
    auto was = std::exchange(compared_, std::move(now));
    // (Nothing is told of what a game starts or is loaded with, nor while one is loaded; and a
    // list that is not the one compared with is only taken.)
    if (!was.taken || untold_ || was.cluster != compared_.cluster)
        return;
    const auto& is = compared_;
    if (parts_heard && was.bays == is.bays) {
        for (std::size_t b = 0; b < is.parts.size(); ++b)
            for (std::size_t s = 0; s < is.parts[b].size() && s < was.parts[b].size(); ++s) {
                const auto& before = was.parts[b][s];
                const auto& after = is.parts[b][s];
                if (before == after)
                    continue;
                if (!before.empty())
                    publish(hooks::part_removed{is.bays[b], static_cast<int>(s) + 1, before});
                if (!after.empty())
                    publish(hooks::part_fitted{is.bays[b], static_cast<int>(s) + 1, after});
            }
    }
    if (hold_heard && was.items && is.items && *was.items == *is.items)
        for (std::size_t i = 0; i < is.hold.size() && i < was.hold.size(); ++i)
            if (is.hold[i] != was.hold[i])
                publish(hooks::hold_changed{is.items->at(static_cast<int>(i)).id,
                                            is.hold[i] - was.hold[i], why});
    if (standings_heard && was.standing_names == is.standing_names)
        for (std::size_t k = 0; k < is.standings.size(); ++k)
            if (is.standings[k] != was.standings[k])
                publish(hooks::standing_changed{data().layout.first_alien + static_cast<int>(k),
                                                was.standings[k], is.standings[k]});
    if (systems_heard && was.system_numbers == is.system_numbers)
        for (std::size_t n = 0; n < is.systems.size(); ++n)
            for (std::size_t f = 0; f < is.systems[n].size() && f < was.systems[n].size(); ++f) {
                if (is.systems[n][f] == was.systems[n][f])
                    continue;
                const bool own = f >= std::size(conversation_fields);
                publish(hooks::system_changed{
                    is.system_numbers[n],
                    own ? declared[f - std::size(conversation_fields)].name
                        : std::string(conversation_fields[f]),
                    own, was.systems[n][f], is.systems[n][f]});
            }
}

void campaign::tell_base_beaten() {
    if (auto beaten = std::exchange(beaten_untold_, std::nullopt))
        publish(*beaten);
}

void campaign::tell_mining_failed(entt::entity system, survey::mine_result result) {
    if (result == survey::mine_result::mined)
        return;
    publish(hooks::mining_failed{system_number(system), survey::mine_result_word(result)});
    tell_compared("mined"); // (a game's mining rule may spend what it likes)
}

} // namespace starspeed::games::common
