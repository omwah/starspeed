#include "games/common/preferences.h"
#include "games/common/controls/catalog.h"
#include "games/common/campaign/game_internal.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/combat/moonchi.h"
#include "games/common/combat/trajan.h"
#include "games/common/combat/vitagen.h"
#include "games/common/old_names.h"

namespace starspeed::games::common {

core::result<std::unique_ptr<campaign>>
campaign::load(const vfs::vfs& files, const std::filesystem::path& save_dir, core::shared_rng chance) {
    auto detected = import::detect_game(files);
    if (!detected)
        return std::unexpected(detected.error());
    // (Hyperspeed's fights are the same engine, fed from its own program file and its own models:
    // this loads for it only as far as a fight needs.)
    const auto profile = game_profile::for_build(detected->build->id);
    if (!profile)
        return fail(errc::unsupported, "this is not Lightspeed; the pack for " +
                                           detected->build->description + " is not written yet");

    std::unique_ptr<campaign> g(new campaign);
    g->rng_ = std::move(chance);
    g->files_ = &files;
    g->save_dir_ = save_dir;
    g->build_id_ = detected->build->id;
    g->profile_ = *profile;
    g->hit_box_table_ = profile->hit_box_table;
    auto shipped = shipped_game_data(detected->build->module_id);
    if (!shipped)
        return std::unexpected(shipped.error());
    g->own_data_ = std::move(*shipped);

    // Text and tables from the program file.
    auto manifest = import::shipped_manifest(g->build_id_);
    if (!manifest)
        return std::unexpected(manifest.error());
    auto exe = files.read(detected->exe_name);
    if (!exe)
        return std::unexpected(exe.error());
    auto prog = formats::build_program_image(*exe);
    if (!prog)
        return std::unexpected(prog.error());
    auto content = import::extract_content(*prog, *manifest);
    if (!content)
        return std::unexpected(content.error());
    g->strings_ = std::move(content->strings);

    // Trade: each species' price row, and the ship's starting cargo from the program's initial grid.
    if (auto it = content->blobs.find("trade.price"); it != content->blobs.end()) {
        for (const auto& row : it->second) {
            auto parsed = trade::price_row::from_bytes(row);
            if (!parsed)
                return std::unexpected(parsed.error());
            g->prices_.push_back(*parsed);
        }
    }
    if (auto grid = content->blobs.find("trade.start_grid");
        grid != content->blobs.end() && !grid->second.empty()) {
        const auto& bytes = grid->second[0];
        const auto& slots = content->tables["trade.item_slot"];
        for (std::size_t item = 0;
             item < static_cast<std::size_t>(trade::component_count) && item < slots.rows.size();
             ++item) {
            const auto group = static_cast<std::size_t>(slots.integer(item, "group")),
                       slot = static_cast<std::size_t>(slots.integer(item, "slot"));
            g->spare_cell_[item] = group * 11 + slot;
            const std::size_t at = group * 22 + slot * 2;
            if (at + 1 < bytes.size())
                g->starting_goods_.components[item] = bytes[at] | bytes[at + 1] << 8;
        }
    }

    // The body font: the second font of SPACE.FNT.
    auto fnt_bytes = read_file(files, "space.fnt");
    if (!fnt_bytes)
        return std::unexpected(fnt_bytes.error());
    auto fonts = formats::parse_fnt(*fnt_bytes);
    if (!fonts)
        return std::unexpected(fonts.error());
    if (fonts->size() < 2 || (*fonts)[1].glyphs.empty())
        return fail(errc::bad_format, "space.fnt has no usable font");
    g->font_ = (*fonts)[1];
    g->message_font_ = (*fonts)[0];

    // The species that can be talked to: each has a dialogue file and a state machine transcribed
    // from the original; `species.json` lists them.
    const auto index = nlohmann::json::parse(dialog_text(files, profile->dialog_set), nullptr, false);
    if (!index.is_array())
        return fail(errc::bad_format, "dialog/species.json is not a list");
    if (const auto old = old_names::used_in(index); !old.empty())
        return fail(errc::bad_format, std::string("dialog/") + profile->dialog_set + ".json: '" + old + "' is now '" +
                                          old_names::renamed(old) + "'");
    for (const auto& entry : index) {
        const int species = entry.value("cluster", 1) * 100 + entry.value("species", 0);
        const std::string file = entry.value("bin", "");
        const std::string graph = entry.value("graph", "");
        auto bin = files.read(file);
        if (!bin)
            continue; // this copy of the game does not have the species' dialogue file
        auto parsed = formats::parse_dialog_bin(*bin);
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
    g->load_ship_assets(*content);
    g->load_trade_page(*content);
    g->load_engine_room(*content);
    g->load_talk_tables(*content);
    g->serializers_ = world_serializers();
    trade::add_cargo_serializer(g->serializers_);
    survey::add_mining_serializer(g->serializers_);
    return g;
}

/// The original's trading page: its picture and sheet, the places it puts things at and its words.
void campaign::load_trade_page(const content::game_content& content) {
    auto blob = [&](const char* id) -> const core::byte_vector* {
        const auto it = content.blobs.find(id);
        return it == content.blobs.end() || it->second.empty() ? nullptr : &it->second[0];
    };
    auto words = [&](const char* id) {
        std::vector<int> out;
        if (const auto* b = blob(id))
            for (std::size_t i = 0; i + 1 < b->size(); i += 2)
                out.push_back(static_cast<std::int16_t>((*b)[i] | (*b)[i + 1] << 8));
        return out;
    };
    auto text = [&](const char* id) {
        std::string out;
        if (const auto* b = blob(id))
            for (const auto c : *b) {
                if (c == 0)
                    break;
                out.push_back(static_cast<char>(c));
            }
        return out;
    };
    screens::trade_page::assets a;
    for (const auto* id : {"trade.ui.sprites", "trade.ui.buttons", "trade.ui.left_slots"})
        if (!blob(id))
            return;
    const auto sheet_name = text("trade.ui.sheet"), backdrop_name = text("trade.ui.backdrop");
    auto load_picture = [&](const std::string& name) -> std::shared_ptr<const content::image> {
        if (name.empty())
            return nullptr;
        auto bytes = files_->read(name);
        if (!bytes)
            return nullptr;
        auto image = formats::load_pic_image(*bytes);
        return image ? std::make_shared<const content::image>(std::move(*image)) : nullptr;
    };
    a.sheet = load_picture(sheet_name);
    a.backdrop = load_picture(backdrop_name);
    if (!a.sheet || !a.backdrop || !a.backdrop->pal) {
        if (std::getenv("STARSPEED_DEBUG"))
            std::fprintf(stderr, "trade page: pictures '%s' '%s' not loaded\n", sheet_name.c_str(), backdrop_name.c_str());
        return;
    }
    a.palette = ship_assets_ ? ship_assets_->palette : *a.backdrop->pal;
    for (int i = a.backdrop->pal_first; i <= a.backdrop->pal_last && i < 256; ++i)
        a.palette.colors[static_cast<std::size_t>(i)] = a.backdrop->pal->colors[static_cast<std::size_t>(i)];
    a.label_font = message_font_;
    a.button_font = font_;
    auto cuts = [&](const char* id) {
        std::vector<screens::trade_page::cut> out;
        const auto w = words(id);
        for (std::size_t i = 0; i + 3 < w.size(); i += 4)
            out.push_back({w[i], w[i + 1], w[i + 2], w[i + 3]});
        return out;
    };
    auto places = [&](const char* id) {
        std::vector<screens::trade_page::place> out;
        const auto w = words(id);
        for (std::size_t i = 0; i + 1 < w.size(); i += 2)
            out.push_back({w[i], w[i + 1]});
        return out;
    };
    a.item_cuts = cuts("trade.ui.sprites");
    if (const auto* b = blob("trade.ui.item_picture"))
        for (const auto c : *b)
            a.item_picture.push_back(c);
    const auto buttons = words("trade.ui.buttons");
    for (std::size_t i = 0; i + 4 < buttons.size(); i += 5)
        a.buttons.push_back({{buttons[i], buttons[i + 1], buttons[i + 2], buttons[i + 3]}, buttons[i + 4]});
    if (const auto* b = blob("trade.ui.button_moves"))
        for (const auto c : *b)
            a.button_moves.push_back(static_cast<std::uint8_t>(c));
    const auto hits = words("trade.ui.resource_hits");
    for (std::size_t i = 0; i + 4 < hits.size(); i += 5)
        a.resource_hits.push_back({{hits[i], hits[i + 1], hits[i + 2], hits[i + 3]}, hits[i + 4]});
    a.left_slots = cuts("trade.ui.left_slots");
    a.right_slots = cuts("trade.ui.right_slots");
    a.offer_slots = places("trade.ui.offer_slots");
    a.request_slots = places("trade.ui.request_slots");
    a.left_resource_slots = places("trade.ui.left_resource_slots");
    a.right_resource_slots = places("trade.ui.right_resource_slots");
    a.offer_resource_slots = places("trade.ui.offer_resource_slots");
    a.request_resource_slots = places("trade.ui.request_resource_slots");
    a.marker_places = words("trade.ui.marker_places");
    for (int i = 0; i < 12; ++i)
        if (const auto* label = strings_.find("trade.ui.label." + std::to_string(i)))
            a.labels.push_back(*label);
    for (int i = 0; i < 4; ++i)
        if (const auto* label = strings_.find("trade.ui.resource_label." + std::to_string(i)))
            a.resource_labels.push_back(*label);
    for (int i = 0; i < 4; ++i)
        if (const auto* label = strings_.find("trade.ui.value_label." + std::to_string(i)))
            a.value_labels.push_back(*label);
    a.value_resource_slots = places("trade.ui.value_resource_slots");
    a.value_trade_words = text("trade.ui.value_trade_words");
    a.value_other = text("trade.ui.value_other");
    a.value_resource_words = text("trade.ui.value_resource_words");
    a.value_valued = text("trade.ui.value_valued");
    a.value_offered = text("trade.ui.value_offered");
    a.title = text("trade.ui.title");
    a.resource_title = text("trade.ui.resource_title");
    a.count_format = text("trade.ui.count_format");
    a.price_format = text("trade.ui.price_format");
    a.resource_count_format = text("trade.ui.resource_count_format");
    for (int i = 0; i < 23; ++i)
        if (const auto* name = strings_.find("item.name." + std::to_string(i)))
            a.item_names.push_back(*name);
    if (a.labels.size() < 12 || a.marker_places.size() < 13 || a.value_labels.size() < 4) {
        if (std::getenv("STARSPEED_DEBUG"))
            std::fprintf(stderr, "trade page: %zu labels, %zu places\n", a.labels.size(), a.marker_places.size());
        return;
    }
    trade_ui_ = std::move(a);
}

/// The tables of the translator display's panel (its places, the key moves between them).
void campaign::load_talk_tables(const content::game_content& content) {
    auto blob = [&](const char* id) {
        const auto it = content.blobs.find(id);
        return it == content.blobs.end() || it->second.empty() ? core::byte_vector{} : it->second[0];
    };
    talk_regions_ = blob("talk.regions");
    talk_places_ = blob("talk.places");
    talk_classes_ = blob("talk.classes");
    talk_navigation_ = blob("talk.navigation");
}

/// The original's engine room: its picture and sheets, where each piece is cut from, and the lists of frames.
void campaign::load_engine_room(const content::game_content& content) {
    auto blob = [&](const char* id) -> const core::byte_vector* {
        const auto it = content.blobs.find(id);
        return it == content.blobs.end() || it->second.empty() ? nullptr : &it->second[0];
    };
    auto text = [&](const char* id) {
        std::string out;
        if (const auto* b = blob(id))
            for (const auto c : *b) {
                if (c == 0)
                    break;
                out.push_back(static_cast<char>(c));
            }
        return out;
    };
    for (const auto* id : {"engine.ui.rects_a", "engine.ui.rects_b", "engine.ui.frames", "engine.ui.cells", "engine.ui.places"})
        if (!blob(id))
            return;
    auto load_picture = [&](const std::string& name) -> std::shared_ptr<const content::image> {
        if (name.empty())
            return nullptr;
        auto bytes = files_->read(name);
        if (!bytes)
            return nullptr;
        auto image = formats::load_pic_image(*bytes);
        return image ? std::make_shared<const content::image>(std::move(*image)) : nullptr;
    };
    screens::engine_room::assets a;
    a.backdrop = load_picture(text("engine.ui.backdrop"));
    a.sheet_a = load_picture(text("engine.ui.sheet_a"));
    a.sheet_b = load_picture(text("engine.ui.sheet_b"));
    if (!a.backdrop || !a.sheet_a || !a.sheet_b || !a.backdrop->pal)
        return;
    a.palette = ship_assets_ ? ship_assets_->palette : *a.backdrop->pal;
    for (int i = a.backdrop->pal_first; i <= a.backdrop->pal_last && i < 256; ++i)
        a.palette.colors[static_cast<std::size_t>(i)] = a.backdrop->pal->colors[static_cast<std::size_t>(i)];
    const auto cuts = [&](const char* id) {
        std::vector<screens::engine_room::cut> out;
        const auto& b = *blob(id);
        for (std::size_t i = 0; i + 7 < b.size(); i += 8) {
            const auto w = [&](std::size_t k) { return static_cast<std::int16_t>(b[i + k] | b[i + k + 1] << 8); };
            out.push_back({w(0), w(2), w(4), w(6)});
        }
        return out;
    };
    a.rects_a = cuts("engine.ui.rects_a");
    a.rects_b = cuts("engine.ui.rects_b");
    a.frames.assign(blob("engine.ui.frames")->begin(), blob("engine.ui.frames")->end());
    a.cells.assign(blob("engine.ui.cells")->begin(), blob("engine.ui.cells")->end());
    a.places.assign(blob("engine.ui.places")->begin(), blob("engine.ui.places")->end());
    const std::array<const char*, 5> hit_ids{"engine.ui.hits_0", "engine.ui.hits_1", "engine.ui.hits_2", "engine.ui.hits_3",
                                             "engine.ui.hits_4"};
    for (std::size_t g = 0; g < hit_ids.size(); ++g) {
        const auto* b = blob(hit_ids[g]);
        if (!b)
            return;
        for (std::size_t i = 0; i + 15 < b->size(); i += 16) {
            const auto w = [&](std::size_t k) { return static_cast<std::int16_t>((*b)[i + k] | (*b)[i + k + 1] << 8); };
            a.picks[g].push_back({{w(0), w(2), w(4), w(6)}, (*b)[i + 14]});
        }
    }
    if (const auto* z = blob("engine.ui.zones"))
        for (std::size_t i = 0; i + 9 < z->size(); i += 10) {
            const auto w = [&](std::size_t k) { return static_cast<std::int16_t>((*z)[i + k] | (*z)[i + k + 1] << 8); };
            a.zones.push_back({w(0), w(2), w(4), w(6)});
        }
    for (int i = 0; i < 7; ++i)
        if (const auto* t = strings_.find("engine.ui.zone_text." + std::to_string(i)))
            a.zone_text.push_back(*t);
    if (const auto* w = blob("engine.ui.words")) {
        std::string word;
        for (const auto c : *w) {
            if (c == 0)
                a.words.push_back(std::move(word)), word.clear();
            else
                word.push_back(static_cast<char>(c));
        }
    }
    a.font = message_font_;
    engine_ui_ = std::move(a);
}

/// The 3D ship models, their palette and colour table, and the trigonometry the renderer needs.
/// Missing pieces just leave the ship viewer out.
void campaign::load_ship_assets(const content::game_content& content) {
    auto blob = [&](const char* id) -> const std::vector<core::byte_vector>* {
        const auto it = content.blobs.find(id);
        return it == content.blobs.end() ? nullptr : &it->second;
    };
    const auto* tables = blob("math.tables");
    const auto* octants = blob("math.octants");
    if (!tables || !octants || octants->empty())
        return;
    if (const auto* sine = blob("flight.sine");
        sine && !sine->empty() && (*sine)[0].size() >= flight::flight_math::table_bytes)
        flight_math_ = std::make_shared<const flight::flight_math>((*sine)[0]);
    if (const auto* box = blob("fight.shield_box"); box && !box->empty())
        if (auto catalog = formats::parse_model_catalog((*box)[0]); catalog && !catalog->objects.empty())
            shield_box_ = std::make_shared<const formats::model_catalog>(std::move(*catalog));
    if (const auto* boxes = blob("combat.hit_boxes"); boxes && !boxes->empty()) {
        const auto at = content.blob_offsets.find("combat.hit_boxes");
        const std::uint16_t base = at == content.blob_offsets.end() ? std::uint16_t{0} : at->second;
        hit_boxes_ = std::make_shared<const combat::hit_boxes>((*boxes)[0], base,
                                                               static_cast<std::uint16_t>(base + hit_box_table_));
    }
    if (const auto* weapons = blob("combat.player_weapons");
        weapons && !weapons->empty() && (*weapons)[0].size() >= combat::weapon_stats::bytes)
        weapon_stats_ = std::make_shared<const combat::weapon_stats>((*weapons)[0]);
    if (const auto* stats = blob("combat.brood_stats"); stats && !stats->empty())
        brood_ = std::make_shared<const combat::brood>((*stats)[0]);
    // The species built from the player's data files, by name.
    game_species_ = {};
    const auto from_game = [this](const char* name,
                                  std::shared_ptr<const combat::enemy_species> rules) {
        game_species_.add(name,
                          [rules = std::move(rules)](const combat::stats_book&) { return rules; });
    };
    if (brood_)
        from_game("brood", brood_);
    if (const auto* drones = blob("combat.drone_species_stats"); drones && !drones->empty())
        drone_species_ = std::make_shared<const combat::automata>((*drones)[0]);
    if (drone_species_)
        from_game("automata", drone_species_);
    if (const auto* stats = blob("combat.trajan_stats"); stats && !stats->empty())
        from_game("trajan", std::make_shared<const combat::trajan>((*stats)[0]));
    if (const auto* lights = blob("combat.vitagen_lights"); lights && !lights->empty())
        from_game("vitagen", std::make_shared<const combat::vitagen>(
                                 (*lights)[0], combat::vitagen::standard_stats(ship_stats_)));
    if (const auto* counts = blob("combat.moonchi_counts"); counts && !counts->empty())
        from_game("moonchi", std::make_shared<const combat::moonchi>(
                                 (*counts)[0], combat::moonchi::standard_stats(ship_stats_)));
    if (const auto* anim = blob("title.backdrop_animation"); anim && !anim->empty())
        for (const auto c :
             (*anim)[0]) { // the file's name: a NUL-ended string in the program's data
            if (c == 0)
                break;
            backdrop_animation_.push_back(static_cast<char>(c));
        }
    if (const auto* names = blob("intro.pictures"))
        for (const auto& row : *names) { // NUL-ended file names
            std::string name;
            for (const auto c : row) {
                if (c == 0)
                    break;
                name.push_back(static_cast<char>(c));
            }
            if (!name.empty())
                intro_pictures_.push_back(std::move(name));
        }
    if (const auto* words = blob("species.brood_colony"); words && !words->empty()) {
        const auto parts = split_strings((*words)[0]);
        if (!parts.empty())
            brood_colony_name_ = parts[0];
    }
    if (const auto* words = blob("species.second_names"); words && !words->empty())
        second_names_ = split_strings((*words)[0]);
    // (Hyperspeed keeps the uninhabited world's name elsewhere: it leads the list.)
    if (const auto* words = blob("species.uninhabited"); words && !words->empty()) {
        const auto parts = split_strings((*words)[0]);
        if (!parts.empty())
            second_names_.insert(second_names_.begin(), parts[0]);
    }
    if (const auto* words = blob("species.third_names"); words && !words->empty())
        third_names_ = split_strings((*words)[0]);
    if (const auto* words = blob("species.fourth_names"); words && !words->empty())
        fourth_names_ = split_strings((*words)[0]);
    if (const auto* words = blob("species.trajan_names"); words && !words->empty())
        trajan_names_ = split_strings((*words)[0]);
    if (const auto* words = blob("combat.pod_needs_home"); words && !words->empty()) {
        const auto parts = split_strings((*words)[0]);
        if (!parts.empty())
            pod_home_text_ = parts[0];
    }
    if (const auto* words = blob("combat.detail_level"); words && !words->empty()) {
        const auto parts = split_strings((*words)[0]);
        if (!parts.empty())
            detail_text_ = parts[0];
    }
    if (const auto* words = blob("combat.frame_rate"); words && !words->empty()) {
        const auto parts = split_strings((*words)[0]);
        if (!parts.empty())
            frame_rate_text_ = parts[0];
    }
    if (const auto* words = blob("combat.probe_launched"); words && !words->empty()) {
        const auto parts = split_strings((*words)[0]);
        if (!parts.empty())
            probe_launched_text_ = parts[0];
    }
    if (const auto* words = blob("combat.probe_no_reply"); words && !words->empty()) {
        const auto parts = split_strings((*words)[0]);
        if (!parts.empty())
            probe_no_reply_text_ = parts[0];
    }
    if (const auto* words = blob("menu.cockpit"); words && !words->empty())
        for (auto& word : split_strings((*words)[0]))
            if (!word.empty())
                menu_words_.push_back(std::move(word));
    if (const auto* words = blob("menu.pages"); words && !words->empty())
        if (const auto* table = blob("menu.page_table"); table && !table->empty())
            word_pages_ = screens::word_pages((*words)[0], (*table)[0]);
    if (const auto* words = blob("dialog.words"); words && !words->empty())
        dialog_words_ = split_strings((*words)[0]);
    if (const auto* words = blob("status.words"); words && !words->empty()) {
        status_words_ = split_strings((*words)[0]);
        // (Hyperspeed's page has two more lines, the trade permit and the trajans, before the rating:
        // they are put at the end so that the rest keeps the order.)
        if (status_words_.size() >= 22 && profile_.rotated_status_words) {
            std::rotate(status_words_.begin() + 17, status_words_.begin() + 19, status_words_.begin() + 22);
        }
    }
    if (const auto* words = blob("status.congratulation"); words && !words->empty())
        congratulation_ = split_strings((*words)[0]);
    for (const auto& [id, out] : {std::pair<const char*, std::vector<int>*>{"status.goals", &status_goals_},
                                  {"status.divisors", &status_divisors_}})
        if (const auto* words = blob(id); words && !words->empty())
            for (std::size_t i = 0; i + 1 < (*words)[0].size(); i += 2)
                out->push_back(static_cast<std::int16_t>((*words)[0][i] | (*words)[0][i + 1] << 8));
    if (const auto* words = blob("status.icons_picture"); words && !words->empty()) {
        const auto parts = split_strings((*words)[0]);
        if (!parts.empty())
            status_picture_name_ = parts[0];
    }
    if (const auto* words = blob("chart.mine_words"); words && !words->empty())
        mine_words_ = split_strings((*words)[0]);
    if (const auto* words = blob("species.talk_words"); words && !words->empty())
        talk_words_ = split_strings((*words)[0]);
    if (const auto* words = blob("species.cicis_words"); words && !words->empty())
        cicis_words_ = split_strings((*words)[0]);
    if (const auto* words = blob("species.dignee_titles"); words && !words->empty())
        dignee_titles_ = split_strings((*words)[0]);
    if (const auto* words = blob("species.dignee_world"); words && !words->empty())
        dignee_world_ = split_strings((*words)[0]);
    if (const auto* symbols = blob("species.symbols"); symbols && !symbols->empty()) {
        species_symbols_.assign((*symbols)[0].begin(), (*symbols)[0].end());
        if ((*symbols)[0].size() > 2)
            brood_symbol_ = (*symbols)[0][2]; // (the Broodmasters are species 2)
    }
    for (const char* id : {"chart.info_words", "chart.info_names", "chart.info_picture", "chart.info_pieces",
                           "chart.info_planet_pictures"})
        if (const auto* data = blob(id); data && !data->empty())
            chart_information_data_[id] = (*data)[0];
    for (const char* id : {"chart.fuel", "chart.unknown", "chart.gathering"})
        if (const auto* words = blob(id); words && !words->empty())
            for (auto& part : split_strings((*words)[0]))
                chart_text_.push_back(std::move(part));
    if (const auto* words = blob("travel.teleported"); words && !words->empty())
        if (const auto parts = split_strings((*words)[0]); !parts.empty())
            teleported_words_ = parts[0];
    if (const auto* words = blob("travel.text"); words && !words->empty())
        travel_text_ = split_strings((*words)[0]);
    if (const auto* words = blob("combat.former_text"); words && !words->empty()) {
        const auto parts = split_strings((*words)[0]);
        if (!parts.empty())
            former_text_ = parts[0];
        if (parts.size() >= 2 && profile_.reads_new_text)
            new_text_ = parts[1];
    }
    if (const auto* name = blob("world.emptied_name"); name && !name->empty()) {
        const auto parts = split_strings((*name)[0]);
        if (!parts.empty())
            emptied_.name = parts[0];
    }
    for (const std::string name : {"special.athdal", "special.dacian", "special.collector", "reshuffle.items", "reshuffle.prices"})
        if (const auto* table = blob(("trade." + name).c_str()); table && !table->empty())
            trade_tables_[name].assign((*table)[0].begin(), (*table)[0].end());
    for (const auto& [key, table] : {std::pair{"acari", "world.abandoned_name.acari"},
                                     std::pair{"zeveult", "world.abandoned_name.zeveult"},
                                     std::pair{"trajan", "world.abandoned_name.trajan"},
                                     std::pair{"collectors", "world.system_name.collectors"}})
        if (const auto* name = blob(table); name && !name->empty()) {
            const auto parts = split_strings((*name)[0]);
            if (!parts.empty())
                talk_names_[key] = parts[0];
        }
    if (const auto* name = blob("world.founded_name"); name && !name->empty()) {
        const auto parts = split_strings((*name)[0]);
        if (!parts.empty())
            founded_.name = parts[0];
    }
    if (const auto* name = blob("world.didin_colony_name"); name && !name->empty()) {
        const auto parts = split_strings((*name)[0]);
        if (!parts.empty())
            didin_colony_name_ = parts[0];
    }
    if (const auto* name = blob("world.base_name"); name && !name->empty()) {
        const auto parts = split_strings((*name)[0]);
        if (!parts.empty())
            gift_base_.name = parts[0];
    }
    if (const auto* mark = blob("world.base_mark"); mark && !mark->empty() && !(*mark)[0].empty())
        gift_base_.header_byte = (*mark)[0][0];
    if (const auto* mark = blob("world.founded_mark"); mark && !mark->empty() && !(*mark)[0].empty())
        founded_.header_byte = (*mark)[0][0];
    if (const auto* mark = blob("world.emptied_mark"); mark && !mark->empty() && !(*mark)[0].empty())
        emptied_.header_byte = (*mark)[0][0];
    if (const auto* presence = blob("ending.presence"); presence && !presence->empty())
        ending_presence_ = (*presence)[0];
    if (const auto* name = blob("ending.picture"); name && !name->empty())
        for (const auto c : (*name)[0]) {
            if (c == 0)
                break;
            ending_picture_name_.push_back(static_cast<char>(c));
        }
    if (const auto* words = blob("ending.words"); words && !words->empty())
        ending_program_words_ = split_strings((*words)[0]);
    if (const auto* fades = blob("ending.fades"); fades && fades->size() >= ending_groups_.size())
        for (std::size_t i = 0; i < ending_groups_.size(); ++i) {
            const auto& b = (*fades)[i];
            if (b.size() < 16)
                continue;
            const auto word = [&](std::size_t at) { return static_cast<std::int16_t>(b[at] | b[at + 1] << 8); };
            auto& g = ending_groups_[i];
            g.from = {word(0), word(2), word(4)};
            g.to = {word(6), word(8), word(10)};
            g.first = word(12), g.last = word(14);
        }
    if (const auto* name = blob("cockpit.picture"); name && !name->empty())
        for (const auto c : (*name)[0]) {
            if (c == 0)
                break;
            cockpit_name_.push_back(static_cast<char>(c));
        }
    if (const auto* list = blob("viewer.ships"); list && !list->empty()) {
        // The lists of (model, distance) pairs, each ended by -1, then a table of 18 words that say where each
        // species' list starts (counted from where the lowest is), then the angle.
        const auto& bytes = (*list)[0];
        constexpr std::size_t species_count = 18, table = 2 * species_count + 2;
        const auto word = [&](std::size_t at) {
            return at + 1 < bytes.size() ? static_cast<std::uint16_t>(bytes[at] | bytes[at + 1] << 8)
                                         : std::uint16_t{0xFFFF};
        };
        if (bytes.size() >= table) {
            const std::size_t starts = bytes.size() - table;
            std::uint16_t base = 0xFFFF;
            for (std::size_t r = 0; r < species_count; ++r)
                base = std::min(base, word(starts + 2 * r));
            viewer_species_.assign(species_count, {});
            for (std::size_t r = 0; r < species_count; ++r)
                for (std::size_t at = word(starts + 2 * r) - base; at + 3 < starts && word(at) != 0xFFFF; at += 4)
                    viewer_species_[r].push_back({word(at), word(at + 2)});
            viewer_pitch_ = word(bytes.size() - 2);
        }
    }
    if (const auto* stars = blob("cockpit.star_tables"); stars && !stars->empty()) {
        const auto& bytes = (*stars)[0];
        const auto word = [&](std::size_t at) {
            return at + 1 < bytes.size() ? static_cast<std::int16_t>(bytes[at] | bytes[at + 1] << 8)
                                         : std::int16_t{0};
        };
        for (std::size_t i = 0; i < star_tables_.colours.size(); ++i)
            star_tables_.colours[i] = word(2 * i);
        for (std::size_t i = 0; i < star_tables_.speeds.size(); ++i)
            star_tables_.speeds[i] = word(8 + 2 * i);
        star_tables_.vga_ramp = true; // (the game runs in VGA)
    }
    if (const auto* lights = blob("cockpit.lights"); lights && !lights->empty()) {
        const auto& bytes = (*lights)[0];
        for (std::size_t at = 0; at + 8 <= bytes.size(); at += 8)
            lights_.push_back({bytes[at] | bytes[at + 1] << 8, bytes[at + 2] | bytes[at + 3] << 8,
                               bytes[at + 4], bytes[at + 5]});
    }
    if (const auto* bars = blob("cockpit.gauge_bars"); bars && !bars->empty()) {
        const auto& bytes = (*bars)[0];
        for (std::size_t i = 0; i < gauge_bars_.size() && i < bytes.size(); ++i)
            gauge_bars_[i] = bytes[i];
    }
    if (const auto* names = blob("cockpit.system_names"); names && !names->empty()) {
        const auto parts = split_strings((*names)[0]);
        for (std::size_t i = 0; i < system_names_.size() && i < parts.size(); ++i)
            system_names_[i] = parts[i];
    }
    if (const auto* glow = blob("cockpit.glow_shades"); glow && !glow->empty()) {
        const auto& bytes = (*glow)[0];
        for (std::size_t i = 0; i < glow_shades_.size() && 2 * i + 1 < bytes.size(); ++i)
            glow_shades_[i] = bytes[2 * i] | bytes[2 * i + 1] << 8;
    }
    if (const auto* blink = blob("cockpit.blink_tables"); blink && !blink->empty()) {
        const auto& bytes = (*blink)[0];
        auto colour = [&](std::size_t at) {
            return at + 3 <= bytes.size()
                       ? flight::palette_blink::colour{bytes[at], bytes[at + 1], bytes[at + 2]}
                       : flight::palette_blink::colour{};
        };
        for (std::size_t i = 0; i < blink_tables_.pulse.size(); ++i)
            blink_tables_.pulse[i] = colour(3 * i);
        for (std::size_t i = 0; i < blink_tables_.amber.size(); ++i)
            blink_tables_.amber[i] = colour(12 + 3 * i);
        for (std::size_t i = 0; i < blink_tables_.blue.size(); ++i)
            blink_tables_.blue[i] = colour(60 + 3 * i);
    }
    if (const auto* radar = blob("cockpit.radar_tables"); radar && !radar->empty()) {
        const auto& bytes = (*radar)[0];
        const auto word = [&](std::size_t at) {
            return at + 1 < bytes.size() ? static_cast<std::int16_t>(bytes[at] | bytes[at + 1] << 8)
                                         : std::int16_t{0};
        };
        for (std::size_t i = 0; i < radar_tables_.box_width.size(); ++i)
            radar_tables_.box_width[i] = word(2 * i);
        for (std::size_t i = 0; i < radar_tables_.box_height.size(); ++i)
            radar_tables_.box_height[i] = word(0x0E + 2 * i);
        for (std::size_t i = 0; i < radar_tables_.range.size(); ++i)
            radar_tables_.range[i] = word(0x1C + 2 * i);
    }
    if (const auto* name = blob("cockpit.bracket_picture"); name && !name->empty())
        for (const auto c : (*name)[0]) {
            if (c == 0)
                break;
            bracket_picture_name_.push_back(static_cast<char>(c));
        }
    for (auto [id, into] : {std::pair{"refit.text", &refit_text_}, std::pair{"refit.doors_picture", &doors_picture_name_}})
        if (const auto* text = blob(id); text && !text->empty())
            for (const auto c : (*text)[0]) {
                if (c == 0)
                    break;
                into->push_back(static_cast<char>(c));
            }
    if (const auto* lines = blob("combat.messages"); lines && !lines->empty())
        approach_text_ = (*lines)[0];
    read_approach_lines();
    if (const auto* demand = blob("combat.demand_text"); demand && !demand->empty()) {
        const auto& bytes = (*demand)[0];
        const std::array<std::size_t, 4> at{0x1D, 0x0, 0xA,
                                            0x36}; // the refusal, the demand's two halves, met
        const std::array<std::size_t, 4> into{4, 5, 6, 7};
        for (std::size_t i = 0; i < 4 && at[i] < bytes.size(); ++i)
            for (auto k = at[i]; k < bytes.size() && bytes[k] != 0; ++k)
                combat_messages_[into[i]].push_back(static_cast<char>(bytes[k]));
    }
    if (const auto* text = blob("combat.scavenge_text"); text && !text->empty()) {
        // The lines for a fleet gone and a fleet destroyed follow each other (NUL-separated), then the
        // surrender line.
        const auto& bytes = (*text)[0];
        const std::array<std::size_t, 2> at{0x0, 0x22};
        for (std::size_t i = 0; i < 2 && at[i] < bytes.size(); ++i)
            for (auto k = at[i]; k < bytes.size() && bytes[k] != 0; ++k)
                combat_messages_[9 + i].push_back(static_cast<char>(bytes[k]));
    }
    if (const auto* text = blob("combat.surrender_text"); text && !text->empty())
        for (const auto c : (*text)[0]) {
            if (c == 0)
                break;
            combat_messages_[8].push_back(static_cast<char>(c));
        }
    if (const auto* loot = blob("combat.salvage"); loot && !loot->empty())
        salvage_table_.assign((*loot)[0].begin(), (*loot)[0].end());
    {
        const auto* fitting = blob("ship.new_fitting");
        const auto* picks = blob("ship.damage_picks");
        if (fitting && picks && !fitting->empty() && !picks->empty())
            player_ship_ = new_ship_ = combat::ship_systems((*fitting)[0], (*picks)[0]);
    }
    core::byte_vector table_bytes;
    for (const auto& part : *tables)
        table_bytes.insert(table_bytes.end(), part.begin(), part.end());
    if (table_bytes.size() < 0x3C00 || (*octants)[0].size() < 32)
        return;
    std::array<std::uint16_t, 16> octant_table{};
    for (std::size_t i = 0; i < 16; ++i)
        octant_table[i] =
            static_cast<std::uint16_t>((*octants)[0][i * 2] | (*octants)[0][i * 2 + 1] << 8);

    auto models_file = files_->read("us3d.zdt");
    auto palettes_file = files_->read("pal3d.cat");
    if (!models_file || !palettes_file)
        return;
    auto unpacked = formats::unpack_data_file(*models_file);
    if (!unpacked)
        return;
    auto catalog = formats::parse_model_catalog(*unpacked);
    auto members = formats::parse_cat(*palettes_file);
    if (!catalog || !members)
        return;
    for (const auto& member : *members) {
        std::string name = member.name;
        for (auto& c : name)
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        if (name != "US3D.PAL")
            continue;
        auto pic = formats::parse_pic(formats::cat_member(*palettes_file, member));
        if (!pic || !pic->palette)
            return;
        screens::ship_view_screen::assets a;
        a.models = std::make_shared<const formats::model_catalog>(std::move(*catalog));
        a.trig = std::make_shared<const space3d::trig>(core::byte_view(table_bytes.data(), 0x3C00),
                                                       octant_table);
        a.palette = pic->palette->colors;
        // In the 256-colour mode a model's colour numbers are palette numbers as they are (the
        // original's tables that remap them are for its CGA and EGA modes).
        for (int i = 0; i < 256; ++i)
            a.colours[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(i);
        a.title = "SHIP";
        ship_assets_ = std::move(a);
        return;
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
    // The four lines sit at fixed places in the stretch; they are kept in the order of `world::message` (the
    // warning, the opening of hostilities, the treaty refusal and the refusal of the species that never fights).
    const auto& bytes = approach_text_;
    if (bytes.empty())
        return;
    // (Where the stretch begins at the warning, it has a second refusal too.)
    const bool later = data().rules.warning_first_refusals;
    const std::array<std::size_t, 4> at = later ? std::array<std::size_t, 4>{0x0, 0x82, 0x22, 0x4c}
                                                : std::array<std::size_t, 4>{0x42, 0x64, 0x0, 0x29};
    const auto line = [&bytes](std::size_t from) {
        std::string text;
        for (auto k = from; k < bytes.size() && bytes[k] != 0; ++k)
            text.push_back(static_cast<char>(bytes[k]));
        return text;
    };
    for (std::size_t i = 0; i < 4; ++i)
        combat_messages_[i] = line(at[i]);
    combat_messages_[11] = later ? line(0x66) : std::string();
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
