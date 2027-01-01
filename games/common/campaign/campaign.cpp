#include "core/json_fault.h"
#include "core/words.h"
#include "formats/modern/png.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/campaign/game_internal.h"
#include "games/common/campaign/screen_parts.h"
#include "games/common/controls/catalog.h"
#include "games/common/old_names.h"
#include "games/common/preferences.h"
#include "games/common/world/species_ids.h"

#include <cstdio>
#include <fstream>

namespace starspeed::games::common {

/// Registers the campaign's subsystems in their fixed order and attaches each.
campaign::campaign() {
    subsystems_.add(std::make_unique<chart_subsystem>());
    subsystems_.add(std::make_unique<travel_subsystem>());
    subsystems_.add(std::make_unique<ship_subsystem>());
    subsystems_.add(std::make_unique<fights_subsystem>());
    subsystems_.add(std::make_unique<trade_subsystem>());
    subsystems_.add(std::make_unique<mining_subsystem>());
    subsystems_.add(std::make_unique<talks_subsystem>());
    subsystems_.add(std::make_unique<ending_subsystem>());
    subsystems_.attach_all(*this);
}

namespace {

/// Gives the trade subsystem's price rows and starting goods the length of a game's own list of
/// items (a game that gives none has the program's, which they have already).
void fit_trade_to_items(trade_access& trading, const hooks::game_data& data) {
    if (!data.gave_items)
        return;
    for (auto& row : trading.prices())
        if (row.sells.size() != data.items->size() || row.buys.size() != data.items->size())
            row = trade::price_row(data.items->size());
    if (trading.starting_goods().items() != *data.items)
        trading.starting_goods() = trade::holdings(data.items);
}

/// A game's own ship asks the `ship_rules` service of whatever registry the campaign has when it is
/// asked: the campaign may be given other services after its ships are made.
class service_ship_rules final : public combat::ship_rules {
public:
    explicit service_ship_rules(std::function<const combat::ship_rules&()> service)
        : service_(std::move(service)) {}
    int gun_delay(const combat::declared_ship& ship) const override {
        return service_().gun_delay(ship);
    }
    int gun_damage(const combat::declared_ship& ship) const override {
        return service_().gun_damage(ship);
    }
    int power_capacity(const combat::declared_ship& ship) const override {
        return service_().power_capacity(ship);
    }
    int radar_reach(const combat::declared_ship& ship) const override {
        return service_().radar_reach(ship);
    }
    int shield_front(const combat::declared_ship& ship) const override {
        return service_().shield_front(ship);
    }
    int shield_back(const combat::declared_ship& ship) const override {
        return service_().shield_back(ship);
    }
    int drive_working(const combat::declared_ship& ship) const override {
        return service_().drive_working(ship);
    }
    int fuel_for(const combat::declared_ship& ship, int length) const override {
        return service_().fuel_for(ship, length);
    }
    int hit(combat::declared_ship& ship, combat::hit_effect effect, int amount,
            core::rng& rng) const override {
        return service_().hit(ship, effect, amount, rng);
    }
    int demand(combat::declared_ship& ship, int count, core::rng& rng) const override {
        return service_().demand(ship, count, rng);
    }
    void strip(combat::declared_ship& ship, core::rng& rng) const override {
        service_().strip(ship, rng);
    }
    void surrender(combat::declared_ship& ship) const override { service_().surrender(ship); }
    void restore(combat::declared_ship& ship, int bay) const override {
        service_().restore(ship, bay);
    }

private:
    std::function<const combat::ship_rules&()> service_;
};

/// Writes `picture` as the next PNG file of `dir` (photo-0001.png and on; no file is written
/// over), and gives its name.
core::result<std::string> keep_new_picture(const std::filesystem::path& dir,
                                           const content::image& picture) {
    const auto failed = [&] {
        return core::fail(core::errc::io,
                          core::tr("campaign.picture_could_not_written_folder", {dir.string()}));
    };
    const auto png = formats::encode_png(picture);
    if (!png)
        return std::unexpected(png.error());
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec)
        return failed();
    for (int n = 1; n <= 9999; ++n) {
        char name[32];
        std::snprintf(name, sizeof name, "photo-%04d.png", n);
        const auto path = dir / name;
        if (std::filesystem::exists(path, ec))
            continue;
        std::ofstream out(path, std::ios::binary);
        if (!out)
            return failed();
        out.write(reinterpret_cast<const char*>(png->data()),
                  static_cast<std::streamsize>(png->size()));
        // (What the stream held back is written at the close: a full disk may show only then.)
        out.close();
        if (!out) {
            std::filesystem::remove(path, ec); // (no half a picture is left)
            return failed();
        }
        return std::string(name);
    }
    return core::fail(core::errc::invalid,
                      core::tr("campaign.folder_already_holds_photo_0001", {dir.string()}));
}

/// Whether a conversation can belong to the name `name` (it is a part of a variable's and a cue's,
/// and is not taken for a species' number).
bool talk_name(const std::string& name) {
    return !name.empty() && name.front() >= 'a' && name.front() <= 'z' &&
           std::ranges::all_of(name, [](char c) {
               return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
           });
}

} // namespace

