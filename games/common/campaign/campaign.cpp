#include "games/common/campaign/game_data_files.h"
#include "games/common/campaign/game_internal.h"
#include "games/common/combat/moonchi.h"
#include "games/common/combat/trajan.h"
#include "games/common/combat/vitagen.h"
#include "games/common/controls/catalog.h"
#include "games/common/old_names.h"
#include "games/common/preferences.h"
#include "games/common/supply/original_content.h"
#include "games/common/world/species_ids.h"

namespace starspeed::games::common {

core::result<std::unique_ptr<campaign>>
campaign::load(const vfs::vfs& files, const std::filesystem::path& save_dir, core::shared_rng chance) {
    auto detected = import::detect_game(files);
    if (!detected)
        return std::unexpected(detected.error());
    // (Both games run on this engine, each fed from its own program file, models and data.)
    if (detected->build->module_id.empty())
        return fail(errc::unsupported,
                    "the pack for " + detected->build->description + " is not written yet");
    auto shipped = shipped_game_data(detected->build->module_id);
    if (!shipped)
        return std::unexpected(shipped.error());
    // The game's words and tables.
    auto made = supply::read_original_content(files, *detected);
    if (!made)
        return std::unexpected(made.error());
    return load_with(files, save_dir, {detected->build->id, std::move(*shipped), std::move(*made)},
                     std::move(chance));
}

core::result<std::unique_ptr<campaign>> campaign::load_with(const vfs::vfs& files,
                                                            const std::filesystem::path& save_dir,
                                                            start from, core::shared_rng chance) {
    std::unique_ptr<campaign> g(new campaign);
    g->rng_ = std::move(chance);
    g->files_ = &files;
    g->save_dir_ = save_dir;
    g->build_id_ = std::move(from.build_id);
    g->own_data_ = std::move(from.data);
    g->hit_box_table_ = g->own_data_.program.hit_box_table;
    const std::string conversations = g->own_data_.program.conversations;
    g->content_ = std::move(from.content);
    g->strings_ = g->content_->strings();

    // Trade: each species' price row, and the ship's starting cargo.
    const auto& trading = g->content_->trading();
    g->prices_ = trading.prices;
    g->starting_goods_ = trading.starting_goods;
    g->spare_cell_ = trading.spare_cells;

    // The body font: the second font of SPACE.FNT.
    auto fonts = g->content_->fonts("body");
    if (!fonts)
        return std::unexpected(fonts.error());
    if (fonts->size() < 2 || (*fonts)[1].glyphs.empty())
        return fail(errc::bad_format, "the body font cannot be used");
    g->font_ = (*fonts)[1];
    g->message_font_ = (*fonts)[0];

    // The species that can be talked to: each has a dialogue file and a state machine transcribed
    // from the original; `species.json` lists them.
    const auto index =
        conversations.empty()
            ? nlohmann::json::array()
            : nlohmann::json::parse(dialog_text(files, conversations), nullptr, false);
    if (!index.is_array())
        return fail(errc::bad_format, "dialog/" + conversations + ".json is not a list");
    if (const auto old = old_names::used_in(index); !old.empty())
        return fail(errc::bad_format, std::string("dialog/") + conversations + ".json: '" + old +
                                          "' is now '" + old_names::renamed(old) + "'");
    for (const auto& entry : index) {
        const int species = entry.value("cluster", 1) * 100 + entry.value("species", 0);
        const std::string file = entry.value("bin", "");
        const std::string graph = entry.value("graph", "");
        auto said = g->content_->dialogue(file);
        if (!said)
            continue; // this copy of the game does not have the species' dialogue file
        auto& parsed = *said;
        if (!parsed)
            return fail(parsed.error().code, file + ": " + parsed.error().message);
        auto conversation = dialog::parse_conversation(
            nlohmann::json::parse(dialog_text(files, graph), nullptr, false));
        if (!conversation)
            return fail(conversation.error().code,
                        graph + " conversation: " + conversation.error().message);
        g->dialog_files_[species] = std::make_shared<const formats::dialog_bin>(std::move(*parsed));
        g->talk_scenes_[species] = entry.value("pan", "");
        g->talk_font_[species] = entry.value("font", species % 100 - 2);
        g->talk_graph_[species] = graph;
        g->conversations_[species] =
            std::make_shared<const dialog::conversation>(std::move(*conversation));
    }
    // The ships' stats: a mod's `ship_stats.json` changes what it names.
    if (files.exists("ship_stats.json")) {
        auto bytes = files.read("ship_stats.json");
        if (!bytes)
            return std::unexpected(bytes.error());
        auto changed = g->ship_stats_.with({reinterpret_cast<const char*>(bytes->data()), bytes->size()});
        if (!changed)
            return std::unexpected(changed.error());
        g->ship_stats_ = std::move(*changed);
    }
    g->load_ship_assets();
    g->load_trade_page();
    g->load_engine_room();
    g->load_talk_tables();
    g->serializers_ = world_serializers();
    trade::add_cargo_serializer(g->serializers_);
    survey::add_mining_serializer(g->serializers_);
    return g;
}

/// The original's trading page: its picture and sheet, the places it puts things at and its words.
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
    if (!a.sheet || !a.backdrop || !coloured) {
        if (std::getenv("STARSPEED_DEBUG"))
            std::fprintf(stderr, "trade page: pictures '%s' '%s' not loaded\n", sheet_name.c_str(), backdrop_name.c_str());
        return;
    }
    a.palette = ship_assets_ ? ship_assets_->palette : *coloured->pal;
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
            std::fprintf(stderr, "trade page: fonts '%s' and '%s' not loaded\n",
                         a.layout.label_font.name.c_str(), a.layout.button_font.name.c_str());
        return;
    }
    a.label_font = *label_font;
    a.button_font = *button_font;
    if (a.labels.size() < 12 || a.layout.value_bar.marker_places.size() < 13 ||
        a.value_labels.size() < 4) {
        if (std::getenv("STARSPEED_DEBUG"))
            std::fprintf(stderr, "trade page: %zu labels, %zu places\n", a.labels.size(),
                         a.layout.value_bar.marker_places.size());
        return;
    }
    trade_ui_ = std::move(a);
}

