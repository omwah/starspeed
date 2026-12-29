// Where a new game starts, as a game's `rules/new_game.json` says it, and the campaign's part of
// it: the places made one after another.
#include "games/common/hooks/new_game.h"

#include "core/words.h"
#include "games/common/campaign/campaign.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/campaign/game_internal.h"
#include "games/common/world/components.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <utility>

namespace starspeed::games::hooks {

namespace {

constexpr std::array<std::pair<std::string_view, new_game_place::kind>, 5> kinds{{
    {"room", new_game_place::kind::room},
    {"scene3d", new_game_place::kind::scene3d},
    {"sequence", new_game_place::kind::sequence},
    {"screen", new_game_place::kind::screen},
    {"page", new_game_place::kind::page},
}};

constexpr const char* example = "new_game.example";

/// Whether a name is plain: 1 to 64 of letters, digits, '_' and '-'.
bool plain(const std::string& name) {
    return !name.empty() && name.size() <= 64 && std::ranges::all_of(name, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
               c == '_' || c == '-';
    });
}

[[noreturn]] void refuse(const std::string& where, const std::string& what) {
    throw std::runtime_error(where + " " + what);
}

std::string name_at(const nlohmann::json& from, const std::string& key, const std::string& where) {
    const auto& value = from.at(key);
    if (!value.is_string() || !plain(value.get<std::string>()))
        refuse(where, core::tr("new_game.has_not_name_name_1", {key}));
    return value.get<std::string>();
}

new_game_place place_at(const nlohmann::json& from, const std::string& where) {
    if (!from.is_object())
        refuse(where, core::tr("new_game.must_object_names_place", {core::tr(example)}));
    new_game_place out;
    int given = 0;
    for (const auto& [key, what] : kinds)
        if (from.contains(key)) {
            ++given;
            out.what = what;
        }
    if (given != 1)
        refuse(where, core::tr("new_game.must_name_one_place_one",
                               {std::string(given == 0 ? core::tr("new_game.none")
                                                       : core::tr("new_game.several")),
                                core::tr(example)}));
    const std::string key(key_of(out.what));
    out.name = name_at(from, key, where);
    const bool room = out.what == new_game_place::kind::room;
    const bool played = room || out.what == new_game_place::kind::scene3d;
    const bool screen = out.what == new_game_place::kind::screen;
    for (const auto& [name, value] : from.items()) {
        if (name == key || (name == "entry" && room) || (name == "arguments" && played) ||
            (name == "with" && screen))
            continue;
        refuse(where, core::tr("new_game.has_key_which",
                               {key, name.substr(0, 40),
                                (room     ? core::tr("new_game.room_does_not_take_room")
                                 : played ? core::tr("new_game.3d_scene_does_not_take")
                                 : screen ? core::tr("new_game.screen_does_not_take_screen")
                                          : core::tr("new_game.does_not_take_takes_no")),
                                (screen ? core::tr("new_game.screen_talk_species_3")
                                        : core::tr("new_game.for_example", {key, out.name}))}));
    }
    if (from.contains("entry"))
        out.entry = name_at(from, "entry", where);
    if (const auto given_with = from.find("arguments"); given_with != from.end()) {
        if (!given_with->is_object() || given_with->dump().size() > 4096)
            refuse(where, core::tr("new_game.has_arguments_not_object_most"));
        out.arguments = given_with->dump();
    }
    if (const auto with = from.find("with"); with != from.end()) {
        if (!with->is_object() || with->size() > 16)
            refuse(where, core::tr("new_game.has_not_object_most_16"));
        // (Walked by iterator: GCC 15 at -O2 takes items() here to read a value that was never
        // set.)
        for (auto entry = with->begin(); entry != with->end(); ++entry) {
            const std::string& name = entry.key();
            const auto& value = entry.value();
            if (plain(name) && value.is_number_integer() && value.get<long long>() >= -32768 &&
                value.get<long long>() <= 32767)
                out.numbers[name] = value.get<int>();
            else if (plain(name) && value.is_string() && value.get<std::string>().size() <= 64)
                out.texts[name] = value.get<std::string>();
            else
                refuse(where,
                       core::tr("new_game.has_entry_neither_whole_number", {name.substr(0, 40)}));
        }
    }
    return out;
}

} // namespace

std::string_view key_of(new_game_place::kind what) {
    return std::ranges::find(kinds, what,
                             &std::pair<std::string_view, new_game_place::kind>::second)
        ->first;
}