void campaign::fit_ship_to_game() {
    // A game that gives its own ship flies it, new, and a new ship is the same ship: the player's
    // and the escape pod's. A game that gives none keeps the original games' ship.
    const auto layout = data().ship_layout;
    if (!layout)
        return;
    auto& part = ship_part();
    if (!part.declared_rules)
        part.declared_rules =
            std::make_unique<service_ship_rules>([this]() -> const combat::ship_rules& {
                return *ext::service_ref<hooks::ship_rules>(*services_);
            });
    part.player_model() = combat::ship_holder(
        std::make_unique<combat::declared_ship_model>(layout, *part.declared_rules));
    part.escape_model() = part.player_model();
}

core::result<std::unique_ptr<campaign>> campaign::load_with(const vfs::vfs& files,
                                                            const std::filesystem::path& save_dir,
                                                            start from, core::shared_rng chance) {
    std::unique_ptr<campaign> g(new campaign);
    g->rng_ = std::move(chance);
    g->files_ = &files;
    g->save_dir_ = save_dir;
    g->cinematic_choice_->keep_picture = [pictures = save_dir /
                                                     "pictures"](const content::image& picture) {
        return keep_new_picture(pictures, picture);
    };
    g->build_id_ = std::move(from.build_id);
    // The subsystems the game has: the others are left out, and what one needs is checked.
    if (from.subsystems) {
        g->subsystems_.keep_only(*from.subsystems);
        if (const auto unmet = g->subsystems_.unmet_needs(); !unmet.empty()) {
            std::string message = core::tr("campaign.games_subsystems");
            for (const auto& line : unmet)
                message += core::tr("campaign.which_game_leaves_out", {line});
            message.pop_back();
            return fail(errc::invalid, message);
        }
    }
    g->own_data_ = std::move(from.data);
    // Where the game may be saved: every screen it names is one of the game's.
    {
        const auto& saving = g->own_data_.saving;
        const auto screens = screen_names();
        const auto check = [&](const std::string& name) -> core::result<void> {
            if (std::ranges::find(screens, name) == screens.end())
                return fail(errc::invalid,
                            core::tr("campaign.not_screen_game", {std::string(saving_file), name}));
            if (const auto owner = g->screen_left_out_by(name); !owner.empty())
                return fail(errc::invalid,
                            core::tr("campaign.screen_belongs_part_which_game",
                                     {std::string(saving_file), name, std::string(owner)}));
            return {};
        };
        for (const auto& name : saving.checkpoints) {
            // (A room is one by itself: a game saved in it resumes in it, with nothing under it.)
            if (name == "room")
                continue;
            if (auto ok = check(name); !ok)
                return std::unexpected(ok.error());
        }
        for (const auto& [page, checkpoint] : saving.inside) {
            // (A room is inside a checkpoint made with the system the ship is at alone.)
            if (page == "room") {
                if (checkpoint != "chart" && checkpoint != "system_page" &&
                    checkpoint != "system_view" && checkpoint != "cockpit")
                    return fail(errc::invalid, core::tr("campaign.inside_room_inside_chart_system",
                                                        {std::string(saving_file), checkpoint}));
                continue;
            }
            if (auto ok = check(page); !ok)
                return std::unexpected(ok.error());
        }
        if (auto ok = g->judge_new_game(); !ok)
            return std::unexpected(ok.error());
    }
    g->fights_part().hit_box_table = g->own_data_.program.hit_box_table;
    const std::string conversations = g->own_data_.program.conversations;
    g->content_ = std::move(from.content);
    g->default_pages_ = from.default_pages;
    g->pack_ = from.pack;
    g->strings_ = g->content_->strings();

    // Trade: each species' price row, and the ship's starting cargo.
    // (A game without trade has none of it: its record stays empty.)
    if (g->has_subsystem(subsystem_names::trade)) {
        const auto& trading = g->content_->trading();
        g->trading().prices() = trading.prices;
        g->trading().starting_goods() = trading.starting_goods;
        g->ship_part().spare_cell = trading.spare_cells;
        fit_trade_to_items(g->trading(), g->own_data_);
    }

    // The body font: the second of the game's fonts.
    auto fonts = g->content_->fonts("body");
    if (!fonts)
        return std::unexpected(fonts.error());
    if (fonts->size() < 2 || (*fonts)[1].glyphs.empty())
        return fail(errc::bad_format, core::tr("campaign.body_font_cannot_used"));
    g->font_ = (*fonts)[1];
    g->message_font_ = (*fonts)[0];

    // The species that can be talked to: each has a dialogue file and a state machine transcribed
    // from the original; `species.json` lists them.
    nlohmann::json index = nlohmann::json::array();
    if (!conversations.empty()) {
        // (A file of the game's `dialog/`, else the build's own: with neither there is no list.)
        const std::string where = "dialog/" + conversations + ".json";
        if (!files.exists(where) && dialogs::shipped(conversations).empty())
            return fail(errc::not_found, core::tr("campaign.there_no_such_file_program", {where}));
        try {
            index = nlohmann::json::parse(dialog_text(files, conversations));
        } catch (const nlohmann::json::exception&) {
            // (A number past any a double holds is refused as out of range, not as a parse error.)
            return fail(
                errc::bad_format,
                core::tr("campaign.not_json",
                         {where, core::json_fault_note(dialog_text(files, conversations))}));
        }
        if (!index.is_array()) {
            const char* is = index.is_object()    ? core::tr("campaign.object").c_str()
                             : index.is_string()  ? "text"
                             : index.is_number()  ? "a number"
                             : index.is_boolean() ? "true or false"
                                                  : "null";
            return fail(errc::bad_format,
                        core::tr("campaign.must_list_conversations_one_object", {where, is}));
        }
    }
    if (const auto old = old_names::used_in(index); !old.empty())
        return fail(errc::bad_format, core::tr("campaign.dialog_json_now",
                                               {conversations, old, old_names::renamed(old)}));
    // (Each is looked at first: a member of another kind than the ones read below would be thrown
    // at whoever loads the game.)
    for (std::size_t at = 0; at < index.size(); ++at) {
        const auto& entry = index[at];
        const auto wrong = [&](const std::string& what) {
            return fail(errc::bad_format, core::tr("campaign.dialog_json_conversation_list_cluster",
                                                   {conversations, std::to_string(at + 1), what}));
        };
        if (!entry.is_object())
            return wrong(core::tr("campaign.must_object"));
        for (const char* const key : {"cluster", "species", "terrain_number", "font"})
            if (entry.contains(key) && !entry[key].is_number_integer())
                return wrong(core::tr("campaign.must_have_whole_number", {key}));
        for (const char* const key : {"graph", "bin", "pan", "terrain", "ship_terrain"})
            if (entry.contains(key) && !entry[key].is_string())
                return wrong(core::tr("campaign.must_have_text", {key}));
        // (One of no species belongs to the name it gives.)
        if (!entry.contains("species") && entry.contains("name")) {
            const auto& name = entry["name"];
            if (!name.is_string() || !talk_name(name.get<std::string>()))
                return wrong(core::tr("campaign.talk_name"));
            for (std::size_t before = 0; before < at; ++before)
                if (!index[before].contains("species") && index[before].contains("name") &&
                    index[before]["name"] == name)
                    return wrong(core::tr("campaign.talk_name_twice", {name.get<std::string>()}));
        }
    }
    for (const auto& entry : index) {
        const bool named = !entry.contains("species") && entry.contains("name");
        const std::string own_name = named ? entry["name"].get<std::string>() : std::string();
        const int species =
            named ? -1 - static_cast<int>(g->talks_part().named.size())
                  : talks_subsystem::key_of(entry.value("cluster", 1), entry.value("species", 0));
        const std::string whose =
            named ? "'" + own_name + "'" : "species " + std::to_string(species % 100);
        const std::string file = entry.value("bin", "");
        const std::string graph = entry.value("graph", "");
        auto said = g->content_->dialogue(file);
        if (!said)
            continue; // this copy of the game does not have the species' dialogue file
        auto& parsed = *said;
        if (!parsed)
            return fail(parsed.error().code, file + ": " + parsed.error().message);
        // The words may have no more choices than the translator has places for. (The originals'
        // files have nodes with a third button that no place shows, so the buttons are not
        // counted against the places.)
        if (const auto& panel = g->content_->translator().layout) {
            formats::dialog_limits limits;
            limits.left = static_cast<std::size_t>(panel->choice_count);
            const auto fits = formats::check_dialog_limits(*parsed, limits);
            if (!fits)
                return fail(fits.error().code, file + ": " + fits.error().message);
        }
        const auto graph_text = dialog_text(files, graph);
        auto graph_json = nlohmann::json::parse(graph_text, nullptr, false);
        if (graph_json.is_discarded())
            return fail(errc::bad_format, core::tr("campaign.conversation_dialog_not_json",
                                                   {graph, core::json_fault_note(graph_text)}));
        auto conversation = dialog::parse_conversation(std::move(graph_json));
        if (!conversation)
            return fail(conversation.error().code,
                        core::tr("campaign.conversation", {graph, conversation.error().message}));
        g->talks_part().dialog_files[species] =
            std::make_shared<const formats::dialog_bin>(std::move(*parsed));
        g->talks_part().talk_scenes[species] = entry.value("pan", "");
        // (A game may give a conversation a terrain picture of its own, with the number of the
        // terrain whose colours turn; the original games name theirs by the system's kind.)
        // (A ship terrain stands in for the terrain, so it needs one, and is its size.)
        if (const std::string ship = entry.value("ship_terrain", "");
            !ship.empty() && entry.value("terrain", "").empty())
            return fail(errc::bad_format,
                        core::tr("campaign.dialog_json_conversation_species_gives",
                                 {conversations, whose}));
        // (Why a terrain cannot be read, in its reader's words, as the end of a message.)
        const auto terrain_fault_words = [&](const std::string& name) {
            const auto fault = g->content_->terrain_fault(name);
            return fault.empty() ? std::string() : ": " + fault;
        };
        if (const std::string terrain = entry.value("terrain", ""); !terrain.empty()) {
            if (!g->content_->terrain(terrain))
                return fail(
                    errc::not_found,
                    core::tr("campaign.dialog_json_terrain_conversation_species",
                             {conversations, terrain, whose, terrain_fault_words(terrain)}));
            g->talks_part().talk_terrains[species] = terrain;
            g->talks_part().talk_terrain_numbers[species] = entry.value("terrain_number", 1);
            // (And the terrain of the same conversation as a call between ships.)
            if (const std::string ship = entry.value("ship_terrain", ""); !ship.empty()) {
                if (!g->content_->terrain(ship))
                    return fail(errc::not_found,
                                core::tr("campaign.dialog_json_ship_terrain_conversation",
                                         {conversations, ship, whose, terrain_fault_words(ship)}));
                const auto hall = g->content_->terrain(terrain);
                const auto aboard = g->content_->terrain(ship);
                if (hall->width != aboard->width || hall->height != aboard->height)
                    return fail(errc::bad_format,
                                core::tr("campaign.dialog_json_ship_terrain_conversation_species",
                                         {conversations, ship, whose, terrain}));
                g->talks_part().talk_ship_terrains[species] = ship;
            }
        }
        g->talks_part().talk_font[species] = entry.value("font", named ? 0 : species % 100 - 2);
        g->talks_part().talk_graph[species] = graph;
        if (named)
            g->talks_part().named.emplace(own_name, species);
        g->talks_part().conversations[species] =
            std::make_shared<const dialog::conversation>(std::move(*conversation));
    }
    // The ships' stats: the game's book, then a mod's `ship_stats.json` changes what it names.
    if (const auto& book = g->content_->ships().ship_stats; !book.empty()) {
        auto read = combat::stats_book::from_text(book);
        if (!read)
            return std::unexpected(read.error());
        g->fights_part().ship_stats = std::move(*read);
    }
    if (files.exists("ship_stats.json")) {
        auto bytes = files.read("ship_stats.json");
        if (!bytes)
            return std::unexpected(bytes.error());
        auto changed = g->fights_part().ship_stats.with(
            {reinterpret_cast<const char*>(bytes->data()), bytes->size()});
        if (!changed)
            return std::unexpected(changed.error());
        g->fights_part().ship_stats = std::move(*changed);
    }
    g->load_ship_assets();
    g->load_trade_page();
    g->load_engine_room();
    g->load_talk_tables();
    g->serializers_ = world_serializers(
        [game = g.get()]() -> const system_layout& { return game->data().systems; });
    // (A game without trade has no hold to save, a game without mining no stock of ore.)
    if (g->has_subsystem(subsystem_names::trade))
        trade::add_cargo_serializer(g->serializers_,
                                    [game = g.get()] { return game->data().items; });
    if (g->has_subsystem(subsystem_names::mining))
        survey::add_mining_serializer(
            g->serializers_, [game = g.get()] { return game->data().systems.kinds.size(); },
            [game = g.get()] {
                std::vector<std::string> names;
                if (game->data().systems.declared)
                    for (const auto& kind : game->data().systems.kinds)
                        names.push_back(kind.name);
                return names;
            });
    return g;
}

