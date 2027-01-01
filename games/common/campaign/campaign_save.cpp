#include "core/fnv.h"
#include "core/script_watch.h"
#include "core/words.h"
#include "games/common/campaign/game_internal.h"
#include "games/common/campaign/save_description.h"
#include "games/common/old_names.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <set>

namespace starspeed::games::common {

namespace {

/// A name out of a saved game made fit to be shown: control characters as '?', at most 80 letters.
std::string printable(std::string text) {
    for (auto& c : text)
        if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F)
            c = '?';
    if (text.size() > 80)
        text = text.substr(0, 77) + "...";
    return text;
}

} // namespace

// The saved games the dialog lists: the names (as the file's own), newest first.
// A saved game of the original (a *.SAV file in the same folder) is listed and read as well.
std::vector<std::string> campaign::saved_names() const {
    namespace fs = std::filesystem;
    auto lower = [](std::string text) {
        for (auto& c : text)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return text;
    };
    std::vector<std::pair<fs::file_time_type, std::string>> found;
    std::set<std::string> listed;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(save_dir_, ec)) {
        const auto ext = lower(entry.path().extension().string());
        if (entry.is_regular_file(ec) &&
            (ext == ".json" || (ext == ".sav" && has_original_saves()))) {
            const auto stem = entry.path().stem().string();
            if (listed.insert(lower(stem)).second)
                found.emplace_back(entry.last_write_time(ec), stem);
        }
    }
    std::sort(found.begin(), found.end(),
              [](const auto& a, const auto& b) { return a.first > b.first; });
    std::vector<std::string> names;
    for (const auto& [when, name] : found)
        names.push_back(name);
    return names;
}

// The file a name is read from: this game's own save, else a saved game of the original.
std::filesystem::path campaign::save_file_named(const std::string& name) const {
    namespace fs = std::filesystem;
    auto lower = [](std::string text) {
        for (auto& c : text)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return text;
    };
    std::error_code ec;
    fs::path original;
    for (const auto& entry : fs::directory_iterator(save_dir_, ec)) {
        if (lower(entry.path().stem().string()) != lower(name))
            continue;
        const auto ext = lower(entry.path().extension().string());
        if (ext == ".json")
            return entry.path();
        if (ext == ".sav" && has_original_saves())
            original = entry.path();
    }
    if (!original.empty())
        return original;
    // (A new file keeps the case typed where the pack asks; an old one is found whatever the case.)
    return save_dir_ / ((case_names() ? name : lower(name)) + ".json");
}

std::string campaign::saved_pilot(const std::string& name) const {
    // (A saved game is a few hundred KiB at most: a file past this is not one.)
    constexpr std::uintmax_t most = 16U << 20;
    const auto file = save_file_named(name);
    std::error_code ec;
    if (file.extension() != ".json" || std::filesystem::file_size(file, ec) > most || ec)
        return {};
    std::ifstream in(file, std::ios::binary);
    const auto saved = nlohmann::json::parse(in, nullptr, false);
    if (saved.is_discarded())
        return {};
    std::vector<const nlohmann::json*> left{&saved};
    while (!left.empty()) {
        const auto* const at = left.back();
        left.pop_back();
        if (at->is_object())
            if (const auto held = at->find(screens::pilot_name_variable);
                held != at->end() && held->is_string())
                return screens::shown_pilot_name(held->get_ref<const std::string&>());
        if (at->is_structured())
            for (const auto& part : *at)
                left.push_back(&part);
    }
    return {};
}