void read_new_game(const nlohmann::json& file, new_game_start& out) {
    if (!file.is_object())
        refuse(core::tr("new_game.file"),
               core::tr("new_game.must_object_starts", {core::tr(example)}));
    for (const auto& [key, value] : file.items())
        if (key != "starts" && key != "system")
            refuse(core::tr("new_game.file"), core::tr("new_game.has_key_which_does_not",
                                                       {key.substr(0, 40), core::tr(example)}));
    if (!file.contains("starts"))
        refuse(core::tr("new_game.file"),
               core::tr("new_game.does_not_say_where_new", {core::tr(example)}));
    new_game_start read;
    const auto& starts = file.at("starts");
    if (starts.is_array()) {
        if (starts.empty() || starts.size() > new_game_start::most_places)
            refuse("'starts'",
                   core::tr("new_game.list_places_one_place_list",
                            {std::to_string(starts.size()),
                             std::to_string(new_game_start::most_places), core::tr(example)}));
        for (std::size_t i = 0; i < starts.size(); ++i)
            read.places.push_back(
                place_at(starts[i], core::tr("new_game.starts_place", {std::to_string(i + 1)})));
    } else {
        read.places.push_back(place_at(starts, "'starts'"));
    }
    if (const auto system = file.find("system"); system != file.end()) {
        if (!system->is_string() || system->get<std::string>().empty() ||
            system->get<std::string>().size() > 64)
            refuse("'system'", core::tr("new_game.must_name_system_cluster_system"));
        read.system = system->get<std::string>();
    }
    out = std::move(read);
}

} // namespace starspeed::games::hooks

namespace starspeed::games::common {

core::result<void> campaign::judge_new_game() const {
    const auto bad = [](const std::string& why) {
        return core::fail(core::errc::invalid, std::string(new_game_file) + ": " + why);
    };
    const auto names = screen_names();
    for (const auto& place : data().new_game.places) {
        if (place.what != hooks::new_game_place::kind::screen)
            continue; // (a room, a scene, a sequence and a page are the front end's to know)
        if (std::ranges::find(names, place.name) == names.end())
            return bad(core::tr("new_game.new_game_starts_screen_game", {place.name}));
        if (const auto owner = screen_left_out_by(place.name); !owner.empty())
            return bad(core::tr("new_game.new_game_starts_screen_which",
                                {place.name, std::string(owner)}));
    }
    return {};
}

std::unique_ptr<ui::screen> campaign::make_new_game_place(std::size_t index, std::string& why) {
    const auto& places = data().new_game.places;
    if (index >= places.size()) {
        why = core::tr("new_game.there_no_such_place");
        return nullptr;
    }
    const auto& place = places[index];
    using kind = hooks::new_game_place::kind;
    switch (place.what) {
    case kind::room:
        // (The last place has nothing under it: the player is kept in the game.)
        return make_room(place.name, place.arguments, why,
                         {place.entry, 0, nullptr, false, {}, index + 1 == places.size()});
    case kind::scene3d:
        return make_scene3d(place.name, place.arguments, why);
    case kind::screen: {
        hooks::flow_step step;
        step.screen = place.name;
        step.args.numbers = place.numbers;
        step.args.texts = place.texts;
        step.args.system = ship_system();
        auto made = screen_of_step(step, why);
        return place.name == "chart" ? chart_with_file_keys(std::move(made)) : std::move(made);
    }
    case kind::sequence:
    case kind::page:
        if (front_places_)
            return front_places_(place, why);
        why = core::tr("new_game.program_has_no_menus_sequences");
        return nullptr;
    }
    return nullptr;
}

std::unique_ptr<ui::screen> campaign::new_game_places_from(std::size_t index) {
    const auto& places = data().new_game.places;
    for (; index < places.size(); ++index) {
        std::string why;
        auto made = make_new_game_place(index, why);
        if (!made) {
            // (The next place opens in its stead.)
            std::fputs(
                core::tr("new_game.new_game_starts_cannot_opened",
                         {std::string(new_game_file),
                          std::string(hooks::key_of(places[index].what)), places[index].name, why})
                    .c_str(),
                stderr);
            continue;
        }
        if (index + 1 == places.size())
            return made;
        return std::make_unique<detail::then_screen>(
            std::move(made), [this, index] { return new_game_places_from(index + 1); });
    }
    return nullptr;
}

std::unique_ptr<ui::screen> campaign::start_of_new_game() {
    if (data().new_game.places.empty())
        return nullptr;
    // (The ship is at a system from the start, as where a game's flow says where it starts.)
    travelling().ship_adrift() = false;
    if (const auto& name = data().new_game.system; !name.empty()) {
        const auto number = system_number_called(name);
        const auto system = number ? system_numbered(world_, *number) : entt::null;
        if (system == entt::null)
            std::fputs(
                core::tr("new_game.system_names_cluster_has_no", {std::string(new_game_file), name})
                    .c_str(),
                stderr);
        else
            for (const auto p : world_.view<player_tag, location>())
                world_.get<location>(p).system = system;
    }
    return new_game_places_from(0);
}

} // namespace starspeed::games::common