/// The tables of the translator display's panel (its places, the key moves between them).
void campaign::load_talk_tables() {
    const auto& from = content_->translator();
    talk_layout_ = from.layout;
    talk_regions_ = from.old_regions;       // TEMPORARY
    talk_classes_ = from.old_classes;       // TEMPORARY
    talk_navigation_ = from.old_navigation; // TEMPORARY
}

/// The engine room: its layout record, with the pictures and the font it names (a backdrop with its
/// own colours is needed). The room is left out when one of them is not there.
void campaign::load_engine_room() {
    const auto& from = content_->engine_room();
    if (!from)
        return;
    const auto load_picture = [&](const std::string& name) {
        return name.empty() ? nullptr : content_->picture(name);
    };
    screens::engine_room::assets a;
    static_cast<screens::engine_room_layout&>(a) = from->layout;
    a.backdrop = load_picture(a.pictures.backdrop);
    a.sheet_a = load_picture(a.pictures.sheet_a);
    a.sheet_b = load_picture(a.pictures.sheet_b);
    if (!a.backdrop || !a.sheet_a || !a.sheet_b || !a.backdrop->pal)
        return;
    const auto fonts = content_->fonts(a.text_font.name);
    if (!fonts || a.text_font.index < 0 ||
        static_cast<std::size_t>(a.text_font.index) >= fonts->size())
        return;
    a.font = (*fonts)[static_cast<std::size_t>(a.text_font.index)];
    a.palette = ship_assets_ ? ship_assets_->palette : *a.backdrop->pal;
    for (int i = a.backdrop->pal_first; i <= a.backdrop->pal_last && i < 256; ++i)
        a.palette.colors[static_cast<std::size_t>(i)] =
            a.backdrop->pal->colors[static_cast<std::size_t>(i)];
    engine_ui_ = std::move(a);
}