namespace {

/// A system's name as a port's name begins with it.
std::string port_system_name(std::string name) {
    std::ranges::transform(name, name.begin(),
                           [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return name;
}

} // namespace

std::string campaign::docked_port_name() {
    const auto here = ship_system();
    if (here == entt::null || !world_.valid(here) || !world_.all_of<star_system_info>(here))
        return {};
    std::string port;
    // (What a cockpit that has given way left held, else what the cockpit that is up holds.)
    if (held_at_) {
        if (held_at_->system == here)
            port = held_at_->port;
    } else if (const auto* const cockpit = cockpit_in_hand()) {
        if (const auto held = cockpit->docked_at())
            port = held->port;
    }
    if (port.empty())
        return {};
    return port_system_name(world_.get<star_system_info>(here).key()) + "." + port;
}

// A game saved before a system had an `id` in its cluster's file has none for it. While it calls
// the system what the file calls it or did before (`formerly`), the system is found by the file's
// id from here on. Any other name is one the game gave it (a colony founded, a world taken), which
// is what files find it by.
void campaign::take_system_ids() {
    const auto cluster = content_->cluster(current_cluster_);
    if (!cluster || !*cluster)
        return;
    const auto& systems = (*cluster)->systems;
    if (std::ranges::all_of(systems,
                            [](const auto& one) { return one.id.empty() && one.formerly.empty(); }))
        return;
    for (const auto e : systems_in_file_order(world_)) {
        auto& info = world_.get<star_system_info>(e);
        const auto number = static_cast<std::size_t>(number_of_system(world_, e));
        if (!info.id.empty() || number >= systems.size())
            continue;
        const auto& in_file = systems[number];
        if (in_file.name == info.name)
            info.id = in_file.id;
        else if (std::ranges::find(in_file.formerly, info.name) != in_file.formerly.end())
            info.id = in_file.key();
    }
}

std::optional<campaign::held_at> campaign::holding_port(std::string_view port_name) {
    const auto here = ship_system();
    if (here == entt::null || !world_.valid(here) || !world_.all_of<star_system_info>(here))
        return std::nullopt;
    const auto& name = world_.get<star_system_info>(here).key();
    const auto start = port_system_name(name) + ".";
    if (port_name.starts_with(start))
        for (const auto& body : system_look_of(name, {}).bodies.items)
            for (const auto& port : body.ports)
                if (port.clamp && port_name.substr(start.size()) == port.id)
                    return held_at{here, body.id, port.id};
    return std::nullopt;
}

void campaign::hold_next_at(const held_at& port, std::string_view port_name) {
    held_at_ = port;
    berth_ahead_.reset();
    if (has_subsystem(subsystem_names::travel) && travelling().ship_adrift())
        berth_ahead_ = berth_ahead{port.system, std::string(port_name)};
}

bool campaign::dock_ship(std::string_view port_name, std::string& why) {
    const auto port = holding_port(port_name);
    if (!port) {
        why = core::tr("campaign_save.ship_not_docked_because_system",
                       {printable(std::string(port_name))});
        return false;
    }
    if (auto* const cockpit = cockpit_in_hand()) {
        if (cockpit->may_fight() || cockpit->driving()) {
            why = core::tr("campaign_save.ship_not_docked_because_fight");
            return false;
        }
        if (cockpit->dock_now({port->body, port->port}))
            return true;
    }
    hold_next_at(*port, port_name);
    return true;
}

screens::model_answer campaign::order_model(const screens::model_order& order) {
    if (auto* const cockpit = cockpit_in_hand())
        return cockpit->order_model(order);
    return {screens::model_answer::result::not_now, core::tr("flight_moves.no_moving_models")};
}

void campaign::hold_as_saved(const std::string& port_name) {
    if (const auto port = holding_port(port_name)) {
        hold_next_at(*port, port_name);
        return;
    }
    held_at_.reset();
    std::fputs(
        core::tr("campaign_save.warning_saved_game_made_docked", {printable(port_name)}).c_str(),
        stderr);
}

void campaign::take_ship_of(const screens::combat_screen& cockpit) {
    const auto* const mine = cockpit.ship_model().declared();
    if (!mine || !mine->layout || !mine->layout->hull)
        return;
    ships().player_model() = combat::ship_holder(cockpit.ship_model().clone());
    spares_into_hold();
}

void campaign::take_ship_from_cockpit(screens::combat_screen& cockpit) {
    ships().player_model() = combat::ship_holder(cockpit.ship_model().clone());
    spares_into_hold();
    for (const auto entity : world_.view<trade::ship_cargo>())
        world_.get<trade::ship_cargo>(entity).missiles = cockpit.store_missiles();
    cockpit.ship_lent();
    tell_compared("fight");
}

void campaign::give_ship_to_cockpit(screens::combat_screen& cockpit) {
    int missiles = cockpit.store_missiles();
    for (const auto entity : world_.view<trade::ship_cargo>())
        missiles = world_.get<trade::ship_cargo>(entity).missiles;
    cockpit.take_ship_back(ships().player_model(), missiles);
    encounter_put_back_ = false; // (the cockpit has the whole of the ship now)
}

screens::combat_screen* campaign::cockpit_beneath() const {
    auto* const cockpit = cockpit_in_hand();
    return cockpit && !cockpit->practice() && !cockpit->stepping() ? cockpit : nullptr;
}

void campaign::take_ship_from_beneath() {
    if (auto* const cockpit = cockpit_beneath(); cockpit && !cockpit->has_lent_ship())
        take_ship_from_cockpit(*cockpit);
}

void campaign::give_ship_to_beneath() {
    if (auto* const cockpit = cockpit_beneath())
        give_ship_to_cockpit(*cockpit);
}

core::result<void> campaign::save_game() {
    return save_to(save_path());
}

core::result<void> campaign::save_from(std::string_view screen, const hooks::screen_args& args,
                                       const std::filesystem::path& file,
                                       const std::optional<nlohmann::json>& room,
                                       const std::string& room_over) {
    if (!may_save_on(screen))
        return fail(errc::unsupported,
                    core::tr("campaign_save.game_cannot_saved_on_screen", {std::string(screen)}));
    // (A room over a system's page resumes on that page, where the game may be saved there.)
    const bool over_page =
        screen == "room" && room_over == "system_view" && data().saving.allows(room_over);
    if (const auto resume = over_page ? room_over : data().saving.resume_for(screen);
        !resume.empty()) {
        if (const auto names = screen_names();
            resume != "room" && std::ranges::find(names, resume) == names.end())
            return fail(errc::invalid,
                        core::tr("campaign_save.checkpoint_not_screen_game", {resume}));
        if (!screen_left_out_by(resume).empty())
            return fail(errc::invalid,
                        core::tr("campaign_save.checkpoint_part_game_leaves_out", {resume}));
        pending_resume_ = resume_point{resume, args, std::nullopt};
        // (A game saved docked loads docked. The longest text a load takes is 64 bytes.)
        pending_resume_->args.texts.erase("docked");
        if (const auto port = docked_port_name(); !port.empty()) {
            if (port.size() <= 64)
                pending_resume_->args.texts["docked"] = port;
            else
                std::fputs(
                    core::tr("campaign_save.warning_docking_port_not_kept", {printable(port)})
                        .c_str(),
                    stderr);
        }
        // (Saved in a room: the room, entered again over the checkpoint as it stands.)
        if (screen == "room") {
            if (!room) {
                pending_resume_.reset();
                return fail(errc::invalid, core::tr("campaign_save.room_saved_not_known"));
            }
            // (Judged as a load judges it: what a load would refuse is not saved.)
            if (auto judged = read_room_saved(*room); !judged) {
                pending_resume_.reset();
                return fail(errc::invalid,
                            core::tr("campaign_save.room_cannot_saved", {judged.error().message}));
            }
            pending_resume_->room = *room;
        }
    }
    auto saved = save_to(file);
    pending_resume_.reset();
    return saved;
}

core::result<void> campaign::save_at_site(const std::optional<resume_point>& site,
                                          const std::filesystem::path& file) {
    if (!data().saving.declared)
        return save_to(file);
    // (A game that says where it may be saved has the cockpit's save resume there.)
    if (site)
        return save_from(site->screen, site->args, file, site->room, site->room_over);
    hooks::screen_args at;
    at.system = ship_system();
    return save_from("cockpit", at, file);
}

std::filesystem::path campaign::autosave_file() const {
    constexpr int most = 99;
    for (int i = 1; i <= most; ++i) {
        const auto file =
            save_file_named(autosave_name + (i == 1 ? std::string() : "-" + std::to_string(i)));
        std::error_code ec;
        if (!std::filesystem::exists(file, ec) && !ec)
            return file;
        if (file.extension() != ".json")
            continue; // (a saved game of the original, which one beside it would hide)
        std::ifstream in(file, std::ios::binary);
        const auto held = save::parse_text(
            std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()));
        if (held && held->is_object())
            if (const auto mark = held->find(automatic_key);
                mark != held->end() && mark->is_boolean() && mark->get<bool>())
                return file;
    }
    return {};
}

void campaign::make_autosave() {
    const auto site = std::exchange(save_site_, std::nullopt);
    const auto file = autosave_file();
    if (file.empty()) {
        autosaved_ = fail(errc::io, core::tr("campaign_save.autosave_no_name"));
        return;
    }
    // (Written beside the last one and put in its place whole, so that a program stopped in the
    // middle leaves the last.)
    auto part = file;
    part += ".part";
    autosaved_ = save_at_site(site, part);
    std::error_code ec;
    if (*autosaved_) {
        std::filesystem::rename(part, file, ec);
        if (ec)
            autosaved_ = fail(errc::io, core::tr("campaign_save.cannot_write", {file.string()}));
    }
    if (!*autosaved_)
        std::filesystem::remove(part, ec);
}

bool campaign::autosave_over(ui::screen& shown, std::string& why) {
    autosaved_.reset();
    // (A cockpit under a page or a room: what it has sent out would be kept as spent.)
    if (const auto* const below = cockpit_in_hand(); below && below->away())
        return false;
    autosaving_ = true;
    shown.ask_to_save();
    autosaving_ = false;
    if (!autosaved_)
        return false;
    if (!*autosaved_)
        why = autosaved_->error().message;
    return true;
}

nlohmann::json campaign::mod_state_now() {
    nlohmann::json out = absent_mod_states_;
    if (mod_states_) {
        const auto loaded = mod_states_->collect();
        for (const auto& [id, record] : loaded.items())
            out[id] = record;
    }
    return out;
}

namespace {
constexpr const char* throwaway_words = "campaign_save.throwaway_words";
} // namespace

core::result<void> campaign::save_to(const std::filesystem::path& file) {
    if (throwaway_)
        return fail(errc::unsupported, core::tr(throwaway_words));
    // (A script was stopped in the middle of what it did, as the player closed the game: the game
    // as it stands is not one to keep.)
    if (core::script_stop::stopped())
        return fail(errc::unsupported, core::tr("lua_runtime.closing"));
    publish(hooks::before_save{});
    nlohmann::json doc;
    try {
        doc = save_document();
    } catch (const std::exception& e) { // (a part of the game that cannot be written as it is)
        return fail(errc::invalid, core::tr("campaign_save.game_cannot_saved", {e.what()}));
    }
    if (autosaving_)
        doc[automatic_key] = true; // (what tells it from the player's own: `autosave_file`)
    if (doc.contains("sections"))
        for (const auto& [name, held] : doc.at("sections").items())
            if (held.dump().size() > hooks::save_section::largest_text)
                return fail(errc::invalid,
                            core::tr("campaign_save.modules_section_too_big_save", {name}));
    std::error_code ec;
    std::filesystem::create_directories(save_dir_, ec);
    std::ofstream out(file, std::ios::binary);
    out << save::to_text(doc);
    if (!out)
        return fail(errc::io, core::tr("campaign_save.cannot_write", {file.string()}));
    out.close();
    if (!out)
        return fail(errc::io, core::tr("campaign_save.cannot_write", {file.string()}));
    publish(hooks::game_saved{pending_resume_ ? pending_resume_->screen : std::string()});
    return {};
}

std::uint64_t campaign::state_hash() {
    core::fnv1a hash;
    hash.add(save::to_text(save_document()));
    hash.add_number(rng_.state());
    return hash.value();
}

nlohmann::json campaign::save_document() {
    save::save_header header;
    header.game = build_id_;
    header.tick = ticks_;
    header.mods = player_mods_;
    // (A game whose variables hold text is written in the version that added them; every other
    // is written as it always was.)
    for (auto [entity, held] : world_.view<variables>().each()) {
        settle_texts(held.values, held.texts);
        if (!held.texts.empty())
            header.version = save::save_format_version;
    }
    auto doc = save::write_save(world_, serializers_, header);
    doc["cluster"] = current_cluster_;
    // A game with a description of its own (items, systems, speakers, ship, subsystems) says what
    // it was saved for, so that another game's saved game is refused by name and not misread.
    if (const auto parts = subsystems_.names(); has_own_description(data(), parts.size()))
        doc[description_key] = describe_game(data(), parts);
    // What the modules keep, by section name, each with the version that wrote it.
    if (const auto* const sections = module_sections(); sections && !sections->all().empty())
        for (const auto& section : sections->all())
            doc["sections"][std::string(section.name)] = {{"version", section.version},
                                                          {"data", section.section->write()}};
    if (pending_resume_) {
        // Where the game resumes: the screen, and what it is made with (the system by its place in
        // the file).
        nlohmann::json at{{"screen", pending_resume_->screen}};
        for (const auto& [name, value] : pending_resume_->args.numbers)
            at["numbers"][name] = value;
        for (const auto& [name, value] : pending_resume_->args.texts)
            at["texts"][name] = value;
        if (const int system = number_of_system(world_, pending_resume_->args.system); system >= 0)
            at["system"] = system;
        if (pending_resume_->room)
            at["room"] = *pending_resume_->room;
        doc["resume"] = std::move(at);
    }
    if (auto kept = mod_state_now();
        !kept.empty()) // (without mods a saved game is as it always was)
        doc["mod_state"] = std::move(kept);
    // For tools that read a saved game without the game's files: what the cluster asks for, and the
    // names of the items (by item number) and of the species (from species 2). The program does not
    // read these back.
    {
        auto& about = doc["about"];
        about["resource_goal"] = resource_goal();
        const auto names = [this](const std::string& prefix) {
            auto out = nlohmann::json::array();
            for (int i = 0;; ++i) {
                const auto* s = strings_.find(prefix + std::to_string(i));
                if (!s)
                    return out;
                out.push_back(*s);
            }
        };
        about["item_names"] = names("item.name.");
        about["species_names"] = names("species.name.");
    }
    // The ship: its fittings and damage, where it is between systems, and the system it left.
    {
        const int from = number_of_system(world_, travel_part().journey_from);
        nlohmann::json ship = nlohmann::json::object();
        if (!has_subsystem(subsystem_names::ship)) {
            // (A game without a ship has none to save.)
        } else if (const auto* const own = ships().player_model().declared()) {
            // (A ship of the game's own shape is saved by the ids of its items, not by place.)
            ship["declared"] = nlohmann::json::parse(combat::write_ship(*own));
        } else {
            ship["raw"] = std::vector<int>(ships().player_ship().raw.begin(),
                                           ships().player_ship().raw.end());
            ship["kinds"] = std::vector<int>(ships().player_ship().kind_counts.begin(),
                                             ships().player_ship().kind_counts.end());
            ship["spares"] = std::vector<int>(ships().player_ship().spares.begin(),
                                              ships().player_ship().spares.end());
            ship["flash"] = std::vector<int>(ships().player_ship().flash.begin(),
                                             ships().player_ship().flash.end());
        }
        if (has_subsystem(subsystem_names::travel)) { // (where it is between systems)
            ship["space"] = std::vector<int>(travelling().space_position().begin(),
                                             travelling().space_position().end());
            ship["adrift"] = travelling().ship_adrift();
            ship["from"] = from;
        }
        if (!ship.empty())
            doc["ship"] = std::move(ship);
    }
    // The price rows a talk (or an imported game) has changed, by row: what is charged, then what
    // is paid.
    if (has_subsystem(subsystem_names::trade) && trade_part().first_prices)
        for (std::size_t row = 0;
             row < trading().prices().size() && row < trade_part().first_prices->size(); ++row) {
            const auto &now = trading().prices()[row], &first = (*trade_part().first_prices)[row];
            if (now.sells == first.sells && now.buys == first.buys)
                continue;
            if (data().gave_items) { // (a game of its own items saves the prices by their ids)
                doc["prices"][std::to_string(row)] = price_row_by_id(now, *data().items);
                continue;
            }
            std::vector<int> bytes(now.sells.begin(), now.sells.end());
            bytes.insert(bytes.end(), now.buys.begin(), now.buys.end());
            doc["prices"][std::to_string(row)] = std::move(bytes);
        }
    return doc;
}

// What a saved game holds of a subsystem the game leaves out (the hold of trade, the stock of ore
// of mining) was kept as it was read; it is dropped.
void campaign::drop_left_out_components() {
    for (auto [entity, unknown] : world_.view<save::unknown_components>().each())
        for (const auto& [part, name] :
             {std::pair<std::string_view, const char*>{subsystem_names::trade, "ship_cargo"},
              {subsystem_names::mining, "mining_hold"}})
            if (!has_subsystem(part))
                unknown.by_name.erase(name);
}

core::result<std::unique_ptr<ui::screen>> campaign::load_game() {
    return load_from(save_path());
}

namespace {

/// Gives a saved game the present ids of items that had others: every key and every word of it
/// that is exactly a former id becomes the item's id (a key already there under the id is kept).
void name_former_items(nlohmann::json& at, const std::map<std::string, std::string>& now) {
    if (at.is_string()) {
        if (const auto found = now.find(at.get<std::string>()); found != now.end())
            at = found->second;
    } else if (at.is_array()) {
        for (auto& value : at)
            name_former_items(value, now);
    } else if (at.is_object()) {
        auto out = nlohmann::json::object();
        for (auto& [key, value] : at.items()) {
            name_former_items(value, now);
            const auto found = now.find(key);
            const auto& named =
                found != now.end() && !at.contains(found->second) ? found->second : key;
            out[named] = std::move(value);
        }
        at = std::move(out);
    }
}

} // namespace

core::result<std::unique_ptr<ui::screen>> campaign::load_from(const std::filesystem::path& file) {
    // (What the screens a load makes would tell of the game is not told: the saved game holds what
    // was told before.)
    const untold_scope quiet(untold_);
    if (auto ext = file.extension().string(); ext == ".SAV" || ext == ".sav")
        return import_original_save(file);
    // (The screen the game resumes at is told as such as it opens.)
    auto made = load_saved_game(file);
    if (made && *made)
        (*made)->mark_opened_by_load();
    return made;
}

core::result<std::unique_ptr<ui::screen>>
campaign::load_saved_game(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in)
        return fail(errc::not_found, core::tr("campaign_save.no_saved_game", {file.string()}));
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    auto doc = save::parse_text(text);
    if (!doc)
        return std::unexpected(doc.error());
    if (doc->is_object() && doc->value("version", 0) == 1)
        old_names::convert_version_1_save(*doc);
    if (data().items) {
        std::map<std::string, std::string> now;
        for (const auto& item : data().items->items())
            for (const auto& former : item.formerly)
                now.emplace(former, item.id);
        if (!now.empty())
            name_former_items(*doc, now);
    }
    // What the game was saved for must be what this game is.
    if (doc->is_object() && doc->contains("game") && doc->at("game").is_string() &&
        doc->at("game").get<std::string>() != build_id_)
        return fail(errc::invalid, core::tr("campaign_save.save_not",
                                            {doc->at("game").get<std::string>(), build_id_}));
    {
        const auto parts = subsystems_.names();
        const auto mine = has_own_description(data(), parts.size()) ? describe_game(data(), parts)
                                                                    : nlohmann::json::object();
        auto saved =
            doc->contains(description_key) ? doc->at(description_key) : nlohmann::json::object();
        // (The subsystems a saved game lists are not compared: a part the game leaves out is
        // dropped from the saved game, and a part it has that the saved game lacks begins as a new
        // game's.)
        for (const auto& name : subsystems_in(saved))
            if (subsystems_.is_left_out(name))
                std::fputs(core::tr("campaign_save.warning_saved_game_holds_part", {name}).c_str(),
                           stderr);
        for (const auto& name : subsystems_in(mine))
            if (const auto listed = subsystems_in(saved);
                std::ranges::find(listed, name) == listed.end())
                std::fputs(core::tr("campaign_save.warning_saved_game_has_no", {name}).c_str(),
                           stderr);
        // (A game may read what was saved before it added an item or rearranged the ship.)
        accept_earlier(saved, mine, data());
        if (const auto differ =
                description_differences(without_subsystems(saved), without_subsystems(mine));
            !differ.empty()) {
            std::string message = core::tr("campaign_save.saved_game_not_games_description");
            for (const auto& line : differ)
                message += "\n  " + line;
            return fail(errc::invalid, message);
        }
    }
    // The sections the modules keep: each one's version is one it can read, and one it cannot do
    // without is there. A section nobody registered is dropped with a warning.
    if (const auto* const sections = module_sections()) {
        const nlohmann::json none = nlohmann::json::object();
        const auto& held =
            doc->is_object() && doc->contains("sections") && doc->at("sections").is_object()
                ? doc->at("sections")
                : none;
        for (const auto& section : sections->all()) {
            const std::string name(section.name);
            const auto it = held.find(name);
            if (it == held.end()) {
                if (section.missing == hooks::section_missing::refuse)
                    return fail(errc::invalid,
                                core::tr("campaign_save.saved_game_has_no_section", {name}));
                continue;
            }
            if (!it->is_object() || !it->contains("version") ||
                !it->at("version").is_number_integer() || !it->contains("data"))
                return fail(errc::invalid,
                            core::tr("campaign_save.saved_games_section_not_object", {name}));
            const auto version = it->at("version").get<long long>();
            if (version < 1 || version > section.version)
                return fail(
                    errc::invalid,
                    core::tr("campaign_save.saved_games_section_version_game",
                             {name, std::to_string(version), std::to_string(section.version)}));
        }
        for (const auto& [name, value] : held.items())
            if (std::ranges::none_of(sections->all(),
                                     [&](const auto& s) { return s.name == name; }))
                std::fputs(
                    core::tr("campaign_save.warning_saved_game_has_section", {printable(name)})
                        .c_str(),
                    stderr);
    }
    // Where the game resumes, if it says (a game that declared no places has no checkpoints to
    // name).
    std::optional<resume_point> resume;
    std::optional<saved_room> resume_room;
    if (doc->is_object() && doc->contains("resume")) {
        const auto& at = doc->at("resume");
        const auto bad = [](const std::string& why) {
            return fail(errc::invalid, core::tr("campaign_save.saved_games_resume", {why}));
        };
        if (!at.is_object() || !at.contains("screen") || !at.at("screen").is_string())
            return bad(core::tr("campaign_save.must_object_screen"));
        resume = resume_point{at.at("screen").get<std::string>(), {}, std::nullopt};
        if (!data().saving.declared || !data().saving.is_checkpoint(resume->screen))
            return bad(core::tr("campaign_save.not_checkpoint_game", {resume->screen}));
        if (!screen_left_out_by(resume->screen).empty())
            return bad(core::tr("campaign_save.part_game_leaves_out", {resume->screen}));
        constexpr std::size_t most_entries = 16;
        if (at.contains("numbers")) {
            if (!at.at("numbers").is_object() || at.at("numbers").size() > most_entries)
                return bad(core::tr("campaign_save.numbers_must_object_whole_numbers"));
            for (const auto& [name, value] : at.at("numbers").items()) {
                if (!value.is_number_integer() || value.get<long long>() < -2147483647 ||
                    value.get<long long>() > 2147483647)
                    return bad(core::tr("campaign_save.numbers_must_whole_number", {name}));
                resume->args.numbers[name] = value.get<int>();
            }
        }
        if (at.contains("texts")) {
            if (!at.at("texts").is_object() || at.at("texts").size() > most_entries)
                return bad(core::tr("campaign_save.texts_must_object_words"));
            for (const auto& [name, value] : at.at("texts").items()) {
                if (!value.is_string() || value.get<std::string>().size() > 64)
                    return bad(core::tr("campaign_save.texts_must_words_most_64", {name}));
                resume->args.texts[name] = value.get<std::string>();
            }
        }
        if (at.contains("system") && (!at.at("system").is_number_unsigned() ||
                                      at.at("system").get<unsigned long long>() > 100000))
            return bad(core::tr("campaign_save.system_must_place_cluster"));
        // (A room saved in: entered again over the checkpoint, as it stood.)
        if (const auto room = at.find("room"); room != at.end()) {
            const bool over_page =
                resume->screen == "system_view" && data().saving.allows(resume->screen);
            if (!data().saving.allows("room") ||
                (!over_page && data().saving.resume_for("room") != resume->screen))
                return bad(core::tr("campaign_save.room_game_does_not_resume", {resume->screen}));
            auto read = read_room_saved(*room);
            if (!read)
                return bad("\"room\": " + read.error().message);
            resume_room = std::move(*read);
        } else if (resume->screen == "room") {
            return bad(core::tr("campaign_save.resumes_room_has_no_room"));
        }
    }
    entt::registry loaded;
    auto header = save::read_save(*doc, serializers_, loaded);
    if (!header)
        return std::unexpected(header.error());
    if (const auto why = world_texts_fault(loaded); !why.empty())
        return fail(errc::invalid, core::tr("campaign_save.saved_games_variables", {why}));
    if (header->game != build_id_)
        return fail(errc::invalid, core::tr("campaign_save.save_not", {header->game, build_id_}));
    // (A mod that is gone is no reason to refuse a game: what it kept in the world is carried along
    // as it is.)
    for (const auto& saved : header->mods)
        if (std::none_of(player_mods_.begin(), player_mods_.end(),
                         [&](const save::mod_record& m) { return m.id == saved.id; }))
            std::fputs(core::tr("campaign_save.warning_game_saved_mod_which", {saved.id}).c_str(),
                       stderr);
    // Everything that can fail is read into temporaries first, so a refused load changes nothing.
    std::vector<std::optional<trade::price_row>> price_rows;
    if (const auto it = doc->find("prices");
        it != doc->end() && it->is_object() && has_subsystem(subsystem_names::trade)) {
        price_rows.resize(trading().prices().size());
        for (std::size_t row = 0; row < price_rows.size(); ++row) {
            const auto f = it->find(std::to_string(row));
            if (f != it->end() && f->is_object()) { // (by the ids of the game's items)
                const auto& first = trade_part().first_prices;
                const trade::price_row* const own =
                    first && row < first->size() ? &(*first)[row] : &trading().prices()[row];
                auto parsed = price_row_from_ids(*f, *data().items, own);
                if (!parsed)
                    return fail(errc::invalid,
                                core::tr("campaign_save.saved_prices_row",
                                         {std::to_string(row), parsed.error().message}));
                price_rows[row] = std::move(*parsed);
                continue;
            }
            if (f == it->end() || !f->is_array() || f->size() != 2 * data().items->size())
                continue;
            std::vector<std::uint8_t> bytes;
            for (const auto& v : *f)
                bytes.push_back(static_cast<std::uint8_t>(v.get<int>()));
            if (auto parsed = trade::price_row::from_bytes(bytes, *data().items))
                price_rows[row] = *parsed;
        }
    }
    std::optional<combat::declared_ship> declared_read;
    std::vector<int> loose; // (parts a refitted ship found no socket for)
    if (const auto it = doc->find("ship");
        it != doc->end() && it->is_object() && has_subsystem(subsystem_names::ship)) {
        if (const auto* const own = ships().player_model().declared()) {
            const auto saved = it->find("declared");
            auto read = saved == it->end()
                            ? core::result<combat::declared_ship>(fail(
                                  errc::invalid, core::tr("campaign_save.saved_game_has_no_ship")))
                            : combat::read_ship(own->layout, saved->dump(), &loose);
            if (!read)
                return fail(errc::invalid, read.error().message);
            declared_read = std::move(*read);
        }
    }
    if (const auto* const sections = module_sections()) {
        // Each section is tried on what it holds now and put back, so that one that cannot read
        // what it is given refuses the load before the game is touched.
        for (const auto& section : sections->all()) {
            const auto held = doc->contains("sections")
                                  ? doc->at("sections").find(std::string(section.name))
                                  : doc->end();
            if (!doc->contains("sections") || held == doc->at("sections").end())
                continue;
            const auto before = section.section->write();
            const auto why =
                section.section->read(held->at("data"), held->at("version").get<int>());
            if (!section.section->read(before, section.version).empty())
                section.section->reset();
            if (!why.empty())
                return fail(errc::invalid, core::tr("campaign_save.saved_games_section_cannot_read",
                                                    {std::string(section.name), why}));
        }
    }
    forget_game();
    world_ = std::move(loaded);
    current_cluster_ = doc->value("cluster", 1);
    take_system_ids();
    ticks_ = header->tick;
    travelling().ship_adrift() = false;
    if (const auto it = doc->find("ship"); it != doc->end() && it->is_object()) {
        auto fill = [&](const char* key, auto& out) {
            if (const auto f = it->find(key);
                f != it->end() && f->is_array() && f->size() == out.size())
                for (std::size_t i = 0; i < out.size(); ++i)
                    out[i] = static_cast<std::remove_reference_t<decltype(out[i])>>(
                        (*f)[i].template get<int>());
        };
        if (!has_subsystem(subsystem_names::ship)) {
            // (A game without a ship has none to read: what a saved game holds of one is dropped.)
        } else if (auto* const own = ships().player_model().declared()) {
            *own = std::move(*declared_read);
            // (The hold's counts are the loose parts: what found no socket goes there.)
            for (const int part : loose)
                for (const auto p : world_.view<player_tag>())
                    if (auto* const cargo = world_.try_get<trade::ship_cargo>(p))
                        if (const auto slot = static_cast<std::size_t>(data().items->slot_of(part));
                            slot < cargo->goods.components.size())
                            ++cargo->goods.components[slot];
        } else {
            fill("raw", ships().player_ship().raw);
            fill("kinds", ships().player_ship().kind_counts);
            fill("spares", ships().player_ship().spares);
            fill("flash", ships().player_ship().flash);
        }
        if (has_subsystem(subsystem_names::travel)) {
            fill("space", travelling().space_position());
            travelling().ship_adrift() = it->value("adrift", false);
            if (const auto from = system_numbered(world_, it->value("from", -1));
                from != entt::null)
                travel_part().journey_from = from;
        }
    }
    // (A save without them has the program's prices, which `forget_game` has put back.)
    for (std::size_t row = 0; row < price_rows.size(); ++row)
        if (price_rows[row])
            trading().prices()[row] = *price_rows[row];
    drop_left_out_components();
    if (const auto* const sections = module_sections()) {
        // (`forget_game` has put every section as a new game has it; those the saved game holds are
        // read.)
        for (const auto& section : sections->all()) {
            const auto held = doc->contains("sections")
                                  ? doc->at("sections").find(std::string(section.name))
                                  : doc->end();
            if (!doc->contains("sections") || held == doc->at("sections").end())
                continue;
            if (const auto why =
                    section.section->read(held->at("data"), held->at("version").get<int>());
                !why.empty()) {
                for (const auto& each : sections->all())
                    each.section->reset();
                return fail(errc::invalid, core::tr("campaign_save.saved_games_section_cannot_read",
                                                    {std::string(section.name), why}));
            }
        }
    }
    for (auto [entity, held] : world_.view<variables>().each())
        drop_system_changes(held.values);
    if (const auto it = doc->find("mod_state"); it != doc->end() && it->is_object())
        absent_mod_states_ = mod_states_ ? mod_states_->restore(*it) : *it;
    // A game that describes its systems keeps what the ship has visited by name; a save from before
    // it did has none, so the place the ship is at and the player's own system are known.
    // (A save that has the marks is read as it is.)
    if (has_own_description(data(), subsystems_.names().size()) &&
        doc->dump().find("\"visited\"") == std::string::npos &&
        doc->dump().find("\"trailer\"") == std::string::npos) {
        for (const auto [e, info] : world_.view<star_system_info>().each())
            if (info.species == player_species)
                info.trailer[1] = 1;
        if (!travelling().ship_adrift())
            for (const auto p : world_.view<player_tag, location>())
                if (const auto at = world_.get<location>(p).system;
                    at != entt::null && world_.valid(at))
                    if (auto* const info = world_.try_get<star_system_info>(at))
                        info->trailer[1] = 1;
    }
    note_encounter_game(); // (a game saved before the pack had encounters)
    publish(hooks::game_loaded{});
    {
        auto seen = view();
        world_event_service().loaded(seen);
    }
    if (resume) { // (the checkpoint the game was saved at, or inside)
        if (const auto at = doc->at("resume").find("system"); at != doc->at("resume").end()) {
            if (const auto system = system_numbered(world_, at->get<std::int64_t>());
                system != entt::null)
                resume->args.system = system;
        }
        // (Docked as it was saved: taken from what the screens are made with.)
        if (const auto docked = resume->args.texts.find("docked");
            docked != resume->args.texts.end()) {
            hold_as_saved(docked->second);
            resume->args.texts.erase(docked);
        }
        std::string why;
        // (A game loaded over a cockpit has no cockpit above the engine room it resumes in: the
        // old one goes with the game it was in.)
        cockpits().cockpit_pages_show().reset();
        cockpits().cockpit_come_to().reset();
        // (A room that is a checkpoint itself has nothing under it. One that is not entered again
        // leaves the game where a new one starts, with what the saved game holds.)
        if (resume->screen == "room" && resume_room) {
            if (auto room = make_room(resume_room->name, resume_room->args, why,
                                      {std::string(), 0, resume_room->state, false, {}, true}))
                return room;
            std::fputs(
                core::tr("campaign_save.warning_saved_game_saved_room", {resume_room->name, why})
                    .c_str(),
                stderr);
            if (auto first = new_game_places_from(0))
                return first;
            return make_loaded_cockpit();
        }
        if (auto screen = screen_of_step({resume->screen, resume->args}, why)) {
            // (A room saved in is entered again over it, standing as it was.)
            if (resume_room) {
                auto room =
                    make_room(resume_room->name, resume_room->args, why,
                              {std::string(), 0, resume_room->state, false,
                               resume->screen == "system_view" ? resume->screen : std::string()});
                if (room)
                    return std::make_unique<detail::under_screen>(std::move(screen),
                                                                  std::move(room));
                std::fputs(core::tr("campaign_save.warning_saved_game_saved_room",
                                    {resume_room->name, why})
                               .c_str(),
                           stderr);
            }
            // A talk, a trade page or the engine room has nothing under it in a loaded game: when
            // it is left the game goes on where a game loaded at rest does.
            if (resume->screen == "talk" || resume->screen == "trade" ||
                resume->screen == "engine_room")
                return std::make_unique<detail::then_screen>(
                    std::move(screen), [this] { return make_loaded_cockpit(); });
            return screen;
        }
        std::fputs(core::tr("campaign_save.warning_saved_game_resumes_which", {resume->screen, why})
                       .c_str(),
                   stderr);
    }
    return make_loaded_cockpit();
}

core::result<void> campaign::export_original_save(const std::filesystem::path& file) {
    if (throwaway_)
        return fail(errc::unsupported, core::tr(throwaway_words));
    const auto* const codec = original_saves_held();
    if (!codec)
        return fail(errc::unsupported, core::tr("campaign_save.game_has_no_saved_game"));
    return codec->write(*this, file);
}

core::result<std::unique_ptr<ui::screen>>
campaign::import_original_save(const std::filesystem::path& file) {
    const auto* const codec = original_saves_held();
    if (!codec)
        return fail(errc::unsupported, core::tr("campaign_save.game_has_no_saved_game"));
    return codec->read(*this, file);
}

} // namespace starspeed::games::common