/// The trading page: its picture and sheet, and its layout record's places and words.
void campaign::load_trade_page() {
    const auto& from = content_->trading().page;
    if (!from)
        return;
    const auto load_picture = [&](const std::string& name) {
        return name.empty() ? nullptr : content_->picture(name);
    };
    auto a = from->page;
    const auto &sheet_name = a.layout.sheet, &backdrop_name = a.layout.backdrop;
    a.sheet = load_picture(sheet_name);
    a.backdrop = load_picture(backdrop_name);
    // (the page's colours are its backdrop's, or else its sheet's, over the game's)
    const content::image* coloured = a.backdrop && a.backdrop->pal ? a.backdrop.get()
                                     : a.sheet && a.sheet->pal     ? a.sheet.get()
                                                                   : nullptr;
    // (With both in full colour the page's colours are the game's. Colours that cannot be read have
    // stopped the game already.)
    content::image of_game;
    if (!coloured)
        if (const auto colours = content_->game_colours(); colours && *colours)
            of_game.pal = **colours, coloured = &of_game;
    if (!a.sheet || !a.backdrop || !coloured) {
        if (std::getenv("STARSPEED_DEBUG"))
            std::fputs(
                core::tr("campaign.trade_page_pictures_not_loaded", {sheet_name, backdrop_name})
                    .c_str(),
                stderr);
        return;
    }
    a.palette = ship_part().ship_assets ? ship_part().ship_assets->palette : *coloured->pal;
    for (int i = coloured->pal_first; i <= coloured->pal_last && i < 256; ++i)
        a.palette.colors[static_cast<std::size_t>(i)] =
            coloured->pal->colors[static_cast<std::size_t>(i)];
    // The page's two fonts, as its layout names them.
    const auto font_of =
        [&](const screens::trade_page_layout::font_ref& ref) -> std::optional<content::font> {
        auto fonts = content_->fonts(ref.name);
        if (!fonts || ref.index < 0 || static_cast<std::size_t>(ref.index) >= fonts->size())
            return std::nullopt;
        return (*fonts)[static_cast<std::size_t>(ref.index)];
    };
    const auto label_font = font_of(a.layout.label_font),
               button_font = font_of(a.layout.button_font);
    if (!label_font || !button_font) {
        if (std::getenv("STARSPEED_DEBUG"))
            std::fputs(core::tr("campaign.trade_page_fonts_not_loaded",
                                {a.layout.label_font.name, a.layout.button_font.name})
                           .c_str(),
                       stderr);
        return;
    }
    a.label_font = *label_font;
    a.button_font = *button_font;
    if (a.labels.size() < (a.layout.one_page ? 1 : 2) * a.layout.page_buttons() ||
        a.layout.value_bar.marker_places.size() < 3 ||
        (a.layout.values_view && a.value_labels.size() < 4)) {
        if (std::getenv("STARSPEED_DEBUG"))
            std::fputs(core::tr("campaign.trade_page_labels_places",
                                {a.labels.size(), a.layout.value_bar.marker_places.size()})
                           .c_str(),
                       stderr);
        return;
    }
    trade_part().trade_ui = std::move(a);
}