/// The 3D ship models, their palette and colour table, and the trigonometry the renderer needs.
/// Missing pieces just leave the ship viewer out.
void campaign::load_ship_assets() {
    const auto& tables = content_->ships();
    // (The file dialog's words are wanted without the ship's tables too: a game that lays its
    // window pages out without the cockpit has the dialog.)
    dialog_words_ = content_->screens().file_dialog;
    if (!tables.angles)
        return;
    if (tables.flight_math)
        flight_math_ = tables.flight_math;
    if (tables.shield_box)
        shield_box_ = tables.shield_box;
    if (const auto& boxes = tables.hit_boxes)
        hit_boxes_ = std::make_shared<const combat::hit_boxes>(
            boxes->bytes, boxes->base, static_cast<std::uint16_t>(boxes->base + hit_box_table_));
    if (tables.weapons)
        weapon_stats_ = tables.weapons;
    const auto& fought = tables.species;
    if (fought.brood)
        brood_ = std::make_shared<const combat::brood>(*fought.brood);
    // The species built from the player's data files, by name.
    game_species_ = {};
    const auto from_game = [this](const char* name,
                                  std::shared_ptr<const combat::enemy_species> rules) {
        game_species_.add(name,
                          [rules = std::move(rules)](const combat::stats_book&) { return rules; });
    };
    if (brood_)
        from_game("brood", brood_);
    if (fought.drones)
        drone_species_ = std::make_shared<const combat::automata>(*fought.drones);
    if (drone_species_)
        from_game("automata", drone_species_);
    if (fought.delivery)
        from_game("trajan", std::make_shared<const combat::trajan>(*fought.delivery));
    if (fought.lights)
        from_game("vitagen", std::make_shared<const combat::vitagen>(
                                 *fought.lights, combat::vitagen::standard_stats(ship_stats_)));
    if (fought.counts)
        from_game("moonchi", std::make_shared<const combat::moonchi>(
                                 *fought.counts, combat::moonchi::standard_stats(ship_stats_)));
    backdrop_animation_ = content_->opening().backdrop_animation;
    intro_pictures_ = content_->opening().pictures;
    const auto& names = content_->names();
    brood_colony_name_ = names.reclaimed_colony;
    second_names_ = names.second_cluster;
    third_names_ = names.third_cluster;
    fourth_names_ = names.fourth_cluster;
    trajan_names_ = names.delivery;
    const auto& fight = content_->fight();
    pod_home_text_ = fight.pod_needs_home;
    detail_text_ = fight.detail_level;
    frame_rate_text_ = fight.frame_rate;
    probe_launched_text_ = fight.probe_launched;
    probe_no_reply_text_ = fight.probe_no_reply;
    const auto& screen_words = content_->screens();
    menu_words_ = screen_words.menus.cockpit;
    word_pages_ = screen_words.menus.pages;
    dialog_words_ = screen_words.file_dialog;
    status_words_ = screen_words.status.words;
    congratulation_ = screen_words.status.congratulation;
    status_goals_ = screen_words.status.goals;
    status_divisors_ = screen_words.status.divisors;
    status_picture_name_ = screen_words.status.icons_picture;
    mine_words_ = screen_words.chart.mine_refusals;
    talk_words_ = names.talk_words;
    cicis_words_ = names.cicis_words;
    dignee_titles_ = names.dignee_titles;
    dignee_world_ = names.dignee_world;
    species_symbols_ = names.symbols;
    if (names.symbols.size() > 2)
        brood_symbol_ = names.symbols[2]; // (the Broodmasters are species 2)
    chart_text_ = screen_words.chart.labels;
    teleported_words_ = screen_words.journey.teleported;
    travel_text_ = screen_words.journey.lines;
    former_text_ = fight.former_name;
    new_text_ = fight.new_name;
    trade_tables_ = content_->trading().talk_tables;
    for (const auto& [naming, system] :
         {std::pair<const supply::system_naming*, founded_system*>{&names.founded, &founded_},
          {&names.gift_base, &gift_base_}}) {
        if (!naming->name.empty())
            system->name = naming->name;
        if (naming->mark)
            system->header_byte = *naming->mark;
    }
    if (!names.emptied.name.empty())
        emptied_.name = names.emptied.name;
    if (names.emptied.mark)
        emptied_.header_byte = *names.emptied.mark;
    didin_colony_name_ = names.settled_colony;
    talk_names_ = names.given_in_talks;
    const auto& ending = content_->ending();
    ending_presence_ = ending.presence;
    ending_picture_name_ = ending.picture;
    ending_program_words_ = ending.words;
    ending_layout_ = ending.layout;
    const auto& cockpit = content_->cockpit();
    cockpit_name_ = cockpit.picture;
    viewer_species_ = tables.viewer.species;
    viewer_pitch_ = tables.viewer.pitch;
    if (cockpit.stars)
        star_tables_ = *cockpit.stars;
    lights_ = cockpit.lights;
    for (std::size_t i = 0; i < gauge_bars_.size() && i < cockpit.gauge_bars.size(); ++i)
        gauge_bars_[i] = static_cast<std::uint8_t>(cockpit.gauge_bars[i]);
    for (std::size_t i = 0; i < system_names_.size() && i < cockpit.system_names.size(); ++i)
        system_names_[i] = cockpit.system_names[i];
    for (std::size_t i = 0; i < glow_shades_.size() && i < cockpit.glow_shades.size(); ++i)
        glow_shades_[i] = cockpit.glow_shades[i];
    if (cockpit.blink)
        blink_tables_ = *cockpit.blink;
    if (cockpit.radar)
        radar_tables_ = *cockpit.radar;
    bracket_picture_name_ = cockpit.bracket_picture;
    refit_text_ = screen_words.refit.done;
    doors_picture_name_ = screen_words.refit.doors_picture;
    read_approach_lines();
    combat_messages_[4] = fight.demand.refused;
    combat_messages_[5] = fight.demand.first_half;
    combat_messages_[6] = fight.demand.second_half;
    combat_messages_[7] = fight.demand.met;
    combat_messages_[8] = fight.surrender;
    combat_messages_[9] = fight.fleet_gone;
    combat_messages_[10] = fight.fleet_destroyed;
    salvage_table_ = fight.salvage;
    if (tables.new_ship)
        player_ship_ = new_ship_ = *tables.new_ship;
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
        ship_assets_ = std::move(a);
    }
}

void campaign::set_preferences(std::shared_ptr<preferences> kept) {
    preferences_ = std::move(kept);
    preferences_->listen([this, layer = std::string()](const settings::settings& s) mutable {
        *airplane_control_ = s.controls.airplane;
        *detail_ = s.video.detail;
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
    // They are kept in the order of `world::message`; the second refusal, which only some games
    // have, comes after the other messages.
    const auto& fight = content_->fight();
    const auto& approach =
        data().rules.warning_first_refusals ? fight.from_the_warning : fight.from_the_hail;
    if (!approach)
        return;
    for (std::size_t i = 0; i < approach->lines.size(); ++i)
        combat_messages_[i] = approach->lines[i];
    combat_messages_[11] = approach->second_refusal;
}

void campaign::use_game_data(const hooks::game_data& data) {
    data_ = &data;
    read_approach_lines();
    for (const auto& species : data.species_list) {
        const auto row = data.prices.find(species.name);
        const auto at = static_cast<std::size_t>(species.number - 2);
        if (row != data.prices.end() && at < prices_.size())
            prices_[at] = row->second;
    }
}

} // namespace starspeed::games::common