/// The tables of the translator display's panel (its places, the key moves between them).
void campaign::load_talk_tables() {
    const auto& from = content_->translator();
    talks_part().talk_layout = from.layout;
}

/// The engine room: its layout record, with the pictures and the font it names (a backdrop with its
/// own colours is needed). The room is left out when one of them is not there.
void campaign::load_engine_room(bool full_colour) {
    auto parts = engine_room_parts(*content_, full_colour);
    if (!parts)
        return;
    auto& a = *parts;
    if (ship_part().ship_assets)
        a.palette = ship_part().ship_assets->palette;
    for (int i = a.backdrop->pal_first; i <= a.backdrop->pal_last && i < 256; ++i)
        a.palette.colors[static_cast<std::size_t>(i)] =
            a.backdrop->pal->colors[static_cast<std::size_t>(i)];
    ship_part().engine_ui = std::move(a);
}

/// The 3D ship models, their palette and colour table, and the trigonometry the renderer needs.
/// Missing pieces just leave the ship viewer out.
void campaign::load_ship_assets() {
    const auto& tables = content_->ships();
    fit_ship_to_game();
    // (The file dialog's words are wanted without the ship's tables too: a game that lays its
    // window pages out without the cockpit has the dialog.)
    dialog_words_ = content_->screens().file_dialog;
    if (!tables.angles)
        return;
    if (tables.flight_math)
        fights_part().flight_math = tables.flight_math;
    if (tables.shield_box)
        fights_part().shield_box = tables.shield_box;
    if (const auto& boxes = tables.hit_boxes)
        fights_part().hit_boxes =
            boxes->listed
                ? std::make_shared<const combat::hit_boxes>(*boxes->listed)
                : std::make_shared<const combat::hit_boxes>(
                      boxes->bytes, boxes->base,
                      static_cast<std::uint16_t>(boxes->base + fights_part().hit_box_table));
    if (tables.weapons)
        fights_part().weapon_stats = tables.weapons;
    else if (!data().fight_shape.launch_types.empty()) // (a game's own kinds of launched craft)
        fights_part().weapon_stats =
            std::make_shared<const combat::weapon_stats>(data().fight_shape.launch_types);
    // The numbers species are built from (their makers build them when a fight is made).
    fights_part().species_files = tables.species.data;
    fights_part().fight_ready = tables.species.fights;
    backdrop_animation_ = content_->opening().backdrop_animation;
    intro_pictures_ = content_->opening().pictures;
    const auto& names = content_->names();
    third_names_ = names.third_cluster;
    ending_part().fourth_names = names.fourth_cluster;
    delivery_names_ = names.delivery;
    const auto& fight = content_->fight();
    ship_part().pod_home_text = fight.pod_needs_home;
    detail_text_ = fight.detail_level;
    frame_rate_text_ = fight.frame_rate;
    probe_launched_text_ = fight.probe_launched;
    probe_no_reply_text_ = fight.probe_no_reply;
    hail_no_reply_text_ =
        fight.hail_no_reply.empty() ? core::tr("campaign.no_reply_hail") : fight.hail_no_reply;
    probe_none_text_ = fight.probe_none;
    fleet_near_text_ =
        fight.fleet_near.empty() ? core::tr("campaign.fleet_near") : fight.fleet_near;
    hold_on_text_ = fight.hold_on;
    hold_off_text_ = fight.hold_off;
    assist_on_text_ = fight.assist_on;
    assist_off_text_ = fight.assist_off;
    leash_text_ = fight.leash;
    recall_on_text_ = fight.recall_on;
    recall_off_text_ = fight.recall_off;
    recall_failed_text_ = fight.recall_failed;
    gunner_text_ = fight.gunner;
    wingman_text_ = fight.wingman;
    wingman_tug_text_ = fight.wingman_tug;
    docked_text_ = fight.docked;
    port_words_ = fight.port_readout;
    undock_hint_text_ = fight.undock_hint.empty() ? std::string("%s undocks.") : fight.undock_hint;
    board_hint_text_ =
        fight.board_hint.empty() ? core::tr("campaign.s_goes_aboard") : fight.board_hint;
    const auto said = [](const std::string& given, const std::string& english) {
        return given.empty() ? english : given;
    };
    hoist_words_ = {said(fight.hoist.name, "Hoist"),
                    said(fight.hoist.fleet, core::tr("campaign.you_cannot_leave_helm_while")),
                    said(fight.hoist.drive, core::tr("campaign.you_cannot_leave_helm_drive")),
                    said(fight.hoist.craft, core::tr("campaign.you_cannot_leave_helm_while_craft")),
                    said(fight.hoist.call, core::tr("campaign.you_cannot_leave_helm_during"))};
    undock_first_text_ = fight.undock_first.empty() ? core::tr("campaign.undock_first_s_undocks")
                                                    : fight.undock_first;
    hull_text_ = {fight.hull_hit,        fight.hull_low,       fight.hull_breached,
                  fight.destroyed_title, fight.destroyed_load, fight.destroyed_menu,
                  fight.destroyed_quit};
    window_view_text_ = fight.window_views;
    view_label_text_ = {fight.view_fore, fight.view_starboard, fight.view_aft, fight.view_port,
                        fight.view_turret};
    const auto& screen_words = content_->screens();
    menu_words_ = screen_words.menus.cockpit;
    word_pages_ = screen_words.menus.pages;
    dialog_words_ = screen_words.file_dialog;
    ending_part().status_words = screen_words.status.words;
    ending_part().congratulation = screen_words.status.congratulation;
    ending_part().status_goals = screen_words.status.goals;
    ending_part().status_divisors = screen_words.status.divisors;
    ending_part().status_picture_name = screen_words.status.icons_picture;
    mining_part().mine_words = screen_words.chart.mine_refusals;
    species_symbols_ = names.symbols;
    chart_part().chart_text = screen_words.chart.labels;
    talks_part().teleported_words = screen_words.journey.teleported;
    travel_part().travel_text = screen_words.journey.lines;
    fights_part().former_text = fight.former_name;
    fights_part().new_text = fight.new_name;
    trading().special_tables() = content_->trading().talk_tables;
    if (!names.emptied.name.empty())
        talks_part().emptied.name = names.emptied.name;
    if (names.emptied.mark)
        talks_part().emptied.header_byte = *names.emptied.mark;
    talks_part().talk_names = names.given_in_talks;
    const auto& ending = content_->ending();
    ending_part().ending_presence = ending.presence;
    ending_part().ending_picture_name = ending.picture;
    ending_part().ending_program_words = ending.words;
    ending_part().layout = ending.layout;
    const auto& cockpit = content_->cockpit();
    fights_part().cockpit_name = cockpit.picture;
    fights_part().cockpit_view_name = cockpit.full_colour;
    ship_part().viewer_species = tables.viewer.species;
    ship_part().viewer_pitch = tables.viewer.pitch;
    ship_part().viewer_space = tables.viewer.space;
    ship_part().viewer_loop = tables.viewer.loop;
    ship_part().viewer_hand = tables.viewer.hand;
    if (cockpit.stars)
        fights_part().star_tables = *cockpit.stars;
    fights_part().lights = cockpit.lights;
    for (std::size_t i = 0; i < ship_part().gauge_bars.size() && i < cockpit.gauge_bars.size(); ++i)
        ship_part().gauge_bars[i] = static_cast<std::uint8_t>(cockpit.gauge_bars[i]);
    for (std::size_t i = 0; i < ship_part().system_names.size() && i < cockpit.system_names.size();
         ++i)
        ship_part().system_names[i] = cockpit.system_names[i];
    for (std::size_t i = 0; i < fights_part().glow_shades.size() && i < cockpit.glow_shades.size();
         ++i)
        fights_part().glow_shades[i] = cockpit.glow_shades[i];
    if (cockpit.blink)
        fights_part().blink_tables = *cockpit.blink;
    if (cockpit.radar)
        fights_part().radar_tables = *cockpit.radar;
    fights_part().bracket_picture_name = cockpit.bracket_picture;
    fights_part().scenery = cockpit.scenery;
    refit_text_ = screen_words.refit.done;
    doors_picture_name_ = screen_words.refit.doors_picture;
    read_approach_lines();
    fights_part().combat_messages[4] = fight.demand.refused;
    fights_part().combat_messages[5] = fight.demand.first_half;
    fights_part().combat_messages[6] = fight.demand.second_half;
    fights_part().combat_messages[7] = fight.demand.met;
    fights_part().combat_messages[8] = fight.surrender;
    fights_part().combat_messages[9] = fight.fleet_gone;
    fights_part().combat_messages[10] = fight.fleet_destroyed;
    fights_part().salvage_table = fight.salvage;
    if (tables.new_ship && !data().ship_layout)
        ships().player_model() = ships().escape_model() = combat::ship_holder(*tables.new_ship);
    if (!tables.angles->trig)
        return;
    const auto models = content_->model_set("ships");
    if (!models)
        return;
    if (const auto colours = content_->colours("ships")) {
        screens::ship_view_screen::assets a;
        a.models = models;
        a.trig = tables.angles->trig;
        a.palette = colours->colors;
        // In the 256-colour mode a model's colour numbers are palette numbers as they are (the
        // original's tables that remap them are for its CGA and EGA modes).
        for (int i = 0; i < 256; ++i)
            a.colours[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(i);
        a.title = "SHIP";
        ship_part().ship_assets = std::move(a);
    }
}

bool campaign::new_menus() const {
    return pack_ && preferences_ && preferences_->values().menus.new_pages;
}

void campaign::set_preferences(std::shared_ptr<preferences> kept) {
    preferences_ = std::move(kept);
    preferences_->listen([this, layer = std::string()](const settings::settings& s) mutable {
        *airplane_control_ = s.controls.airplane;
        *detail_ = s.video.detail;
        *hit_effects_ = s.video.hit_effects;
        *antialias_ = s.video.antialias;
        *lights_ = s.video.lights;
        *view_label_ = s.video.view_label;
        using way = screens::cinematic_choice::way;
        cinematic_choice_->views = s.video.cinematic == settings::cinematic_way::steer  ? way::steer
                                   : s.video.cinematic == settings::cinematic_way::look ? way::look
                                                                                        : way::off;
        cinematic_choice_->automatic = s.video.cinematic_auto;
        cinematic_choice_->free_camera = s.video.free_camera;
        cinematic_choice_->mouse_speed = s.controls.mouse_speed;
        cinematic_choice_->airplane = s.controls.airplane;
        cinematic_choice_->ticks_per_second = std::max(1, s.simulation.tick_rate);
        *field_of_view_ = s.video.field_of_view;
        flight_tuning_->mouse_speed = s.controls.mouse_speed;
        // (A name that is no layer's leaves the fights the original's.)
        if (s.controls.flight != layer) {
            layer = s.controls.flight;
            flight_controls_ = flight_layers_->find(layer, flight_tuning_);
            ++controls_serial_;
        }
    });
}

void campaign::read_approach_lines() {
    // They are kept in the order of `fight_message`; the second refusal, which only some games
    // have, comes after the other messages.
    const auto& fight = content_->fight();
    const auto& approach =
        data().rules.warning_first_refusals ? fight.from_the_warning : fight.from_the_hail;
    if (!approach)
        return;
    for (std::size_t i = 0; i < approach->lines.size(); ++i)
        fights_part().combat_messages[i] = approach->lines[i];
    fights_part().combat_messages[11] = approach->second_refusal;
}

std::vector<std::string> campaign::inherited_rules() const {
    auto names = common::inherited_rules(*services_);
    // (The ship's rules are used only by a game that gives its own ship.)
    if (!data().ship_layout)
        std::erase(names, std::string("ship_rules"));
    // (The numbers a fight is made of are data, not a service: a game with its own rules has the
    // originals' until it gives them all.)
    if (data().program.own_rules && !data().fight_numbers.complete())
        names.emplace_back("fight_numbers");
    if (data().program.own_rules && !data().ship.complete())
        names.emplace_back("ship_shape");
    if (data().program.own_rules && !data().fight_shape.complete())
        names.emplace_back("fight_shape");
    return names;
}

void campaign::use_game_data(const hooks::game_data& data) {
    data_ = &data;
    fit_trade_to_items(trading(), data);
    fit_ship_to_game();
    read_approach_lines();
    // (A species' row is indexed by its number less 2; a game's own species may be more than the
    // content has rows for.)
    for (const auto& species : data.species_list)
        while (species.number >= 2 &&
               trading().prices().size() < static_cast<std::size_t>(species.number - 1))
            trading().prices().emplace_back(data.items->size());
    for (const auto& species : data.species_list) {
        const auto row = data.prices.find(species.name);
        const auto at = static_cast<std::size_t>(species.number - 2);
        if (row != data.prices.end() && at < trading().prices().size())
            trading().prices()[at] = row->second;
    }
    // (A talk's offer is a whole row, the sell prices and then the buy prices.)
    for (const auto& [name, row] : data.talk_prices) {
        auto& bytes = trading().special_tables()["special." + name];
        bytes = row.sells;
        bytes.insert(bytes.end(), row.buys.begin(), row.buys.end());
    }
}

} // namespace starspeed::games::common
