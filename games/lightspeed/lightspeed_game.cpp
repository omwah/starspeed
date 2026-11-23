#include "games/lightspeed/lightspeed_game.h"
#include "games/lightspeed/conquest.h"
#include "games/hyperspeed/hyperspeed_events.h"
#include "games/common/screens/chart_screen.h"
#include "games/lightspeed/races.h"
#include "games/lightspeed/travel.h"
#include <cstdio>

#include "formats/original/bin.h"
#include "formats/original/cat.h"
#include "formats/original/cluster.h"
#include "formats/original/sav.h"
#include "formats/original/exe.h"
#include "formats/original/fnt.h"
#include "formats/original/packed.h"
#include "formats/original/pan.h"
#include "formats/original/pic.h"
#include "games/common/combat/acari.h"
#include "games/common/screens/intro_screen.h"
#include "games/common/screens/opening_screen.h"
#include "games/common/combat/athdal.h"
#include "games/common/combat/balath.h"
#include "games/common/combat/dacian.h"
#include "games/common/combat/didin.h"
#include "games/common/combat/dignee.h"
#include "games/common/combat/fel.h"
#include "games/common/combat/halicot.h"
#include "games/common/combat/jot.h"
#include "games/common/combat/lutin.h"
#include "games/common/combat/monad.h"
#include "games/common/combat/stentor.h"
#include "games/common/combat/venge.h"
#include "games/common/combat/vort.h"
#include "games/common/survey/survey.h"
#include "games/common/world/world_save.h"
#include "games/lightspeed/embedded_dialogs.h"
#include "import/manifest.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <functional>
#include <sstream>

namespace starspeed::games::lightspeed {

namespace {
/// The variable a race's conversation keeps its treaty in: the byte of the race's record (the
/// eighth of 29, the records starting at the first alien race) that the races' graphs write.
std::string treaty_variable(std::size_t race_index) {
    char text[16];
    std::snprintf(text, sizeof text, "var.%x", 8 + 29 * static_cast<unsigned>(race_index));
    return text;
}

/// Plays one screen, and when it is done goes on to the next the factory makes (the stack then holds
/// the next in its place). Whatever the first screen pushes or replaces with is its own business.
class then_screen final : public ui::screen {
public:
    then_screen(std::unique_ptr<ui::screen> first, std::function<std::unique_ptr<ui::screen>()> next)
        : inner_(std::move(first)), next_(std::move(next)) {}
    ui::screen_action update(ui::screen_context& ctx) override {
        auto action = inner_->update(ctx);
        switch (action.what) {
        case ui::screen_action::kind::pop: {
            auto next = next_();
            return next ? ui::screen_action::replace(std::move(next)) : ui::screen_action::pop();
        }
        case ui::screen_action::kind::replace:
            inner_ = std::move(action.next);
            return ui::screen_action::none();
        default:
            return action;
        }
    }
    void draw(ui::screen_context& ctx) override { inner_->draw(ctx); }
    bool captures_mouse() const override { return inner_->captures_mouse(); }

private:
    std::unique_ptr<ui::screen> inner_;
    std::function<std::unique_ptr<ui::screen>()> next_;
};
} // namespace


using core::errc;
using core::fail;

namespace {

/// Race numbers of the species that have a sample conversation.
constexpr int race_fel = 5;

core::result<core::byte_vector> read_file(const vfs::vfs& files, const std::string& name) {
    return files.read(name);
}

} // namespace

core::result<std::unique_ptr<lightspeed_game>>
lightspeed_game::load(const vfs::vfs& files, const std::filesystem::path& save_dir) {
    auto detected = import::detect_game(files);
    if (!detected)
        return std::unexpected(detected.error());
    // (Hyperspeed's fights are the same engine, fed from its own program file and its own models:
    // this loads for it only as far as a fight needs.)
    const bool hyperspeed = detected->build->id.starts_with("hyperspeed");
    if (detected->build->id != "lightspeed-1990" && !hyperspeed)
        return fail(errc::unsupported, "this is not Lightspeed; the pack for " +
                                           detected->build->description + " is not written yet");

    std::unique_ptr<lightspeed_game> g(new lightspeed_game);
    g->files_ = &files;
    g->save_dir_ = save_dir;
    g->build_id_ = detected->build->id;
    g->hit_box_base_ = hyperspeed ? 0x0B0E : 0x0AEE;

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

    // Trade: each race's price row, and the ship's starting cargo from the program's initial grid.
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

    // The races that can be talked to: each has a dialogue file and a state machine transcribed
    // from the original; `races.json` lists them.
    const auto index = nlohmann::json::parse(embedded_dialog(hyperspeed ? "hs_races" : "races"), nullptr, false);
    if (!index.is_array())
        return fail(errc::bad_format, "dialog/races.json is not a list");
    for (const auto& entry : index) {
        const int race = entry.value("cluster", 1) * 100 + entry.value("race", 0);
        const std::string file = entry.value("bin", "");
        const std::string graph = entry.value("graph", "");
        auto bin = files.read(file);
        if (!bin)
            continue; // this copy of the game does not have the race's dialogue file
        auto parsed = formats::parse_dialog_bin(*bin);
        if (!parsed)
            return fail(parsed.error().code, file + ": " + parsed.error().message);
        auto conversation = dialog::parse_conversation(
            nlohmann::json::parse(embedded_dialog(graph), nullptr, false));
        if (!conversation)
            return fail(conversation.error().code,
                        graph + " conversation: " + conversation.error().message);
        g->dialog_files_[race] = std::make_shared<const formats::dialog_bin>(std::move(*parsed));
        g->talk_scenes_[race] = entry.value("pan", "");
        g->talk_font_[race] = entry.value("font", race % 100 - 2);
        g->conversations_[race] =
            std::make_shared<const dialog::conversation>(std::move(*conversation));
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
void lightspeed_game::load_trade_page(const content::game_content& content) {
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
void lightspeed_game::load_talk_tables(const content::game_content& content) {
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
void lightspeed_game::load_engine_room(const content::game_content& content) {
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
void lightspeed_game::load_ship_assets(const content::game_content& content) {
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
    if (const auto* boxes = blob("combat.hit_boxes"); boxes && !boxes->empty())
        hit_boxes_ = std::make_shared<const combat::hit_boxes>((*boxes)[0], hit_box_base_, hit_box_base_ == 0x0B0E ? 0x1670 : 0x1376);
    if (const auto* weapons = blob("combat.player_weapons");
        weapons && !weapons->empty() && (*weapons)[0].size() >= combat::weapon_stats::bytes)
        weapon_stats_ = std::make_shared<const combat::weapon_stats>((*weapons)[0]);
    if (const auto* stats = blob("combat.brood_stats"); stats && !stats->empty())
        brood_ = std::make_shared<const combat::brood>((*stats)[0]);
    if (const auto* drones = blob("combat.drone_race_stats"); drones && !drones->empty())
        drone_race_ = std::make_shared<const combat::automata>((*drones)[0]);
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
    if (const auto* words = blob("races.brood_colony"); words && !words->empty()) {
        const auto parts = split_strings((*words)[0]);
        if (!parts.empty())
            brood_colony_name_ = parts[0];
    }
    if (const auto* words = blob("races.second_names"); words && !words->empty())
        second_names_ = split_strings((*words)[0]);
    // (Hyperspeed keeps the uninhabited world's name elsewhere: it leads the list.)
    if (const auto* words = blob("races.uninhabited"); words && !words->empty()) {
        const auto parts = split_strings((*words)[0]);
        if (!parts.empty())
            second_names_.insert(second_names_.begin(), parts[0]);
    }
    if (const auto* words = blob("races.third_names"); words && !words->empty())
        third_names_ = split_strings((*words)[0]);
    if (const auto* words = blob("races.trajan_names"); words && !words->empty())
        trajan_names_ = split_strings((*words)[0]);
    if (const auto* words = blob("combat.pod_needs_home"); words && !words->empty()) {
        const auto parts = split_strings((*words)[0]);
        if (!parts.empty())
            pod_home_text_ = parts[0];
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
    if (const auto* words = blob("dialog.words"); words && !words->empty())
        dialog_words_ = split_strings((*words)[0]);
    if (const auto* words = blob("status.words"); words && !words->empty()) {
        status_words_ = split_strings((*words)[0]);
        // (Hyperspeed's page has two more lines, the trade permit and the trajans, before the rating:
        // they are put at the end so that the rest keeps the order.)
        if (status_words_.size() >= 22 && build_id_.starts_with("hyperspeed")) {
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
    if (const auto* words = blob("races.talk_words"); words && !words->empty())
        talk_words_ = split_strings((*words)[0]);
    if (const auto* words = blob("races.cicis_words"); words && !words->empty())
        cicis_words_ = split_strings((*words)[0]);
    if (const auto* words = blob("races.dignee_titles"); words && !words->empty())
        dignee_titles_ = split_strings((*words)[0]);
    if (const auto* words = blob("races.dignee_world"); words && !words->empty())
        dignee_world_ = split_strings((*words)[0]);
    if (const auto* symbols = blob("races.symbols"); symbols && !symbols->empty()) {
        race_symbols_.assign((*symbols)[0].begin(), (*symbols)[0].end());
        if ((*symbols)[0].size() > 2)
            brood_symbol_ = (*symbols)[0][2]; // (the Broodmasters are race 2)
    }
    for (const char* id : {"chart.info_words", "chart.info_names", "chart.info_picture", "chart.info_pieces",
                           "chart.info_planet_pictures"})
        if (const auto* data = blob(id); data && !data->empty())
            chart_information_data_[id] = (*data)[0];
    for (const char* id : {"chart.fuel", "chart.unknown", "chart.gathering"})
        if (const auto* words = blob(id); words && !words->empty())
            for (auto& part : split_strings((*words)[0]))
                chart_text_.push_back(std::move(part));
    if (const auto* words = blob("travel.text"); words && !words->empty())
        travel_text_ = split_strings((*words)[0]);
    if (const auto* words = blob("combat.former_text"); words && !words->empty()) {
        const auto parts = split_strings((*words)[0]);
        if (!parts.empty())
            former_text_ = parts[0];
        if (parts.size() >= 2 && !build_id_.starts_with("hyperspeed"))
            new_text_ = parts[1];
    }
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
    if (const auto* lines = blob("combat.messages"); lines && !lines->empty()) {
        // The four lines sit at fixed places in the stretch; they are kept in the order of
        // `world::message` (the warning, the opening of hostilities, the treaty refusal and the
        // refusal of the race that never fights).
        const auto& bytes = (*lines)[0];
        // (Hyperspeed's stretch begins at the warning, and has a second refusal, for the Human.)
        const bool hs = build_id_.starts_with("hyperspeed");
        const std::array<std::size_t, 4> at = hs ? std::array<std::size_t, 4>{0x0, 0x82, 0x22, 0x4c}
                                                 : std::array<std::size_t, 4>{0x8d4 - 0x892, 0x8f6 - 0x892,
                                                                              0x892 - 0x892, 0x8bb - 0x892};
        for (std::size_t i = 0; i < 4 && at[i] < bytes.size(); ++i)
            for (auto k = at[i]; k < bytes.size() && bytes[k] != 0; ++k)
                combat_messages_[i].push_back(static_cast<char>(bytes[k]));
        if (hs && 0x66 < bytes.size())
            for (auto k = std::size_t{0x66}; k < bytes.size() && bytes[k] != 0; ++k)
                combat_messages_[11].push_back(static_cast<char>(bytes[k]));
    }
    if (const auto* demand = blob("combat.demand_text"); demand && !demand->empty()) {
        const auto& bytes = (*demand)[0];
        const std::array<std::size_t, 4> at{0x1D, 0x0, 0xA,
                                            0x36}; // refusal, "JETTISON ", " ... DIE", met
        const std::array<std::size_t, 4> into{4, 5, 6, 7};
        for (std::size_t i = 0; i < 4 && at[i] < bytes.size(); ++i)
            for (auto k = at[i]; k < bytes.size() && bytes[k] != 0; ++k)
                combat_messages_[into[i]].push_back(static_cast<char>(bytes[k]));
    }
    if (const auto* text = blob("combat.scavenge_text"); text && !text->empty()) {
        // "(a line of the game)" and "(a line of the game)" follow each other (NUL-separated), then the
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

/// A practice fight against the first enemy race (the Brood), whose ships, palette and rules are
/// done. Levels 0 and 1 are the fleet fights (a carrier with turrets and an escort), 2 and 3 the
/// fights against one or two single ships.
std::shared_ptr<const content::image> lightspeed_game::load_cockpit() {
    std::string name;
    if (!cockpit_name_.empty())
        name = cockpit_name_;
    else
        return nullptr;
    auto bytes = files_->read(name);
    if (!bytes)
        return nullptr;
    auto img = formats::load_pic_image(*bytes);
    if (!img)
        return nullptr;
    return std::make_shared<const content::image>(std::move(*img));
}

std::shared_ptr<const content::image> lightspeed_game::load_bracket() {
    // The target bracket is a 17 x 11 piece of a picture, at (0x74, 0x93).
    constexpr int left = 0x74, top = 0x93, width = 0x11, height = 0x0B;
    if (bracket_picture_name_.empty())
        return nullptr;
    auto bytes = files_->read(bracket_picture_name_);
    if (!bytes)
        return nullptr;
    auto picture = formats::load_pic_image(*bytes);
    if (!picture || picture->width < left + width || picture->height < top + height)
        return nullptr;
    content::image piece;
    piece.width = width;
    piece.height = height;
    for (int y = 0; y < height; ++y) {
        const auto row = picture->pixels.begin() + (top + y) * picture->width + left;
        piece.pixels.insert(piece.pixels.end(), row, row + width);
    }
    return std::make_shared<const content::image>(std::move(piece));
}

std::unique_ptr<ui::screen> lightspeed_game::make_combat(int race, int level, bool approach,
                                                         entt::entity system, bool empty, bool opening) {
    if (!ship_assets_ || !flight_math_ || !hit_boxes_ || !brood_ || !weapon_stats_)
        return nullptr;
    // The first enemy race has two model files: the fleet fights (levels 0 and 1) use the first,
    // the single-ship fights (levels 2 and 3) the second. The others have one, named after the
    // race's short name.
    std::shared_ptr<const combat::enemy_race> rules;
    std::string stem;
    switch (race) {
    case 2:
        rules = brood_;
        break;
    case 3:
        rules = std::make_shared<const combat::second_race>();
        break;
    case 4:
        rules = std::make_shared<const combat::didin>();
        break;
    case 5:
        rules = std::make_shared<const combat::fel>();
        break;
    case 6:
        rules = std::make_shared<const combat::lutin>();
        break;
    case 7:
        rules = std::make_shared<const combat::stentor>();
        break;
    case 8:
        rules = std::make_shared<const combat::acari>();
        break;
    case 9:
        rules = std::make_shared<const combat::athdal>();
        break;
    case 10:
        rules = drone_race_;
        break;
    case 11:
        rules = std::make_shared<const combat::balath>();
        break;
    case 12:
        rules = std::make_shared<const combat::dacian>();
        break;
    case 13:
        rules = std::make_shared<const combat::dignee>();
        break;
    case 14:
        rules = std::make_shared<const combat::halicot>();
        break;
    case 15:
        rules = std::make_shared<const combat::jot>();
        break;
    case 16:
        rules = std::make_shared<const combat::monad>();
        break;
    case 17:
        rules = std::make_shared<const combat::venge>();
        break;
    case 18:
        rules = std::make_shared<const combat::vort>();
        break;
    default:
        return nullptr;
    }
    if (!rules)
        return nullptr;
    if (race == 2) {
        stem = "brood" + std::to_string(level < 2 ? 1 : 2) + "3d";
    } else {
        const auto* short_name = strings_.find("race.short_name." + std::to_string(race - 2));
        if (!short_name)
            return nullptr;
        stem = *short_name;
        for (auto& c : stem)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        stem += "3d";
    }
    auto models_file = files_->read(stem + ".zdt");
    auto palettes_file = files_->read("pal3d.cat");
    if (!models_file || !palettes_file)
        return nullptr;
    auto unpacked = formats::unpack_data_file(*models_file);
    if (!unpacked)
        return nullptr;
    auto catalog = formats::parse_model_catalog(*unpacked);
    auto members = formats::parse_cat(*palettes_file);
    if (!catalog || !members)
        return nullptr;
    std::string wanted = stem + ".pal";
    for (auto& c : wanted)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    for (const auto& member : *members) {
        std::string name = member.name;
        for (auto& c : name)
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        if (name != wanted)
            continue;
        auto pic = formats::parse_pic(formats::cat_member(*palettes_file, member));
        if (!pic || !pic->palette)
            return nullptr;
        screens::combat_screen::assets a;
        a.player = *ship_assets_;
        a.enemy = std::make_shared<const formats::model_catalog>(std::move(*catalog));
        a.enemy_palette = pic->palette->colors;
        a.math = flight_math_;
        a.boxes = hit_boxes_;
        a.race = rules;
        a.weapons = weapon_stats_;
        a.hyperspeed = build_id_.starts_with("hyperspeed");
        a.enemy_name = screens::race_name(strings_, race);
        a.level = level;
        a.approach = approach;
        for (const auto e : world_.view<variables>()) {
            const auto& vars = world_.get<variables>(e);
            if (race >= 2 && race < 19)
                a.treaty = vars.get("treaty." + std::to_string(race)) != 0 ||
                           vars.get(treaty_variable(static_cast<std::size_t>(race - 2))) != 0;
        }
        a.messages = combat_messages_;
        a.message_font = message_font_;
        a.ship = player_ship_;
        if (!cockpit_)
            cockpit_ = load_cockpit();
        a.cockpit = cockpit_;
        if (leaving_bay_) {
            leaving_bay_ = false;
            a.arrival_banner = refit_text_;
            if (!doors_picture_name_.empty())
                if (auto bytes = files_->read(doors_picture_name_))
                    if (auto doors = formats::load_pic_image(*bytes))
                        a.doors = std::make_shared<const content::image>(std::move(*doors));
        }
        if (!bracket_)
            bracket_ = load_bracket();
        a.bracket = bracket_;
        if (!missile_panel_ && !bracket_picture_name_.empty())
            if (auto bytes = files_->read(bracket_picture_name_))
                if (auto picture = formats::load_pic_image(*bytes))
                    missile_panel_ =
                        std::make_shared<const content::image>(std::move(*picture));
        a.missile_panel = missile_panel_;
        a.gauge_bars = gauge_bars_;
        for (const auto entity : world_.view<trade::ship_cargo>()) {
            a.fuel = world_.get<trade::ship_cargo>(entity).fuel;
            a.missiles = world_.get<trade::ship_cargo>(entity).missiles;
        }
        a.star_tables = star_tables_;
        a.radar_tables = radar_tables_;
        a.lights = lights_;
        a.glow_shades = glow_shades_;
        a.blink_tables = blink_tables_;
        a.on_pod = [this] { bring_pod_home(); };
        // The pod's way ends at the home base: the docking, then the cockpit (the original's ship
        // destroyed or abandoned goes on to the home base's arrival).
        a.after_pod = [this]() -> std::unique_ptr<ui::screen> {
            const auto player = ensure_player(world_);
            return make_arrival(world_.get<location>(player).system);
        };
        a.pod_refusal = [this] {
            for (const auto e : world_.view<star_system_info>())
                if (world_.get<star_system_info>(e).race == 1)
                    return std::string();
            return pod_home_text_;
        };
        a.emergency_refusal = [this](const combat::ship_systems& ship) { return emergency_refusal(ship); };
        a.on_emergency = [this](combat::ship_systems& ship, int missiles, core::rng& rng) {
            return emergency_spindrive(ship, missiles, rng);
        };
        a.empty = empty;
        if (drive_frames_ > 0) {
            a.drive_frames = drive_frames_;
            a.after_drive = [next = std::move(drive_next_)]() mutable { return std::move(*next); };
            drive_frames_ = 0;
            drive_next_.reset();
        }
        a.on_status = [this] { return make_status_page(); };
        a.on_file_dialog = [this](bool saving, std::shared_ptr<std::unique_ptr<ui::screen>> sink) {
            return make_file_dialog(saving, std::move(sink));
        };
        a.no_save_in_battle = dialog_words_.size() > 3 ? dialog_words_[3] : std::string();
        a.probe_launched = probe_launched_text_;
        // The probe's answer: a ship in a fight (or adrift) has no system in reach to read.
        a.probe_reply = [this] { return probe_no_reply_text_; };
        // Arriving at a system (an empty cockpit near it) the probe reads it.
        if ((empty || approach) && system != entt::null) {
            // A system with no race (or one that is taken) is read: its star and planets show on
            // the chart's information page. One with a race is met (its page).
            a.probe_chart = [this, system]() -> std::unique_ptr<ui::screen> {
                auto& info = world_.get<star_system_info>(system);
                if (info.race != 0 && info.trailer[3] == 0)
                    return nullptr;
                info.trailer[2] = 1; // (surveyed)
                auto chart = make_chart();
                if (auto* map = dynamic_cast<screens::starmap_screen*>(chart.get()))
                    map->show_information(system);
                return chart;
            };
            // One with a race is met: the probe goes down and the ship's translator opens the
            // conversation (the original's probe handler sets the race and asks for the dialog
            // while no enemy is out). Leaving it brings the ship back to its cockpit; "Fight" opens
            // hostilities with the system's defenders.
            a.probe_system = [this, system]() -> std::unique_ptr<ui::screen> {
                const auto& info = world_.get<star_system_info>(system);
                if (info.race < 2)
                    return nullptr;
                const int race = info.race, level = info.kind == 2 ? 0 : 1;
                auto contact = make_conversation(race, info.kind);
                if (!contact)
                    return nullptr; // (no one answers: the probe's "(a line of the game)")
                return std::make_unique<then_screen>(
                    std::move(contact), [this, system, race, level]() -> std::unique_ptr<ui::screen> {
                        bool fight = false;
                        for (const auto e : world_.view<variables>()) {
                            auto& v = world_.get<variables>(e).values;
                            if (v["hostile"] == 2)
                                fight = true, v["hostile"] = 0;
                        }
                        if (fight)
                            if (auto battle = make_combat(race, level, false, system))
                                return battle;
                        // Leaving the talk brings the ship back to where it was: the race's base and ships
                        // are still there.
                        if (auto again = make_combat(race, level, true, system))
                            return again;
                        return make_combat(2, 2, false, system, true);
                    });
            };
        }
        a.on_navigate = [this](const combat::ship_systems& ship, bool fighting) {
            return navigate_from_fight(ship, fighting);
        };
        a.on_spindrive = [this](const combat::ship_systems& ship, int missiles) {
            return plain_spindrive(ship, missiles);
        };
        a.spindrive_in_fight = travel_words(14);
        a.on_end = [this, system, race, level, opening](const combat::ship_systems& ship, int missiles,
                                               bool won) {
            player_ship_ = ship;
            // What is left in the store goes with the ship.
            for (const auto entity : world_.view<trade::ship_cargo>())
                world_.get<trade::ship_cargo>(entity).missiles = missiles;
            // A base beaten (the fights of levels 0 and 1; the Balathide's is no base) takes the system.
            if (won && race > 1 && !opening) {
                // The fight counts against the race (and the first cluster's races take stock).
                for (const auto entity : world_.view<variables>()) {
                    race_bytes bytes(world_.get<variables>(entity).values);
                    count_fight(bytes, race, level, race != 11);
                    if (current_cluster_ == 1)
                        settle_first_cluster(bytes);
                    else if (current_cluster_ == 2 && race != 11) {
                        const bool talked = bytes.get(0x0) == race - 2; // (the race the Athdalde last spoke of)
                        if (second_cluster_fight(bytes, race, level, talked, live_worlds(race - 2)))
                            bytes.set(0x112, 0), bytes.set(0xF6C, 1);
                    }
                }
            }
            if (won && system != entt::null && fight_takes_system(level, race))
                take_system(system, race);
        };
        if (const auto at = static_cast<std::size_t>(race - 2) * a.salvage.size();
            race >= 2 && at + a.salvage.size() <= salvage_table_.size())
            std::copy_n(salvage_table_.begin() + static_cast<std::ptrdiff_t>(at), a.salvage.size(),
                        a.salvage.begin());
        return std::make_unique<screens::combat_screen>(std::move(a),
                                                        static_cast<std::uint32_t>(ticks_ + 7));
    }
    return nullptr;
}

void lightspeed_game::take_system(entt::entity system, int race) {
    (void)race;
    if (!world_.valid(system) || !world_.all_of<star_system_info>(system))
        return;
    mark_taken(world_.get<star_system_info>(system), world_.try_get<system_state>(system), former_text_,
               new_text_);
    for (const auto entity : world_.view<trade::ship_cargo>())
        world_.get<trade::ship_cargo>(entity).fuel = trade::full_fuel;
}

std::unique_ptr<ui::screen> lightspeed_game::make_flight() {
    if (!ship_assets_ || !flight_math_)
        return nullptr;
    return std::make_unique<screens::flight_screen>(
        screens::flight_screen::assets{*ship_assets_,
                                       flight_math_,
                                       // The player's people's ships (0, 1, 2) as the original's
                                       // ship gallery lists them (the other entries are shots,
                                       // impacts and explosion frames, or not traced yet).
                                       {0, 1, 2}});
}

std::unique_ptr<ui::screen> lightspeed_game::make_ship_view() {
    if (!ship_assets_)
        return nullptr;
    return std::make_unique<screens::ship_view_screen>(*ship_assets_);
}

std::shared_ptr<screens::animated_scene> lightspeed_game::title_scene() {
    if (!backdrop_picture_) {
        // The title backdrop: the first terrain picture the program names, a conversation scene
        // whose alien comes from the animation file the program also names.
        const auto* name = strings_.find("terrain.picture.1");
        if (!name)
            return nullptr;
        auto bytes = files_->read(*name);
        if (!bytes)
            return nullptr;
        auto img = formats::load_pic_image(*bytes);
        if (!img)
            return nullptr;
        backdrop_picture_ = std::make_shared<const content::image>(std::move(*img));
        if (!backdrop_animation_.empty()) {
            if (auto pan_bytes = files_->read(backdrop_animation_)) {
                if (auto pan = formats::parse_pan(*pan_bytes))
                    backdrop_pan_ = std::make_shared<const formats::pan_file>(std::move(*pan));
            }
        }
    }
    if (!backdrop_pan_)
        return nullptr;
    return std::make_shared<screens::animated_scene>(*backdrop_picture_, backdrop_pan_);
}

std::shared_ptr<const content::image> lightspeed_game::backdrop() {
    if (backdrop_)
        return backdrop_;
    if (auto scene = title_scene())
        backdrop_ = std::make_shared<const content::image>(scene->image());
    else if (backdrop_picture_)
        backdrop_ = backdrop_picture_;
    return backdrop_;
}

std::unique_ptr<ui::screen> lightspeed_game::make_title_screen() {
    if (auto menu = make_options_menu())
        return menu;
    return make_plain_title_screen();
}

// What the original's menus are drawn on: the cockpit, with its view dark.
bool lightspeed_game::menu_assets(screens::cockpit_menu_screen::assets& a) {
    if (!cockpit_)
        cockpit_ = load_cockpit();
    if (!cockpit_ || !ship_assets_)
        return false;
    a.cockpit.picture = cockpit_;
    a.cockpit.lights = lights_;
    for (std::size_t i = 0; i < a.cockpit.glow_shades.size(); ++i)
        a.cockpit.glow_shades[i] = static_cast<std::uint16_t>(glow_shades_[i]);
    a.cockpit.blink_tables = blink_tables_;
    a.palette = ship_assets_->palette;
    if (cockpit_->pal)
        for (std::size_t i = 0; i < 192; ++i)
            a.palette.colors[i] = cockpit_->pal->colors[i];
    a.palette.colors[0x13] = content::palette::from_vga6(0, 0x3F, 0); // (the menus' green)
    a.font = font_;
    a.star_tables = star_tables_;
    a.ship = &new_ship_;
    return true;
}

// The first menu of the game (the original's "(a line of the game)"): the cockpit's view with the title,
// and the choices below it.
std::unique_ptr<ui::screen> lightspeed_game::make_options_menu() {
    screens::cockpit_menu_screen::assets a;
    const auto& list = menu_words_;
    const auto* words = &list;
    if (!menu_assets(a) || list.size() < 13)
        return nullptr;
    std::vector<screens::cockpit_menu_screen::item> items;
    const bool fights = hit_boxes_ && brood_ && ship_assets_ && weapon_stats_;
    items.push_back({(*words)[1], true});
    items.push_back({(*words)[2], files_->exists("clust2.bin")});
    items.push_back({(*words)[3], true});
    items.push_back({(*words)[4], fights});
    items.push_back({(*words)[5], ship_assets_.has_value()});
    auto menu = std::make_unique<screens::cockpit_menu_screen>(
        std::move(a), (*words)[0], std::move(items),
        [this](std::size_t i) -> ui::screen_action {
            switch (i) {
            case 0: return ui::screen_action::push(begin_new_game(1));
            case 1: return ui::screen_action::push(begin_new_game(2));
            case 2: {
                auto dialog = make_file_dialog(false);
                return dialog ? ui::screen_action::push(std::move(dialog)) : ui::screen_action::none();
            }
            case 3: {
                auto picker = make_alien_menu();
                return picker ? ui::screen_action::push(std::move(picker)) : ui::screen_action::none();
            }
            default: {
                auto viewer = make_ship_view();
                return viewer ? ui::screen_action::push(std::move(viewer)) : ui::screen_action::none();
            }
            }
        });
    menu->set_back(ui::screen_action::quit()); // (the original has no way out; a window needs one)
    return menu;
}

// Practice combat's second menu: which alien to fight (the first cluster's six races).
// The original's save and load dialog, in the cockpit's dark view.
std::unique_ptr<ui::screen> lightspeed_game::make_file_dialog(
    bool saving, std::shared_ptr<std::unique_ptr<ui::screen>> sink) {
    screens::cockpit_menu_screen::assets menu;
    if (!menu_assets(menu) || dialog_words_.size() < 11)
        return nullptr;
    screens::file_dialog_screen::assets a;
    a.cockpit = menu.cockpit;
    a.palette = menu.palette;
    a.font = message_font_;
    a.ship = &player_ship_;
    const std::string title = dialog_words_[saving ? 4 : 6];
    return std::make_unique<screens::file_dialog_screen>(
        std::move(a), title, dialog_words_[0], saved_names(),
        [this, saving](const std::string& name) -> screens::file_dialog_screen::outcome {
            if (name.empty())
                return {dialog_words_[2], nullptr}; // (no name: it cannot be opened)
            auto file = save_file_named(name);
            if (saving && name.size() > 4 && (name.ends_with(".SAV") || name.ends_with(".sav")))
                file = save_dir_ / name; // (a name typed with .SAV asks for the original's format)
            if (saving) {
                const auto ext = file.extension().string();
                if (ext == ".SAV" || ext == ".sav") { // (typing a name that ends .SAV writes the original's format)
                    if (!export_original_save(file))
                        return {dialog_words_.size() > 10 ? dialog_words_[10] : dialog_words_[2], nullptr};
                    return {};
                }
                if (file.extension() != ".json")
                    file.replace_extension(".json"); // (a saved game of the original is not written over)
                if (!save_to(file))
                    return {dialog_words_.size() > 10 ? dialog_words_[10] : dialog_words_[2], nullptr};
                return {};
            }
            auto loaded = load_from(file);
            if (!loaded) {
                // A file that is not there cannot be opened; one that is there but is no saved game is a bad one.
                const bool there = std::filesystem::exists(file);
                return {there && dialog_words_.size() > 8 ? dialog_words_[8] : dialog_words_[2], nullptr};
            }
            return {"", std::move(*loaded)};
        },
        std::move(sink));
}

std::unique_ptr<ui::screen> lightspeed_game::make_practice(int race) {
    // (A new ship, as the original's practice gives, and the fight of a single enemy.)
    player_ship_ = new_ship_;
    auto fight = make_combat(race, 2);
    if (!fight)
        return nullptr;
    if (auto* screen = dynamic_cast<screens::combat_screen*>(fight.get()))
        screen->set_practice(true);
    return fight;
}

std::unique_ptr<ui::screen> lightspeed_game::make_alien_menu() {
    screens::cockpit_menu_screen::assets a;
    const auto& list = menu_words_;
    const auto* words = &list;
    if (!menu_assets(a) || list.size() < 13)
        return nullptr;
    std::vector<screens::cockpit_menu_screen::item> items;
    for (std::size_t i = 7; i < 13; ++i)
        items.push_back({(*words)[i], true});
    auto menu = std::make_unique<screens::cockpit_menu_screen>(
        std::move(a), (*words)[6], std::move(items), [this](std::size_t i) -> ui::screen_action {
            auto fight = make_practice(static_cast<int>(i) + 2);
            return fight ? ui::screen_action::replace(std::move(fight)) : ui::screen_action::none();
        });
    menu->set_back(ui::screen_action::pop());
    return menu;
}

std::unique_ptr<ui::screen> lightspeed_game::make_plain_title_screen() {
    std::vector<screens::title_screen::entry> entries;
    auto label = [&](int i) { return strings_.get("menu.title." + std::to_string(i)); };
    entries.push_back(
        {label(0), true, [this] { return ui::screen_action::push(begin_new_game(1)); }});
    entries.push_back({label(1), files_->exists("clust2.bin"),
                       [this] { return ui::screen_action::push(begin_new_game(2)); }});
    entries.push_back({label(2), has_save(), [this]() -> ui::screen_action {
                           auto loaded = load_game();
                           return loaded ? ui::screen_action::push(std::move(*loaded))
                                         : ui::screen_action::none();
                       }});
    entries.push_back({label(3), hit_boxes_ && brood_ && ship_assets_ && weapon_stats_,
                       [this]() -> ui::screen_action {
                           auto fight = make_combat(2, 2);
                           return fight ? ui::screen_action::push(std::move(fight))
                                        : ui::screen_action::none();
                       }});
    entries.push_back({label(4), ship_assets_.has_value(), [this]() -> ui::screen_action {
                           auto viewer = make_ship_view();
                           return viewer ? ui::screen_action::push(std::move(viewer))
                                         : ui::screen_action::none();
                       }});
    // Not one of the original's menu entries: the fleet fight, named here.
    entries.push_back({"FLEET FIGHT", hit_boxes_ && brood_ && ship_assets_ && weapon_stats_,
                       [this]() -> ui::screen_action {
                           auto fight = make_combat(2, 0);
                           return fight ? ui::screen_action::push(std::move(fight))
                                        : ui::screen_action::none();
                       }});
    for (const int level : {2, 0}) {
        entries.push_back({screens::race_name(strings_, 3) + (level == 2 ? " FIGHT" : " FLEET"),
                           hit_boxes_ && ship_assets_ && flight_math_ && weapon_stats_,
                           [this, level]() -> ui::screen_action {
                               auto fight = make_combat(3, level);
                               return fight ? ui::screen_action::push(std::move(fight))
                                            : ui::screen_action::none();
                           }});
    }
    auto menu = std::make_unique<screens::title_screen>("STARSPEED", std::move(entries), backdrop(),
                                                        title_scene());
    // The original's menu repeats one sound about every three seconds (54.7 ticks of the PC's
    // clock), the first a little over three seconds after the movie's end.
    constexpr int menu_effect = 61, menu_first = 223, menu_period = 210;
    menu->set_pulse(menu_effect, menu_first, menu_period);
    return menu;
}

std::unique_ptr<ui::screen> lightspeed_game::make_intro() {
    if (intro_pictures_.empty())
        return nullptr;
    std::vector<std::shared_ptr<const content::image>> pictures;
    for (const auto& name : intro_pictures_) {
        auto bytes = files_->read(name);
        if (!bytes)
            return nullptr;
        auto img = formats::load_pic_image(*bytes);
        if (!img)
            return nullptr;
        pictures.push_back(std::make_shared<const content::image>(std::move(*img)));
    }
    return std::make_unique<screens::intro_screen>(std::move(pictures));
}

std::unique_ptr<ui::screen> lightspeed_game::make_opening() {
    if (!ship_assets_ || !flight_math_)
        return nullptr;
    auto models_file = files_->read("title3d1.zdt");
    auto logo_file = files_->read("lspdlogo.pic");
    if (!models_file || !logo_file)
        return nullptr;
    auto unpacked = formats::unpack_data_file(*models_file);
    if (!unpacked)
        return nullptr;
    auto catalog = formats::parse_model_catalog(*unpacked);
    auto logo = formats::load_pic_image(*logo_file);
    if (!catalog || !logo || !logo->pal)
        return nullptr;
    screens::opening_screen::assets a;
    a.models = std::make_shared<const formats::model_catalog>(std::move(*catalog));
    a.trig = ship_assets_->trig;
    a.math = flight_math_;
    a.star_tables = star_tables_;
    a.palette = *logo->pal;
    if (auto pan_bytes = files_->read("ces7.pan")) {
        if (auto pan = formats::parse_pan(*pan_bytes))
            a.title_animation = std::make_shared<const formats::pan_file>(std::move(*pan));
    }
    if (auto pan_bytes = files_->read("refit.pan")) {
        if (auto pan = formats::parse_pan(*pan_bytes))
            if (pan->background)
                a.bay_animation = std::make_shared<const formats::pan_file>(std::move(*pan));
    }
    a.cockpit = load_cockpit();
    if (auto pan_bytes = files_->read("out1.pan")) {
        if (auto pan = formats::parse_pan(*pan_bytes))
            a.doors_animation = std::make_shared<const formats::pan_file>(std::move(*pan));
    }
    if (auto pan_bytes = files_->read("out2.pan")) {
        if (auto pan = formats::parse_pan(*pan_bytes))
            a.credits_animation = std::make_shared<const formats::pan_file>(std::move(*pan));
    }
    a.glow_shades = glow_shades_;
    a.blink_tables = blink_tables_;
    // The title is cut from the picture's top (a row of pixels in from the left, 21 down).
    a.logo.width = 0x127, a.logo.height = 0x24;
    a.logo.pixels.resize(static_cast<std::size_t>(a.logo.width * a.logo.height));
    for (int y = 0; y < a.logo.height; ++y)
        for (int x = 0; x < a.logo.width; ++x)
            a.logo.pixels[static_cast<std::size_t>(y * a.logo.width + x)] =
                logo->pixels[static_cast<std::size_t>((0x15 + y) * logo->width + 1 + x)];
    return std::make_unique<screens::opening_screen>(std::move(a),
                                                     static_cast<std::uint32_t>(ticks_ + 11));
}

// The whole arrival: the docking movie, then the cockpit the ship leaves the bay into.
std::unique_ptr<ui::screen> lightspeed_game::make_arrival(entt::entity home) {
    auto docking = make_docking();
    if (!docking)
        return nullptr;
    return std::make_unique<then_screen>(std::move(docking), [this, home]() -> std::unique_ptr<ui::screen> {
        leaving_bay_ = true;
        if (auto cockpit = make_combat(2, 2, false, home, true))
            return cockpit;
        return make_system_screen(home);
    });
}

// The ship's arrival at the home base: the movie's last stretch (no title) with the station and the
// ship flying in, the bay (refit.pan), and the doors of the cockpit sliding apart.
std::unique_ptr<ui::screen> lightspeed_game::make_docking() {
    if (!ship_assets_ || !flight_math_)
        return nullptr;
    auto models_file = files_->read("title3d1.zdt");
    auto cockpit = load_cockpit();
    if (!models_file || !cockpit || !cockpit->pal)
        return nullptr;
    auto unpacked = formats::unpack_data_file(*models_file);
    if (!unpacked)
        return nullptr;
    auto catalog = formats::parse_model_catalog(*unpacked);
    if (!catalog)
        return nullptr;
    screens::opening_screen::assets a;
    a.models = std::make_shared<const formats::model_catalog>(std::move(*catalog));
    a.trig = ship_assets_->trig;
    a.math = flight_math_;
    a.star_tables = star_tables_;
    // The colours: the ships' (the catalog's US3D) under the cockpit's own.
    a.palette = ship_assets_->palette;
    for (std::size_t i = 0; i < 192; ++i)
        a.palette.colors[i] = cockpit->pal->colors[i];
    if (auto pan_bytes = files_->read("refit.pan")) {
        if (auto pan = formats::parse_pan(*pan_bytes))
            if (pan->background)
                a.bay_animation = std::make_shared<const formats::pan_file>(std::move(*pan));
    }
    a.cockpit = cockpit;
    if (auto pan_bytes = files_->read("out1.pan")) {
        if (auto pan = formats::parse_pan(*pan_bytes))
            a.doors_animation = std::make_shared<const formats::pan_file>(std::move(*pan));
    }
    a.glow_shades = glow_shades_;
    a.blink_tables = blink_tables_;
    return std::make_unique<screens::opening_screen>(std::move(a), static_cast<std::uint32_t>(ticks_ + 11), true);
}

ending_state lightspeed_game::ending_state_of_world() const {
    // How the expedition went, as far as the world knows.
    ending_state state;
    state.cluster = current_cluster_;
    // A race is gone when none of its systems is still standing (the original's flag for a
    // system taken is the trailer's fourth byte).
    std::array<int, 17> systems_left{};
    for (const auto e : world_.view<star_system_info>()) {
        const auto& info = world_.get<star_system_info>(e);
        if (info.race >= 2 && info.race < 19 && info.trailer[3] == 0)
            ++systems_left[static_cast<std::size_t>(info.race - 2)];
    }
    std::array<bool, 17> treaty{};
    for (const auto e : world_.view<variables>()) {
        const auto& vars = world_.get<variables>(e);
        state.score = static_cast<std::int32_t>(vars.get("score.total"));
        for (std::size_t r = 0; r < 17; ++r)
            treaty[r] = vars.get("treaty." + std::to_string(r + 2)) != 0 ||
                        vars.get(treaty_variable(r)) != 0;
    }
    for (const auto e : world_.view<trade::ship_cargo>())
        for (std::size_t r = 0; r < 4; ++r)
            state.resources[r] = world_.get<trade::ship_cargo>(e).goods.resources[r];
    for (std::size_t r = 0; r < 17; ++r) {
        // (Which races live in the cluster is a table of the program: a byte for each cluster.)
        const std::size_t at = r * 3 + static_cast<std::size_t>(current_cluster_);
        state.in_cluster[r] = ending_presence_.size() <= at || ending_presence_[at] != 0;
        state.destroyed[r] = systems_left[r] == 0;
        state.signed_treaty[r] = treaty[r];
    }
    for (const auto e : world_.view<system_deposits>())
        for (const auto slot : world_.get<system_deposits>(e).slots)
            if (slot == 0x14)
                ++state.colony;

    return state;
}

std::unique_ptr<ui::screen> lightspeed_game::make_ending() {
    if (build_id_.starts_with("hyperspeed"))
        return make_hyperspeed_ending(hyperspeed_ending_state_of_world());
    return make_ending(ending_state_of_world());
}

hyperspeed_ending_state lightspeed_game::hyperspeed_ending_state_of_world() const {
    hyperspeed_ending_state out;
    auto& e = out.expedition;
    e.cluster = current_cluster_;
    std::array<int, 29> systems_left{};
    for (const auto s : world_.view<star_system_info>()) {
        const auto& info = world_.get<star_system_info>(s);
        if (info.race >= 2 && info.race < 31 && info.trailer[3] == 0)
            ++systems_left[static_cast<std::size_t>(info.race - 2)];
    }
    const variables* vars = nullptr;
    for (const auto p : world_.view<variables>())
        vars = &world_.get<variables>(p);
    auto record_byte = [&](unsigned offset) {
        char text[16];
        std::snprintf(text, sizeof text, "var.%x", offset);
        return vars && vars->get(text) != 0;
    };
    if (vars)
        e.score = static_cast<std::int32_t>(vars->get("score.total"));
    for (const auto p : world_.view<trade::ship_cargo>())
        for (std::size_t r = 0; r < 4; ++r)
            e.resources[r] = world_.get<trade::ship_cargo>(p).goods.resources[r];
    for (const auto s : world_.view<system_deposits>())
        for (const auto slot : world_.get<system_deposits>(s).slots)
            if (slot == 0x14)
                ++e.colony;
    for (std::size_t r = 0; r < 29; ++r) {
        e.destroyed[r] = systems_left[r] == 0;
        e.treaty[r] = record_byte(static_cast<unsigned>(r * 29 + 8));
        const std::size_t at = r * 5 + static_cast<std::size_t>(current_cluster_);
        out.in_cluster[r] = ending_presence_.size() <= at || ending_presence_[at] != 0;
    }
    for (std::size_t k = 0; k < 5; ++k)
        e.prizes[k] = record_byte(0x217 + static_cast<unsigned>(k));
    return out;
}

std::unique_ptr<ui::screen> lightspeed_game::make_hyperspeed_ending(const hyperspeed_ending_state& state) {
    auto strings_file = files_->read("ending.bin");
    if (!strings_file)
        return nullptr;
    hyperspeed_ending_words words;
    words.file = parse_ending_strings(std::vector<std::uint8_t>(strings_file->begin(), strings_file->end()));
    words.program = ending_program_words_;
    if (!words.complete())
        return nullptr;
    return make_ending_screen(make_hyperspeed_ending_page(state, words, static_cast<int>(ticks_)),
                              hyperspeed_ending_variant(state));
}

std::unique_ptr<ui::screen> lightspeed_game::make_ending(const ending_state& state) {
    auto strings_file = files_->read("ending.bin");
    if (!strings_file)
        return nullptr;
    ending_words words;
    words.file = parse_ending_strings(std::vector<std::uint8_t>(strings_file->begin(), strings_file->end()));
    words.program = ending_program_words_;
    if (!words.complete())
        return nullptr;
    return make_ending_screen(make_ending_page(state, words, static_cast<int>(ticks_)), ending_variant(state));
}

std::unique_ptr<ui::screen> lightspeed_game::make_ending_screen(ending_page page, int variant) {
    if (!flight_math_ || ending_picture_name_.empty() || ending_program_words_.size() < ending_words::program_count)
        return nullptr;
    auto pan_file = files_->read("ending.pan");
    auto pic_file = files_->read(ending_picture_name_);
    auto font_file = files_->read("aliens.fnt");
    if (!pan_file || !pic_file || !font_file)
        return nullptr;
    auto pan = formats::parse_pan(*pan_file);
    auto pic_parsed = formats::parse_pic(*pic_file);
    auto fonts = formats::parse_fnt(*font_file);
    if (!pan || !pic_parsed || !pic_parsed->image || !fonts || fonts->size() < 9)
        return nullptr;
    auto pic = &*pic_parsed->image;
    ending_screen::assets a;
    a.scene = std::make_shared<const formats::pan_file>(std::move(*pan));
    // (The picture carries the upper colours; the scene's animation has the lower.)
    a.palette_picture = *pic;
    a.palette_picture.pal = content::palette{};
    if (pic_parsed->palette)
        for (int i = pic_parsed->palette->first; i <= pic_parsed->palette->last && i < 256; ++i)
            a.palette_picture.pal->colors[static_cast<std::size_t>(i)] =
                pic_parsed->palette->colors.colors[static_cast<std::size_t>(i)];
    a.planet.width = 0xEE, a.planet.height = 0xC6;
    a.planet.pixels.resize(static_cast<std::size_t>(a.planet.width * a.planet.height));
    for (int y = 0; y < a.planet.height; ++y)
        for (int x = 0; x < a.planet.width; ++x)
            a.planet.pixels[static_cast<std::size_t>(y * a.planet.width + x)] =
                pic->pixels[static_cast<std::size_t>(y * pic->width + 0x28 + x)];
    a.font = (*fonts)[8]; // (the ninth font: the program asks for number 9 of the file)
    a.page = std::move(page);
    a.variant = variant;
    a.groups = ending_groups_;
    a.math = flight_math_;
    a.star_tables = star_tables_;
    return std::make_unique<ending_screen>(std::move(a), static_cast<std::uint32_t>(ticks_ + 5));
}

std::unique_ptr<ui::screen> lightspeed_game::start_new_game(int cluster_index) {
    const std::string file = "clust" + std::to_string(cluster_index) + ".bin";
    auto bytes = files_->read(file);
    if (!bytes)
        return nullptr;
    auto cluster = formats::parse_cluster(*bytes);
    if (!cluster)
        return nullptr;
    world_.clear();
    forced_meeting_ = 0; // (a meeting waiting in the game before is not this one's)
    const auto systems = spawn_cluster(world_, *cluster);
    const auto player = ensure_player(world_, systems.empty() ? entt::null : systems.front());
    world_.emplace_or_replace<trade::ship_cargo>(
        player, trade::ship_cargo{starting_goods_, trade::full_fuel});
    // The relations a new game starts with: the Fel stand at 12 (their second band) with no
    // contacts.
    auto& vars = world_.get<variables>(player).values;
    {
        race_bytes bytes(vars);
        start_races(bytes, build_id_.starts_with("hyperspeed"));
    }
    current_cluster_ = cluster_index;
    ticks_ = 0;
    // A new game starts with the ship ten units off the home base's place on the chart.
    ship_adrift_ = !systems.empty();
    if (ship_adrift_) {
        const auto& home = world_.get<star_system_info>(systems.front());
        space_position_ = {static_cast<std::int16_t>(home.x + 10), static_cast<std::int16_t>(home.y + 10), home.z};
    }
    journey_from_ = entt::null;
    return make_chart();
}

std::unique_ptr<ui::screen> lightspeed_game::begin_new_game(int cluster_index) {
    auto chart = start_new_game(cluster_index);
    if (!chart)
        return nullptr;
    // A new game starts in the cockpit with the Monad's test (the single ship of the third level,
    // already fighting); when it is over the ship is adrift in its cockpit, ten units from the home
    // base, and the chart is one key away.
    auto fight = make_combat(16, 3, false, entt::null, false, true);
    if (!fight)
        return chart;
    return std::make_unique<then_screen>(std::move(fight), [this]() -> std::unique_ptr<ui::screen> {
        if (auto cockpit = make_combat(2, 2, false, entt::null, true))
            return cockpit;
        return make_chart();
    });
}

std::unique_ptr<ui::screen> lightspeed_game::make_chart() {
    auto systems = systems_in_file_order(world_);
    screens::environment env{world_, strings_};
    auto chart = std::make_unique<screens::starmap_screen>(
        env, std::move(systems),
        [this](entt::entity system) -> std::unique_ptr<ui::screen> { return make_system_screen(system); });
    if (current_cluster_ == 3 && build_id_.starts_with("hyperspeed"))
        chart->move_eye(400);
    chart->set_travel([this](entt::entity to, std::string& refusal) { return travel_to(to, refusal); });
    chart->set_mine([this](entt::entity system, int body) { return mine_from_chart(system, body); });
    chart->set_fuel_cost([this](entt::entity to) {
        return spindrive_fuel(journey_distance(to), player_ship_.working_in_fourth_group());
    });
    chart->set_state([this] {
        screens::starmap_screen::state s;
        s.ship = ship_position();
        for (const auto p : world_.view<player_tag, location>()) {
            s.here = world_.get<location>(p).system;
            if (s.here == entt::null)
                s.here = journey_from_;
            const auto& cargo = world_.try_get<trade::ship_cargo>(p);
            if (cargo)
                s.fuel = cargo->fuel, s.missiles = cargo->missiles;
            const auto* vars = world_.try_get<variables>(p);
            if (vars)
                s.race_met = [vars](int race) {
                    return vars->get("raw." + [&] {
                        char text[16];
                        std::snprintf(text, sizeof text, "%x", race_record(race, 10));
                        return std::string(text);
                    }()) != 0;
                };
        }
        s.systems = &player_ship_;
        return s;
    });
    if (!cockpit_)
        cockpit_ = load_cockpit();
    if (!chart_palette_)
        load_chart_palette();
    if (chart_palette_ && ship_assets_ && flight_math_) {
        if (cockpit_ && chart_text_.size() >= 4) {
            screens::starmap_screen::assets a;
            a.cockpit.picture = cockpit_;
            a.cockpit.lights = lights_;
            for (std::size_t i = 0; i < a.cockpit.glow_shades.size(); ++i)
                a.cockpit.glow_shades[i] = static_cast<std::uint16_t>(glow_shades_[i]);
            a.cockpit.blink_tables = blink_tables_;
            a.palette = *chart_palette_;
            a.math = flight_math_;
            a.font = message_font_;
            a.fuel_required = chart_text_[0];
            a.fuel_onboard = chart_text_[1];
            a.unknown_system = chart_text_[2];
            a.gathering = chart_text_[3];
            a.info = load_chart_information();
            chart->set_assets(std::move(a));
        }
    }
    chart->set_end_check([this]() -> std::unique_ptr<ui::screen> {
        return expedition_complete() ? make_ending() : nullptr;
    });
    return chart;
}

screens::starmap_screen::assets::information lightspeed_game::load_chart_information() {
    screens::starmap_screen::assets::information info;
    auto first = [&](const char* id) -> const core::byte_vector* {
        const auto it = chart_information_data_.find(id);
        return it == chart_information_data_.end() ? nullptr : &it->second;
    };
    if (const auto* words = first("chart.info_words"))
        info.words = split_strings(*words);
    if (const auto* names = first("chart.info_names"))
        info.names = split_strings(*names);
    if (const auto* planets = first("chart.info_planet_pictures"))
        for (std::size_t t = 0; t < 5 && 2 * t + 1 < planets->size(); ++t)
            info.planet_picture.push_back((*planets)[2 * t + 1]); // (the second of each pair is the VGA one)
    const auto* file = first("chart.info_picture");
    const auto* pieces = first("chart.info_pieces");
    if (!file || !pieces)
        return info;
    std::string name;
    for (const auto c : *file) {
        if (c == 0)
            break;
        name.push_back(static_cast<char>(c));
    }
    auto bytes = files_->read(name);
    if (!bytes)
        return info;
    auto picture = formats::load_pic_image(*bytes);
    if (!picture)
        return info;
    // Six rectangles of four words (left, top, right, bottom): the picture inside the frame.
    for (std::size_t i = 0; i < 6 && 8 * i + 7 < pieces->size(); ++i) {
        const auto word = [&](std::size_t at) { return (*pieces)[8 * i + at] | (*pieces)[8 * i + at + 1] << 8; };
        const int left = word(0) + 1, top = word(2) + 1, width = word(4) - word(0) - 1, height = word(6) - word(2) - 1;
        content::image piece;
        piece.width = width, piece.height = height;
        if (left + width > picture->width || top + height > picture->height || width <= 0 || height <= 0) {
            info.pictures.push_back(std::move(piece));
            continue;
        }
        for (int y = 0; y < height; ++y) {
            const auto row = picture->pixels.begin() + (top + y) * picture->width + left;
            piece.pixels.insert(piece.pixels.end(), row, row + width);
        }
        info.pictures.push_back(std::move(piece));
    }
    return info;
}

void lightspeed_game::load_chart_palette() {
    chart_palette_ = load_named_palette("NAV.PAL");
}

std::optional<content::palette> lightspeed_game::load_named_palette(const std::string& wanted) {
    auto palettes_file = files_->read("pal3d.cat");
    if (!palettes_file || !ship_assets_ || !cockpit_)
        return std::nullopt;
    auto members = formats::parse_cat(*palettes_file);
    if (!members)
        return std::nullopt;
    content::palette colours = ship_assets_->palette;
    if (cockpit_->pal)
        for (std::size_t i = 0; i < 192; ++i)
            colours.colors[i] = cockpit_->pal->colors[i];
    for (const auto& member : *members) {
        std::string name = member.name;
        for (auto& c : name)
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        if (name != wanted)
            continue;
        auto pic = formats::parse_pic(formats::cat_member(*palettes_file, member));
        if (!pic || !pic->palette)
            return std::nullopt;
        for (int i = pic->palette->first; i <= pic->palette->last && i < 256; ++i)
            colours.colors[static_cast<std::size_t>(i)] = pic->palette->colors.colors[static_cast<std::size_t>(i)];
        return colours;
    }
    return std::nullopt;
}

// The ship's place: where its system is, or where the last leg left it in space.
std::array<std::int16_t, 3> lightspeed_game::ship_position() const {
    if (ship_adrift_)
        return space_position_;
    for (const auto p : world_.view<player_tag, location>()) {
        const auto at = world_.get<location>(p).system;
        if (at != entt::null && world_.all_of<star_system_info>(at)) {
            const auto& s = world_.get<star_system_info>(at);
            return {s.x, s.y, s.z};
        }
    }
    return space_position_;
}

// The journey to a system: how far it is and what the drive burns (the whole distance's cost is
// what the chart shows; the ship burns each leg's, which can differ by a rounding).
int lightspeed_game::journey_distance(entt::entity to) const {
    const auto& b = world_.get<star_system_info>(to);
    const auto from = ship_position();
    return system_distance(b.x - from[0], b.y - from[1], b.z - from[2]);
}

std::string lightspeed_game::journey_line(entt::entity to) const {
    int fuel = 0;
    for (const auto e : world_.view<trade::ship_cargo>())
        fuel = world_.get<trade::ship_cargo>(e).fuel;
    return "FUEL " + std::to_string(fuel) + "  COST " +
           std::to_string(spindrive_fuel(journey_distance(to), player_ship_.working_in_fourth_group()));
}

std::unique_ptr<ui::screen> lightspeed_game::make_status_page() {
    if (!flight_math_ || !ship_assets_ || status_words_.size() < 20)
        return nullptr;
    if (!cockpit_)
        cockpit_ = load_cockpit();
    if (!status_palette_)
        status_palette_ = load_named_palette("US3D.PAL");
    if (!cockpit_ || !status_palette_)
        return nullptr;
    screens::status_screen::assets a;
    a.cockpit.picture = cockpit_;
    a.cockpit.lights = lights_;
    for (std::size_t i = 0; i < a.cockpit.glow_shades.size(); ++i)
        a.cockpit.glow_shades[i] = static_cast<std::uint16_t>(glow_shades_[i]);
    a.cockpit.blink_tables = blink_tables_;
    a.palette = *status_palette_;
    a.math = flight_math_;
    a.font = message_font_;
    a.words = status_words_;
    // The four resources' icons: pieces of a picture, 19 x 17, in the order of the page's counts.
    if (auto bytes = files_->read(status_picture_name_))
        if (auto picture = formats::load_pic_image(*bytes)) {
            constexpr std::array<std::array<int, 2>, 4> at{{{1, 1}, {1, 0x13}, {0x15, 1}, {0x15, 0x13}}};
            for (std::size_t i = 0; i < 4; ++i) {
                auto& icon = a.icons[i];
                icon.width = 0x13, icon.height = 0x11;
                if (at[i][0] + icon.width > picture->width || at[i][1] + icon.height > picture->height)
                    continue;
                for (int y = 0; y < icon.height; ++y) {
                    const auto row = picture->pixels.begin() + (at[i][1] + y) * picture->width + at[i][0];
                    icon.pixels.insert(icon.pixels.end(), row, row + icon.width);
                }
            }
        }
    if (build_id_.starts_with("hyperspeed"))
        return make_hyperspeed_status_page(std::move(a));
    const auto state = ending_state_of_world();
    screens::status_screen::data d;
    for (std::size_t i = 0; i < 4; ++i)
        d.found[i] = state.resources[i];
    d.goal = current_cluster_ == 2 ? 10 : 5;
    d.colonies = state.colony;
    for (std::size_t r = 0; r < 17; ++r) {
        if (!state.in_cluster[r])
            continue;
        if (state.signed_treaty[r])
            d.treaties.push_back(screens::race_name(strings_, static_cast<int>(r) + 2));
        if (state.destroyed[r])
            d.eliminated.push_back(screens::race_name(strings_, static_cast<int>(r) + 2));
    }
    d.time = state.score;
    int fuel = 0, missiles = 0;
    for (const auto e : world_.view<trade::ship_cargo>()) {
        fuel = world_.get<trade::ship_cargo>(e).fuel;
        missiles = world_.get<trade::ship_cargo>(e).missiles;
    }
    d.pods = survey::starting_pods; // (until the ship's hold says otherwise)
    for (const auto e : world_.view<survey::mining_hold>())
        d.pods = world_.get<survey::mining_hold>(e).pods;
    for (const auto e : world_.view<variables>())
        if (world_.get<variables>(e).get("carries_item") != 0)
            d.carried.push_back(status_words_[16]);
    const int table = current_cluster_ == 2 ? 403 : 110;
    d.rating = std::max(0, expedition_rating(state) * 100 / table);
    return std::make_unique<screens::status_screen>(std::move(a), std::move(d), fuel, missiles, &player_ship_);
}

std::unique_ptr<ui::screen> lightspeed_game::make_hyperspeed_status_page(screens::status_screen::assets a) {
    // Hyperspeed's page: 29 races (those that live in the cluster), the trade permit and the trajans
    // among what is carried, and the performance set against the cluster's own best.
    hyperspeed_expedition e;
    e.cluster = current_cluster_;
    std::array<int, 29> systems_left{};
    for (const auto s : world_.view<star_system_info>()) {
        const auto& info = world_.get<star_system_info>(s);
        if (info.race >= 2 && info.race < 31 && info.trailer[3] == 0)
            ++systems_left[static_cast<std::size_t>(info.race - 2)];
    }
    screens::status_screen::data d;
    int fuel = 0, missiles = 0;
    const variables* vars = nullptr;
    for (const auto p : world_.view<variables>())
        vars = &world_.get<variables>(p);
    auto record_byte = [&](unsigned offset) { return vars && vars->get("raw." + [&] {
                                                   char text[16];
                                                   std::snprintf(text, sizeof text, "%x", 0x0 + offset);
                                                   return std::string(text);
                                               }()) != 0; };
    if (vars)
        e.score = static_cast<std::int32_t>(vars->get("score.total"));
    for (const auto p : world_.view<trade::ship_cargo>()) {
        fuel = world_.get<trade::ship_cargo>(p).fuel;
        missiles = world_.get<trade::ship_cargo>(p).missiles;
        for (std::size_t r = 0; r < 4; ++r)
            e.resources[r] = world_.get<trade::ship_cargo>(p).goods.resources[r];
    }
    for (const auto s : world_.view<system_deposits>())
        for (const auto slot : world_.get<system_deposits>(s).slots)
            if (slot == 0x14)
                ++e.colony;
    for (std::size_t r = 0; r < 29; ++r) {
        e.destroyed[r] = systems_left[r] == 0;
        e.treaty[r] = record_byte(static_cast<unsigned>(r * 29 + 8));
        // (Which races live in the cluster is a table of the program: a byte for each of the clusters.)
        const std::size_t at = r * 5 + static_cast<std::size_t>(current_cluster_);
        if (ending_presence_.size() > at && ending_presence_[at] == 0)
            continue;
        if (e.treaty[r])
            d.treaties.push_back(screens::race_name(strings_, static_cast<int>(r) + 2));
        if (e.destroyed[r])
            d.eliminated.push_back(screens::race_name(strings_, static_cast<int>(r) + 2));
    }
    for (std::size_t k = 0; k < 5; ++k)
        e.prizes[k] = record_byte(0x217 + static_cast<unsigned>(k));
    const auto cluster = static_cast<std::size_t>(current_cluster_);
    d.goal = cluster < status_goals_.size() ? status_goals_[cluster] : 0;
    d.found = {e.resources[0], e.resources[1], e.resources[2], e.resources[3]};
    d.colonies = e.colony;
    d.two_columns = true;
    d.time = e.score;
    d.pods = survey::starting_pods;
    for (const auto p : world_.view<survey::mining_hold>())
        d.pods = world_.get<survey::mining_hold>(p).pods;
    if (record_byte(0xF6))
        d.carried.push_back(status_words_[16]);
    if (record_byte(0x2FF))
        d.carried.push_back(status_words_[20]);
    if (record_byte(0x26E))
        d.carried.push_back(status_words_[21]);
    const int divisor = cluster < status_divisors_.size() ? status_divisors_[cluster] : 1;
    d.rating = std::max(0, hyperspeed_rating(e) * 100 / (divisor != 0 ? divisor : 1));
    // The page after this one: every resource at its goal and a colony settled.
    if (e.colony != 0 && d.goal > 0 && std::all_of(d.found.begin(), d.found.end(), [&](int n) { return n >= d.goal; }))
    {
        d.congratulation = congratulation_;
        d.congratulated = [this] {
            for (const auto p : world_.view<variables>())
                world_.get<variables>(p).values["status.congratulated"] = 1;
        };
    }
    return std::make_unique<screens::status_screen>(std::move(a), std::move(d), fuel, missiles, &player_ship_);
}

std::string lightspeed_game::mine_from_chart(entt::entity system, int body) {
    // The original's mine key on a planet's information page, refusals in its order.
    auto word = [this](std::size_t i) { return i < mine_words_.size() ? mine_words_[i] : std::string(); };
    const auto player = ensure_player(world_);
    auto& info = world_.get<star_system_info>(system);
    auto* deposits = world_.try_get<system_deposits>(system);
    auto& hold = world_.get_or_emplace<survey::mining_hold>(player);
    survey::mining_site site;
    site.is_current = world_.get<location>(player).system == system;
    site.minable = info.trailer[2] != 0;
    std::size_t slot = deposits ? deposits->slots.size() : 0;
    if (body >= 1 && deposits && static_cast<std::size_t>(body - 1) < deposits->slots.size())
        slot = static_cast<std::size_t>(body - 1);
    site.deposit = deposits && slot < deposits->slots.size() ? deposits->slots[slot] : survey::no_deposit;
    switch (survey::mine(hold, site)) {
    case survey::mine_result::mined: {
        deposits->slots[slot] = site.deposit;
        // What is mined goes into the hold's resource counts.
        const int type = survey::deposit_type(site.deposit);
        if (auto* cargo = world_.try_get<trade::ship_cargo>(player);
            cargo && type >= 0 && static_cast<std::size_t>(type) < cargo->goods.resources.size())
            ++cargo->goods.resources[static_cast<std::size_t>(type)];
        return {};
    }
    case survey::mine_result::not_in_view: return word(0);
    case survey::mine_result::not_here: return word(1);
    case survey::mine_result::no_pods: return word(2);
    case survey::mine_result::not_minable: return word(3);
    case survey::mine_result::no_deposit: return word(4);
    case survey::mine_result::already_mined: return word(5);
    }
    return {};
}

std::unique_ptr<ui::screen> lightspeed_game::make_system_screen(entt::entity system) {
    return std::make_unique<screens::system_screen>(
        screens::environment{world_, strings_}, system,
        [this](int race) { return make_conversation(race); },
        [this](int race) { return make_trade(race); }, [this] { return make_ship_view(); },
        [this] { return make_flight(); },
        [this](int race, entt::entity at) {
            const auto& info = world_.get<star_system_info>(at);
            // A home world's base brings the fleet of the first kind of fight, a colony's the second.
            return make_combat(race, info.kind == 2 ? 0 : 1, false, at);
        });
}

std::unique_ptr<ui::screen> lightspeed_game::make_page_here() {
    for (const auto e : world_.view<location>()) {
        const auto at = world_.get<location>(e).system;
        if (at != entt::null)
            return make_system_screen(at);
    }
    return nullptr;
}

bool lightspeed_game::treaty_with(int race) const {
    for (const auto e : world_.view<variables>()) {
        const auto& vars = world_.get<variables>(e);
        const auto index = static_cast<std::size_t>(race - 2);
        if (vars.get("treaty." + std::to_string(race)) != 0 || vars.get(treaty_variable(index)) != 0)
            return true;
    }
    return false;
}

std::unique_ptr<ui::screen> lightspeed_game::travel_to(entt::entity to, std::string& refusal) {
    const auto player = ensure_player(world_);
    {
        // The chosen system is where the ship is: the original's drive key says there is nowhere
        // to go (the system has no page of its own).
        const auto& there = world_.get<star_system_info>(to);
        const auto here = ship_position();
        if (there.x == here[0] && there.y == here[1] && there.z == here[2]) {
            refusal = travel_words(12); // NO (a line of the game)
            return nullptr;
        }
    }
    if (world_.get<trade::ship_cargo>(player).fuel <= 0) {
        refusal = travel_words(13); // (a line of the game)
        return nullptr;
    }
    begin_journey(to);
    return drive_view(fly_on(), 100 + 8 * std::max(0, static_cast<int>(journey_.legs.size()) - 2));
}

void lightspeed_game::begin_journey(entt::entity to) {
    journey_ = {};
    for (const auto p : world_.view<player_tag, location>())
        if (world_.get<location>(p).system != entt::null)
            journey_from_ = world_.get<location>(p).system;
    journey_.to = to;
    journey_.legs = journey_legs(journey_distance(to));
    const auto from = ship_position();
    for (std::size_t i = 0; i < 3; ++i)
        journey_.at.sixteenths[i] = static_cast<std::int16_t>(from[i] * 16);
    journey_.at.whole = from;
    journey_.active = true;
    ship_adrift_ = false; // (from here the ship is wherever the journey has it)
}

// Why the emergency spindrive will not do (in the order the original asks): no working navigator,
// nowhere chosen to go, or no fuel.
std::string lightspeed_game::emergency_refusal(const combat::ship_systems& ship) const {
    if (ship.at(0x76) == 0) {
        const bool none_spare = ship.spares[9] == 0 && ship.spares[20] == 0 && ship.spares[31] == 0;
        return travel_words(none_spare ? 11 : 10);
    }
    const auto here = ship_position();
    if (journey_.to == entt::null || !world_.valid(journey_.to) ||
        !world_.all_of<star_system_info>(journey_.to))
        return travel_words(12);
    const auto& there = world_.get<star_system_info>(journey_.to);
    if (there.x == here[0] && there.y == here[1] && there.z == here[2])
        return travel_words(12);
    for (const auto e : world_.view<trade::ship_cargo>())
        if (world_.get<trade::ship_cargo>(e).fuel <= 0)
            return travel_words(13);
    return {};
}

// Out of the fight on the drive: on to the chosen system.
std::unique_ptr<ui::screen> lightspeed_game::plain_spindrive(const combat::ship_systems& ship, int missiles) {
    player_ship_ = ship;
    for (const auto entity : world_.view<trade::ship_cargo>())
        world_.get<trade::ship_cargo>(entity).missiles = missiles;
    begin_journey(journey_.to);
    return drive_view(fly_on(), 100 + 8 * std::max(0, static_cast<int>(journey_.legs.size()) - 2));
}

// Out of the fight at a price: ten hits of one point each on the ship, then on to the chosen system.
std::unique_ptr<ui::screen> lightspeed_game::emergency_spindrive(combat::ship_systems& ship,
                                                                  int missiles, core::rng& rng) {
    auto& vars = world_.get<variables>(ensure_player(world_)).values;
    vars["escape_cost"] += 6;
    // Ten hits, each said as it lands: the components lost so far (half a second of the original's
    // clock each).
    auto counts = std::make_shared<std::vector<int>>();
    int lost = 0;
    for (int i = 0; i < 10; ++i) {
        if (ship.damage(1, rng) == 0)
            ++lost;
        counts->push_back(lost);
    }
    player_ship_ = ship;
    for (const auto entity : world_.view<trade::ship_cargo>())
        world_.get<trade::ship_cargo>(entity).missiles = missiles;
    const auto to = journey_.to;
    auto step = std::make_shared<std::function<std::unique_ptr<ui::screen>(std::size_t)>>();
    // (The step holds itself only weakly: the screens that go on to the next hold it.)
    *step = [this, to, counts, weak = std::weak_ptr(step)](std::size_t i) -> std::unique_ptr<ui::screen> {
        if (i >= counts->size()) {
            begin_journey(to);
            return drive_view(fly_on(), 100 + 8 * std::max(0, static_cast<int>(journey_.legs.size()) - 2));
        }
        auto next = [step = weak.lock(), i] { return (*step)(i + 1); };
        return std::make_unique<screens::alert_screen>(std::to_string((*counts)[i]) + travel_words(16),
                                                       30 * 70 / 60, next, next);
    };
    return (*step)(0);
}

std::unique_ptr<ui::screen> lightspeed_game::drive_view(std::unique_ptr<ui::screen> next, int frames) {
    if (!next)
        return next;
    drive_frames_ = frames;
    drive_next_ = std::make_shared<std::unique_ptr<ui::screen>>(std::move(next));
    auto rush = make_combat(2, 2, false, entt::null, true);
    drive_frames_ = 0;
    if (!rush) {
        auto kept = std::move(*drive_next_);
        drive_next_.reset();
        return kept;
    }
    return rush;
}

// Flies the legs one after another; a leg may meet someone. Returns the screen that follows: an
// encounter, or the system the ship arrives at.
std::unique_ptr<ui::screen> lightspeed_game::fly_on() {
    const auto player = ensure_player(world_);
    auto& cargo = world_.get<trade::ship_cargo>(player);
    auto& vars = world_.get<variables>(player).values;
    const auto& target = world_.get<star_system_info>(journey_.to);
    const std::array<std::int16_t, 3> destination{target.x, target.y, target.z};
    const int working = player_ship_.working_in_fourth_group();
    const int stages = static_cast<int>(journey_.legs.size()) - 1; // (the last is the remainder)
    while (journey_.active) {
        const int k = static_cast<int>(journey_.next);
        const int leg = journey_.legs[journey_.next++];
        vars["score.total"] += leg; // (the time the expedition takes)
        vars["time.since_home"] += leg;
        if (current_cluster_ == 1)
            first_cluster_events(leg);
        else if (current_cluster_ == 2)
            second_cluster_events();
        else if (current_cluster_ == 3 && build_id_.starts_with("hyperspeed"))
            third_cluster_events();
        else if (current_cluster_ == 4 && build_id_.starts_with("hyperspeed"))
            fourth_cluster_events();
        const int burn = spindrive_fuel(leg, working);
        if (burn > cargo.fuel) {
            // Dry in the middle of nowhere: the tanks are empty and the ship stays where it is.
            cargo.fuel = 0;
            journey_.active = false;
            world_.get<location>(player).system = entt::null;
            // (Adrift: the cockpit, in open space, where the escape pod is.)
            auto cockpit = [this]() -> std::unique_ptr<ui::screen> {
                return make_combat(2, 2, false, entt::null, true);
            };
            return std::make_unique<screens::alert_screen>(travel_words(8), 4 * 70, cockpit, cockpit);
        }
        cargo.fuel -= burn;
        if (k >= stages) {
            // The last stretch brings the ship to the system.
            journey_.active = false;
            space_position_ = destination;
            world_.get<location>(player).system = journey_.to;
            if (build_id_.starts_with("hyperspeed"))
                arrival_events(journey_.to);
            if (target.race == 1)
                visit_home();
            if (target.race != 1)
                world_.get<star_system_info>(journey_.to).trailer[1] = 1; // (visited)
            // Near the system, in the cockpit: the probe reads it. At the home base the ship first
            // docks (the original's arrival movie), and leaves the bay into the cockpit.
            if (target.race == 1)
                if (auto arrival = make_arrival(journey_.to))
                    return arrival;
            // A system with a race that is not taken shows its base and ships (the approach: the
            // enemy warns the ship off unless there is a treaty; the original shows them on arrival).
            if (target.race >= 2 && target.trailer[3] == 0)
                if (auto near = make_combat(target.race, target.kind == 2 ? 0 : 1, true, journey_.to))
                    return near;
            if (target.race != 1)
                if (auto cockpit = make_combat(2, 2, false, journey_.to, true))
                    return cockpit;
            return make_system_screen(journey_.to);
        }
        journey_.at = journey_step(journey_.at, destination, stages, k);
        space_position_ = journey_.at.whole;
        world_.get<location>(player).system = entt::null;

        encounter_world w;
        w.cluster = current_cluster_;
        w.hyperspeed = build_id_.starts_with("hyperspeed");
        w.random = [this] { return static_cast<int>(rng_.next15()); };
        const auto in_file_order = systems_in_file_order(world_);
        for (const auto e : in_file_order) {
            const auto& s = world_.get<star_system_info>(e);
            w.systems.push_back({s.x, s.y, s.z, s.race});
        }
        w.position = space_position_;
        w.lives = [this](int race) {
            for (const auto e : world_.view<star_system_info>()) {
                const auto& s = world_.get<star_system_info>(e);
                if (s.race == race && s.trailer[3] == 0)
                    return true;
            }
            return false;
        };
        w.signed_treaty = [this](int race) { return treaty_with(race); };
        w.forced = &forced_meeting_;
        const auto met = roll_encounter(w);
        if (met.race == -1)
            continue;
        const bool attacks = race_attacks(
            current_cluster_, met.race,
            [&](unsigned address) {
                char name[16];
                std::snprintf(name, sizeof name, "raw.%x", address);
                return static_cast<int>(vars.count(name) ? vars.at(name) : 0);
            },
            [this] { return static_cast<int>(rng_.next15()); });
        const int race = met.race, level = met.level;
        auto attack = [this, race, level]() -> std::unique_ptr<ui::screen> {
            // The ship is pulled out of the drive; the journey ends where it is.
            journey_.active = false;
            return make_combat(race, level, false);
        };
        auto announce = [this, race, attack]() -> std::unique_ptr<ui::screen> {
            journey_.active = false;
            const auto& v = world_.get<variables>(ensure_player(world_)).values;
            const unsigned met_at = 0x0 + 8 + 2 + 29u * static_cast<unsigned>(race - 2);
            char name[16];
            std::snprintf(name, sizeof name, "raw.%x", met_at);
            const auto known = v.find(name);
            const std::string text = known != v.end() && known->second != 0
                                         ? screens::race_name(strings_, race) + travel_words(3)
                                         : travel_words(4);
            return std::make_unique<screens::alert_screen>(text, 4 * 70, attack, attack);
        };
        if (!attacks) {
            // A race that does not attack offers the ship the chance to attack it; if the
            // moment passes, the journey goes on.
            return std::make_unique<screens::alert_screen>(
                travel_words(1), 4 * 70, announce, [this] { return fly_on(); });
        }
        if (stages == 1 || k != stages - 1)
            return announce();
        // (A race that attacks on the last of several legs lets the ship through.)
    }
    return nullptr;
}

// What the first cluster's races do as time passes (each stretch of a journey): the Broodmasters
// come back to a system that has been taken (some time after any has been), and the Cicis, once
// their standing is high, send a ship to find the player.
void lightspeed_game::first_cluster_events(int time) {
    auto& vars = world_.get<variables>(ensure_player(world_)).values;
    const auto in_file_order = systems_in_file_order(world_);
    auto live = [&](int race) {
        int n = 0;
        for (const auto e : in_file_order) {
            const auto& s = world_.get<star_system_info>(e);
            n += s.race == race && s.trailer[3] == 0;
        }
        return n;
    };
    if (live(2) != 0) {
        bool any_taken = false;
        for (const auto e : in_file_order)
            any_taken = any_taken || world_.get<star_system_info>(e).trailer[3] != 0;
        if (any_taken)
            vars["time.brood"] += time;
        if (vars["time.brood"] > 800) {
            for (const auto e : in_file_order) {
                auto& s = world_.get<star_system_info>(e);
                if (s.trailer[3] == 1 && s.race != 2) {
                    vars["time.brood"] = 0;
                    s.name = brood_colony_name_;
                    s.race = 2;
                    s.trailer[5] = 1; // a colony
                    s.trailer[3] = 0; // not taken
                    s.header_fields[2] = brood_symbol_;
                    break;
                }
            }
        }
    }
    race_bytes bytes(vars);
    if (live(3) != 0) {
        const bool standing_high = static_cast<std::int8_t>(bytes.get(0x1E)) > 0x12; // (a signed byte)
        if (standing_high)
            vars["time.cicis"] += time;
        if (vars["time.cicis"] >= 600 && standing_high && bytes.get(0x1F) == 0) {
            forced_meeting_ = 3;
            vars["time.cicis"] = 0;
        }
    }
    if (build_id_.starts_with("hyperspeed"))
        hyperspeed_race_events(vars);
    else
        settle_first_cluster(bytes);
}

// The Athdalde speak of a race: the race of a world not taken, chosen at random (never the races
// numbered 0, 1, 3, 9, 11, 13, 16 and 18), kept as the race's number less two.
void lightspeed_game::pick_named_race(std::map<std::string, std::int64_t>& vars) {
    const auto in_file_order = systems_in_file_order(world_);
    if (in_file_order.empty())
        return;
    int named = -1;
    do {
        const auto& s = world_.get<star_system_info>(
            in_file_order[static_cast<std::size_t>(rng_.next15()) % in_file_order.size()]);
        if (s.trailer[3] != 0)
            continue;
        const int race = s.race;
        named = race;
        if (race == 9 || race == 0x10 || race == 0xd || race == 3 || race == 0x12 || race == 0xb ||
            race == 1 || race == 0)
            named = -1;
    } while (named == -1);
    race_bytes(vars).set(0x0, named - 2);
}

int lightspeed_game::live_worlds(int race) const {
    int n = 0;
    for (const auto e : world_.view<star_system_info>()) {
        const auto& s = world_.get<star_system_info>(e);
        n += s.race == race && s.trailer[3] == 0;
    }
    return n;
}

// What the second cluster's races do as time passes: the Athdalde's homeworld moves to a new
// system now and then (the old one is left a husk), the Broodmasters or the Dacians (whichever has
// more worlds) settle a taken system again, and a race wiped out lets the other settle at once.
void lightspeed_game::second_cluster_events() {
    auto& vars = world_.get<variables>(ensure_player(world_)).values;
    race_bytes bytes(vars);
    const auto in_file_order = systems_in_file_order(world_);
    const int count = static_cast<int>(in_file_order.size());
    if (count == 0 || second_names_.size() < 7)
        return;
    const std::int64_t now = vars["score.total"];
    const auto random = [this] { return static_cast<int>(rng_.next15()); };
    auto system = [&](int i) -> star_system_info& { return world_.get<star_system_info>(in_file_order[i]); };
    auto give_name = [&](int i, std::size_t name) { system(i).name = second_names_[name]; };

    // The Athdalde's homeworld moves.
    if (now - vars["c2.moved"] > 2000) {
        vars["c2.moved"] = now;
        int from = -1;
        for (int i = 0; i < count; ++i)
            if (system(i).race == 9 && system(i).trailer[3] == 0)
                from = i;
        if (from != -1) {
            int best = 16000, to = -1;
            for (int tries = 1; tries < 0x14; ++tries) {
                int pick = random() % count;
                const auto& s = system(pick);
                if (s.race == 9 || s.race == 13 || s.race == 11 || s.race == 1 || s.trailer[5] == 2)
                    pick = -1;
                if (pick == 0x2f)
                    pick = -1;
                if (pick == -1)
                    continue;
                using fm = flight::flight_math;
                const auto& f = system(from);
                const auto yz = fm::distance(static_cast<std::int16_t>(s.y - f.y), static_cast<std::int16_t>(s.z - f.z));
                const auto d = static_cast<std::int16_t>(
                    fm::distance(static_cast<std::int16_t>(s.x - f.x), static_cast<std::int16_t>(yz)));
                if (d < best) {
                    to = pick;
                    best = d;
                }
            }
            if (to != -1) {
                auto& old = system(from);
                old.race = 0;
                old.trailer[5] = 0xFF;
                old.trailer[3] = 2;
                give_name(from, 2);
                if (auto* deposits = world_.try_get<system_deposits>(in_file_order[to]))
                    deposits->slots.fill(0xFF);
                auto& s = system(to);
                s.race = 9;
                s.header_fields[0] = 0;
                s.trailer[5] = 2;
                s.trailer[3] = 0;
                give_name(to, 3);
            }
        }
    }

    // The Broodmasters or the Dacians settle again.
    int settler = -1;
    if (live_worlds(2) != 0)
        settler = 2;
    if (live_worlds(2) < live_worlds(0xc))
        settler = 0xc;
    if (settler == -1)
        return;
    int target = static_cast<int>(vars["c2.target"]) - 1; // (-1: none)
    if (target == -1) {
        for (int i = 0; i < count; ++i) {
            const int pick = random() % count;
            if (system(pick).trailer[3] == 1 && system(pick).race != settler) {
                target = pick;
                vars["c2.target_time"] = now;
            }
        }
    }
    if (now - vars["c2.target_time"] > 0x640 && target != -1) {
        auto& s = system(target);
        if (s.trailer[3] == 1 && s.race != settler) {
            s.race = static_cast<std::uint8_t>(settler);
            s.trailer[5] = 1;
            s.trailer[3] = 0;
            give_name(target, settler == 2 ? 4 : 5);
        }
        target = -1;
    }
    vars["c2.target"] = target + 1;

    // Once a group of the other races has no world left, the settler (if it is not at its highest
    // standing) settles a world of its own some time later.
    if (static_cast<std::int8_t>(bytes.get(race_record(settler, 1))) < 0x18 && vars["c2.group"] == 0) {
        int group = 0;
        if (live_worlds(0xd) + live_worlds(3) + live_worlds(8) == 0)
            group = 2;
        if (live_worlds(0x11) + live_worlds(0xf) + live_worlds(10) == 0)
            group = 1;
        if (live_worlds(0xd) + live_worlds(3) + live_worlds(8) == 0 &&
            live_worlds(0x11) + live_worlds(0xf) + live_worlds(10) == 0)
            group = 0;
        if (group != 0) {
            vars["c2.group"] = group;
            vars["c2.group_time"] = now;
        }
    }
    if (now - vars["c2.group_time"] >= 0x5dd && vars["c2.group"] != 0) {
        // (When the first settling has just used the target up, the original writes the world
        // "before the first one" in its table, over the program's own variables, and stops the
        // cluster's events for good; here nothing is settled then.)
        if (target != -1) {
            auto& s = system(target);
            s.race = static_cast<std::uint8_t>(settler);
            s.trailer[5] = 1;
            s.trailer[3] = 0;
            give_name(target, settler == 2 ? 6 : 7);
        }
        vars["c2.group"] = 0;
    }
}

// Hyperspeed's third cluster: the Athdalde's homeworld moves, as in the second cluster (here
// leaving out the races 9, 20 and 1 as places to move to), the Automata (race 10, once the score is high) and
// the Vorc (race 24, once the Vorc are known) settle a new world each some time after the last.
void lightspeed_game::third_cluster_events() {
    auto& vars = world_.get<variables>(ensure_player(world_)).values;
    const auto in_file_order = systems_in_file_order(world_);
    const int count = static_cast<int>(in_file_order.size());
    if (count == 0 || third_names_.size() < 4)
        return;
    const std::int64_t now = vars["score.total"];
    const auto random = [this] { return static_cast<int>(rng_.next15()); };
    auto system = [&](int i) -> star_system_info& { return world_.get<star_system_info>(in_file_order[static_cast<std::size_t>(i)]); };
    auto excluded = [&](const star_system_info& s, int race) {
        return s.race == race || s.race == 0x14 || s.race == 1 || s.trailer[5] == 2;
    };

    if (now - vars["c3.moved"] > 4000) {
        vars["c3.moved"] = now;
        int from = -1;
        for (int i = 0; i < count; ++i)
            if (system(i).race == 9 && system(i).trailer[3] == 0)
                from = i;
        if (from != -1) {
            int best = 16000, to = -1;
            for (int tries = 1; tries < 0x14; ++tries) {
                const int pick = random() % count;
                const auto& s = system(pick);
                if (excluded(s, 9))
                    continue;
                using fm = flight::flight_math;
                const auto& f = system(from);
                const auto yz = fm::distance(static_cast<std::int16_t>(s.y - f.y), static_cast<std::int16_t>(s.z - f.z));
                const auto d = static_cast<std::int16_t>(
                    fm::distance(static_cast<std::int16_t>(s.x - f.x), static_cast<std::int16_t>(yz)));
                if (d < best) {
                    to = pick;
                    best = d;
                }
            }
            if (to != -1) {
                auto& old = system(from);
                old.race = 0;
                old.trailer[5] = 0xFF;
                old.trailer[3] = 2;
                old.name = third_names_[0];
                if (auto* deposits = world_.try_get<system_deposits>(in_file_order[static_cast<std::size_t>(to)]))
                    deposits->slots.fill(0xFF);
                auto& s = system(to);
                s.race = 9;
                s.header_fields[0] = 0;
                s.trailer[5] = 2;
                s.trailer[3] = 0;
                s.name = third_names_[1];
            }
        }
    }

    // A colony of the Automata (race 10) or of the Vorc (race 24): a world picked at random (the
    // first of nineteen tries that is not already theirs, a home or the player's) is settled.
    race_bytes bytes(vars);
    struct colony { int race; bool ready; const char* timer; std::size_t name; bool fresh_symbol; };
    const bool automata_ready = live_worlds(10) != 0 && now >= 20000; // (the banked score, here the whole)
    const bool vorc_ready = live_worlds(0x18) != 0 && bytes.get(0x0 + 0x28B) != 0;
    for (const colony& c : {colony{10, automata_ready, "c3.automata", 2, false}, {0x18, vorc_ready, "c3.vorc", 3, true}}) {
        if (!c.ready || now - vars[c.timer] <= 4000)
            continue;
        vars[c.timer] = now;
        int picked = -1;
        for (int tries = 1; tries < 0x14 && picked == -1; ++tries) {
            const int pick = random() % count;
            if (!excluded(system(pick), c.race))
                picked = pick;
        }
        if (picked == -1)
            continue;
        auto& s = system(picked);
        s.race = static_cast<std::uint8_t>(c.race);
        s.trailer[5] = 1;
        if (c.fresh_symbol) {
            if (s.header_fields[0] == 0xC || s.header_fields[0] == 0)
                s.header_fields[0] = static_cast<std::uint8_t>(random() % 0xB + 1);
        } else {
            s.header_fields[0] = 0xC;
        }
        s.trailer[3] = 0;
        s.name = third_names_[c.name];
    }
}

// Hyperspeed's fourth cluster: what the conversations ordered is carried out as time passes: the
// first world of a race that is not taken is taken (its name becomes "FORMER " and what it was) when a
// flag of the races' records says so.
void lightspeed_game::fourth_cluster_events() {
    auto& vars = world_.get<variables>(ensure_player(world_)).values;
    race_bytes bytes(vars);
    const auto in_file_order = systems_in_file_order(world_);
    auto seize = [&](int race, int kind) {
        for (const auto e : in_file_order) {
            auto& s = world_.get<star_system_info>(e);
            if (s.race != race || s.trailer[3] != 0 || (kind != 0 && s.trailer[5] != kind))
                continue;
            mark_taken(s, world_.try_get<system_state>(e), former_text_, "");
            if (!race_symbols_.empty())
                s.header_fields[2] = race_symbols_[0];
            return;
        }
    };
    if (bytes.get(0x0 + 0x2E7) != 0)
        seize(0x1B, 0);
    if (bytes.get(0x0 + 0x2E5) != 0)
        seize(0x1D, 1);
    if (bytes.get(0x0 + 0x2E6) != 0)
        seize(0x1E, 2);
    for (const unsigned at : {0x2E5u, 0x2E6u, 0x2E7u})
        bytes.set(0x0 + at, 0);
}

// What Hyperspeed does when a journey ends at a system: a ship carrying the trajans leaves them at a
// taken or empty world (at the named world of the fourth cluster), which becomes theirs; and the races'
// records note that the ship has come to the world they asked it to.
void lightspeed_game::arrival_events(entt::entity system) {
    if (!world_.valid(system) || !world_.all_of<star_system_info>(system) || trajan_names_.size() < 3)
        return;
    auto& vars = world_.get<variables>(ensure_player(world_)).values;
    race_bytes bytes(vars);
    auto& s = world_.get<star_system_info>(system);
    constexpr unsigned base = 0x0;
    if (bytes.get(base + 0x26E) != 0) {
        const bool here = current_cluster_ == 4 ? s.name == trajan_names_[0] : (s.trailer[3] != 0 || s.race == 0);
        if (here) {
            if (current_cluster_ == 3) {
                s.name = trajan_names_[1];
                s.trailer[5] = 1;
            } else {
                s.name = trajan_names_[2];
                s.trailer[5] = 2;
            }
            if (s.header_fields[0] == 0 || s.header_fields[0] == 0xC)
                s.header_fields[0] = 0xF;
            s.race = 0x17;
            if (race_symbols_.size() > 0x17)
                s.header_fields[2] = race_symbols_[0x17];
            s.trailer[4] = 2;
            s.trailer[3] = 0;
            bytes.set(base + 0x26E, 0);
            bytes.add(base + 0x262, -3);
        }
    }
    // The world a race asked for: its record notes the arrival.
    if (bytes.get(base + 0x254) != 0) {
        const int wanted = bytes.get(base + 0x252);
        const int race_here = s.trailer[3] == 0 ? s.race : 0;
        bool there = false;
        if (current_cluster_ == 3)
            there = s.trailer[5] == 2 && race_here == wanted;
        else if (current_cluster_ == 4)
            there = s.header_fields[1] == wanted;
        if (there)
            bytes.set(base + 0x253, 1);
    }
}

void lightspeed_game::visit_home() {
    const auto player = ensure_player(world_);
    auto& cargo = world_.get<trade::ship_cargo>(player);
    cargo.fuel = trade::full_fuel;
    cargo.missiles = trade::full_missiles;
    world_.get_or_emplace<survey::mining_hold>(player).pods = survey::starting_pods;
    auto& vars = world_.get<variables>(player).values;
    player_ship_.armour() = static_cast<std::int16_t>(
        player_ship_.armour() + std::min<std::int64_t>(vars["time.since_home"] / 50, 15));
    vars["time.since_home"] = 0;
}

// The star chart over a fight (Navigate): S there is the spindrive and Alt and S the emergency one,
// each refused for the reasons the original gives; the destination chosen is the ship's.
namespace {
class handoff_screen final : public ui::screen {
public:
    ui::screen_action update(ui::screen_context&) override { return ui::screen_action::pop(); }
    void draw(ui::screen_context&) override {}
};
} // namespace

screens::combat_screen::assets::navigation lightspeed_game::navigate_from_fight(
    const combat::ship_systems& ship, bool fighting) {
    auto go = std::make_shared<int>(0);
    auto chart = make_chart();
    auto* map = static_cast<screens::starmap_screen*>(chart.get());
    const auto asking = [this, ship, fighting, go](bool emergency) {
        return [this, ship, fighting, go, emergency](entt::entity to, std::string& refusal)
                   -> std::unique_ptr<ui::screen> {
            journey_.to = to;
            auto why = emergency_refusal(ship);
            if (why.empty() && !emergency && fighting)
                why = travel_words(14);
            if (!why.empty()) {
                refusal = why;
                return nullptr;
            }
            *go = emergency ? 2 : 1;
            return std::make_unique<handoff_screen>();
        };
    };
    map->set_travel(asking(false));
    map->set_emergency(asking(true));
    map->set_close_when([go] { return *go != 0; });
    return {std::move(chart), go};
}

bool lightspeed_game::bring_pod_home() {
    const auto player = ensure_player(world_);
    entt::entity home = entt::null;
    for (const auto e : world_.view<star_system_info>())
        if (world_.get<star_system_info>(e).race == 1)
            home = e;
    if (home == entt::null)
        return false;
    // A new Trailblazer waits at the home base; the pod's trip costs two thousand days.
    player_ship_ = new_ship_;
    auto& goods = world_.get<trade::ship_cargo>(player);
    goods.goods.components = starting_goods_.components;
    world_.get<location>(player).system = home;
    world_.get<variables>(player).values["score.total"] += 2000;
    visit_home();
    player_ship_.armour() = combat::ship_systems::new_ship_armour;
    return true;
}

std::string lightspeed_game::travel_words(std::size_t index) const {
    return index < travel_text_.size() ? travel_text_[index] : std::string();
}

// The game is won when the hold has each of the four resources up to the cluster's goal (5 in the
// first cluster, 10 in the second) and a colony site, a deposit of the fifth kind, has been mined.
bool lightspeed_game::expedition_complete() const {
    if (build_id_.starts_with("hyperspeed")) {
        // Hyperspeed ends the game at the colony's site once the congratulation page has been read.
        bool read = false;
        for (const auto p : world_.view<variables>())
            read = read || world_.get<variables>(p).get("status.congratulated") != 0;
        if (!read)
            return false;
        for (const auto e : world_.view<system_deposits>())
            for (const auto slot : world_.get<system_deposits>(e).slots)
                if (slot == 0x14)
                    return true;
        return false;
    }
    const int goal = current_cluster_ == 2 ? 10 : 5;
    bool site = false;
    for (const auto e : world_.view<system_deposits>())
        for (const auto slot : world_.get<system_deposits>(e).slots)
            site = site || slot == 0x14;
    if (!site)
        return false;
    bool enough = false;
    for (const auto e : world_.view<trade::ship_cargo>()) {
        enough = true;
        for (const auto r : world_.get<trade::ship_cargo>(e).goods.resources)
            enough = enough && r >= goal;
    }
    return enough;
}

/// Fills the variables a conversation asks the world for: `systems.free.A+B` counts the cluster's
/// systems owned by race A or B whose contact flag is still clear.
void lightspeed_game::fill_world_inputs(const dialog::conversation& conversation,
                                        std::map<std::string, std::int64_t>& vars) {
    constexpr std::string_view prefix = "systems.free.";
    int drawn = -1;
    for (const auto& name : conversation.world_inputs) {
        if (name == "ship.away") {
            // Whether the ship is anywhere but the home base (the first system of the cluster): the
            // original compares the system it is at with the base's.
            vars[name] = 0;
            for (const auto p : world_.view<player_tag, location>()) {
                const auto at = world_.get<location>(p).system;
                if (at != entt::null && world_.all_of<star_system_info>(at) && world_.get<star_system_info>(at).index != 0)
                    vars[name] = 1;
            }
            continue;
        }
        if (name.starts_with("rand.")) {
            // A number from the original's random generator, taken modulo the one named (its routines
            // choose a first node by `rand() % n`).
            // (One draw per conversation, however many moduli its rules ask for: the original draws once.)
            if (drawn < 0)
                drawn = static_cast<int>(rng_.next15());
            const int n = std::max(1, std::atoi(name.c_str() + 5));
            vars[name] = drawn % n;
            continue;
        }
        if (name == "score.gain") {
            // How far the player's score has moved on since the last conversation.
            vars[name] = vars["score.total"] - vars["score.last"];
            continue;
        }
        if (name == "system.row") {
            // The row of the system the ship is at (the byte in its header that indexes its state).
            vars[name] = 0;
            for (const auto p : world_.view<player_tag, location>()) {
                const auto at = world_.get<location>(p).system;
                if (at != entt::null && world_.all_of<star_system_info>(at))
                    vars[name] = world_.get<star_system_info>(at).header_fields[1];
            }
            continue;
        }
        if (name == "ship.parts") {
            // How many of the ship's armour and engine parts are carried and not fitted (the original counts
            // the third table's twelve and the fifth's thirteen places, the latter running past its seven).
            std::int64_t count = 0;
            for (std::size_t i = 0; i < 12; ++i)
                if (player_ship_.raw[66 + i] != 0 && player_ship_.raw[66 + 26 + i] == 0)
                    ++count;
            for (std::size_t i = 0; i < 13; ++i) {
                const auto present = 146 + i < player_ship_.raw.size() ? player_ship_.raw[146 + i] : 0;
                const auto fitted = 160 + i < player_ship_.raw.size() ? player_ship_.raw[160 + i] : 0;
                if (present != 0 && fitted == 0)
                    ++count;
            }
            vars[name] = count;
            continue;
        }
        if (name == "system.home") {
            // Which of the zeveult home worlds the ship is at (1 to 3), or none (0).
            vars[name] = 0;
            for (const auto p : world_.view<player_tag, location>()) {
                const auto at = world_.get<location>(p).system;
                if (at == entt::null || !world_.all_of<star_system_info>(at))
                    continue;
                std::string text = world_.get<star_system_info>(at).name;
                for (auto& ch : text)
                    ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
                for (int k = 1; k <= 3; ++k)
                    if (text == "ZEVEULT HOME " + std::to_string(k))
                        vars[name] = k;
            }
            continue;
        }
        if (name == "ship.kept" || name == "ship.cleared") {
            // What the ship carries that is not fitted, with its spares: the original counts, in each of five
            // tables (of 10, 12, 13, 13 and 7 items), a present byte whose fitted byte is clear, and adds the
            // spares' words. Taking the parts off for a refit (a conversation does) clears the third and fifth
            // tables and four of the spares; `ship.cleared` is what that takes away, `ship.kept` the rest.
            struct table {
                std::size_t at, fitted_at, count;
                bool cleared;
            };
            constexpr table tables[] = {{0, 20, 10, false}, {30, 24, 12, false}, {66, 26, 13, true},
                                        {106, 26, 13, false}, {146, 14, 7, true}};
            const bool want_cleared = name == "ship.cleared";
            std::int64_t count = 0;
            for (const auto& t : tables)
                if (t.cleared == want_cleared)
                    for (std::size_t i = 0; i < t.count; ++i)
                        if (player_ship_.raw[t.at + i] != 0 && player_ship_.raw[t.at + t.fitted_at + i] == 0)
                            ++count;
            for (std::size_t k = 0; k < player_ship_.spares.size(); ++k) {
                const bool cleared = k == 3 || k == 8 || k == 14 || k == 25;
                if (cleared == want_cleared)
                    count += player_ship_.spares[k];
            }
            vars[name] = count;
            continue;
        }
        if (!name.starts_with(prefix))
            continue;
        std::vector<int> races;
        std::stringstream parts(name.substr(prefix.size()));
        for (std::string part; std::getline(parts, part, '+');)
            races.push_back(std::stoi(part));
        std::int64_t count = 0;
        for (auto e : world_.view<star_system_info>()) {
            const auto& s = world_.get<star_system_info>(e);
            if (s.trailer[3] == 0 && std::find(races.begin(), races.end(), s.race) != races.end())
                ++count;
        }
        vars[name] = count;
    }
}

// The original's translator display for a race: the terrain picture its system's record names, the
// race's animation over it, the buttons' sprites and the two fonts.
std::optional<screens::conversation_screen::translator> lightspeed_game::make_translator(int key, int kind) {
    const auto scene = talk_scenes_.find(key);
    if (scene == talk_scenes_.end() || scene->second.empty())
        return std::nullopt;
    const auto* terrain = strings_.find("terrain.picture." + std::to_string(2 * kind + 1));
    if (!terrain)
        return std::nullopt;
    if (!talk_view_) {
        auto fonts_bytes = files_->read("aliens.fnt");
        auto buttons_bytes = files_->read("buttons.pic");
        if (!fonts_bytes || !buttons_bytes)
            return std::nullopt;
        auto fonts = formats::parse_fnt(*fonts_bytes);
        auto buttons = formats::load_pic_image(*buttons_bytes);
        if (!fonts || fonts->size() < 4 || !buttons)
            return std::nullopt;
        screens::conversation_screen::translator t;
        t.buttons = std::make_shared<const content::image>(std::move(*buttons));
        talk_fonts_ = std::move(*fonts);
        t.text_font = talk_fonts_[0];
        t.label_font = message_font_;
        t.regions = talk_regions_, t.places = talk_places_, t.classes = talk_classes_, t.navigation = talk_navigation_;
        if (t.regions.size() < 154 || t.classes.size() < 20 || t.navigation.size() < 840)
            return std::nullopt;
        talk_view_ = std::move(t);
    }
    auto pic_bytes = files_->read(*terrain);
    auto pan_bytes = files_->read(scene->second);
    if (!pic_bytes || !pan_bytes)
        return std::nullopt;
    auto pic = formats::load_pic_image(*pic_bytes);
    auto pan = formats::parse_pan(*pan_bytes);
    if (!pic || !pan)
        return std::nullopt;
    auto t = *talk_view_;
    const auto font_at = talk_font_.find(key);
    t.text_font = talk_fonts_[std::min<std::size_t>(static_cast<std::size_t>(std::max(font_at == talk_font_.end() ? key % 100 - 2 : font_at->second, 0)), talk_fonts_.size() - 1)];
    t.backdrop = std::make_shared<const content::image>(std::move(*pic));
    t.pan = std::make_shared<const formats::pan_file>(std::move(*pan));
    return t;
}

std::unique_ptr<ui::screen> lightspeed_game::make_conversation(int race, int kind) {
    const int key = current_cluster_ * 100 + race;
    auto it = conversations_.find(key);
    auto bin = dialog_files_.find(key);
    if (it == conversations_.end() || bin == dialog_files_.end())
        return nullptr;
    const auto player = ensure_player(world_);
    if (race == 5) {
        // The Fel count a contact when the score has moved on by more than 50 since the last
        // time they were talked to (the score of that time is kept).
        auto& v = world_.get<variables>(player).values;
        if (v["score.total"] - v["fel.last_contact"] > 0x32) {
            race_bytes(v).add(race_record(5, 6), 1);
            v["fel.last_contact"] = v["score.total"];
        }
    }
    race_bytes standings(world_.get<variables>(player).values);
    // (The original does it as a conversation's screen opens, for each of its races: Hyperspeed's are 29.)
    clamp_standings(standings, build_id_.starts_with("hyperspeed") ? 30 : 18);
    fill_world_inputs(*it->second, world_.get<variables>(player).values);
    auto talk = std::make_unique<screens::conversation_screen>(
        it->second, bin->second, world_.get<variables>(player).values,
        screens::race_name(strings_, race),
        [this, race](const std::string& action,
                     std::map<std::string, std::int64_t>& vars) -> std::unique_ptr<ui::screen> {
            // The races take stock of what the ship has done to them (the first cluster's: their
            // standing, and the stage each conversation is at; for the Fel, signed or enough
            // contacts to be ready to sign).
            if (action == "race_events" && build_id_.starts_with("hyperspeed")) {
                hyperspeed_race_events(vars);
                return nullptr;
            }
            if (action == "update_treaty:fel" || action == "race_events") {
                if (current_cluster_ == 1) {
                    race_bytes bytes(vars);
                    settle_first_cluster(bytes);
                }
                return nullptr;
            }
            if (action == "pick_named_race") {
                pick_named_race(vars);
                return nullptr;
            }
            if (action == "mark_score") {
                vars["score.last"] = vars["score.total"];
                return nullptr;
            }
            if (action.starts_with("trade"))
                return make_trade(race);
            return nullptr;
        });
    if (current_cluster_ == 2) {
        // What the "%s" of a second-cluster conversation stands for: the words the original sets
        // into the text as the node is called.
        const auto word = [](const std::vector<std::string>& words, std::size_t i) {
            return i < words.size() ? words[i] : std::string();
        };
        if (race == 9) {
            // (The nodes that speak of the race the Athdalde named.)
            talk->set_insert([this, player](int node) {
                if (node != 1 && node != 9)
                    return std::string();
                const auto& v = world_.get<variables>(player).values;
                const auto at = v.find("named_race");
                return screens::race_name(strings_, (at == v.end() ? 0 : static_cast<int>(at->second)) + 2);
            });
        } else if (race == 2) {
            // The Broodmasters' end of an alliance: the word set by their standing with the ship.
            talk->set_insert([this, player, word](int node) {
                if (node != 9)
                    return std::string();
                race_bytes bytes(world_.get<variables>(player).values);
                const int kind = bytes.get(race_record(2, 0));
                return kind == 1 ? word(talk_words_, 0) : kind == 2 ? word(talk_words_, 1) : std::string();
            });
        } else if (race == 3) {
            // The Cicisbeo's word of the race the ship has been in touch with (the Halicot, else the Monad).
            talk->set_insert([this, player, word](int node) {
                if (node != 15)
                    return std::string();
                race_bytes bytes(world_.get<variables>(player).values);
                return bytes.get(race_record(3, 7)) != 0   ? word(cicis_words_, 1)
                       : bytes.get(race_record(3, 10)) != 0 ? word(cicis_words_, 0)
                                                           : std::string();
            });
        } else if (race == 12) {
            // The number of worlds the Broodmasters hold above the Dacians.
            talk->set_insert([this](int node) {
                return node == 10 ? std::to_string(live_worlds(2) - live_worlds(12)) : std::string();
            });
        } else if (race == 13) {
            // The Dignee take a title as the talk begins (the homeworld's ruler is always the
            // Potentate Supreme), and name a world.
            int row = 0; // the header byte of the system the ship is at
            for (const auto p : world_.view<player_tag, location>()) {
                const auto at = world_.get<location>(p).system;
                if (at != entt::null && world_.all_of<star_system_info>(at))
                    row = world_.get<star_system_info>(at).header_fields[1];
            }
            std::string title;
            if (row == 0x16)
                title = word(dignee_titles_, 0);
            else
                title = word(dignee_titles_, 1 + static_cast<std::size_t>(rng_.next15()) % 3);
            talk->set_insert([title, world = word(dignee_world_, 0)](int node) {
                return node == 13 ? world : (node <= 7 || node == 10) ? title : std::string();
            });
        }
    }
    // Each race has its own tune (the effect numbered 28 plus the race's number), and the first
    // effect stops it when the conversation is left.
    constexpr int race_tune_base = 28, stop_tune = 1;
    talk->set_tunes(race_tune_base + race, stop_tune);
    if (auto translator = make_translator(key, kind)) {
        // (Eight of Hyperspeed's conversations never set the flag the original reads, and the port gives them none: they always
        // offer FIGHT.)
        static constexpr int no_flag[] = {202, 216, 218, 310, 315, 316, 319, 324};
        const bool flagless = build_id_.starts_with("hyperspeed") &&
                              std::find(std::begin(no_flag), std::end(no_flag), key) != std::end(no_flag);
        if (!flagless)
            translator->fight_flag = treaty_variable(static_cast<std::size_t>(race - 2));
        translator->centred = race == 13 || race == 28;
        talk->set_translator(std::move(*translator), kind);
    }
    return talk;
}

std::unique_ptr<ui::screen> lightspeed_game::make_trade(int race) {
    // A race's price row is indexed by its number less 2 (the first alien race is number 2).
    const int row = race - 2;
    if (row < 0 || static_cast<std::size_t>(row) >= prices_.size())
        return nullptr;
    const auto& prices = prices_[static_cast<std::size_t>(row)];
    const bool trades =
        std::any_of(prices.sells.begin(), prices.sells.end(), [](auto p) { return p != 0; }) ||
        std::any_of(prices.buys.begin(), prices.buys.end(), [](auto p) { return p != 0; });
    if (!trades)
        return nullptr;
    const auto player = ensure_player(world_);
    if (!world_.all_of<trade::ship_cargo>(player))
        world_.emplace<trade::ship_cargo>(player,
                                          trade::ship_cargo{starting_goods_, trade::full_fuel});
    const auto on_deal = [this](const trade::deal&) {
        auto& vars = world_.get<variables>(ensure_player(world_)).values;
        ++vars["trade.deals"];
    };
    // The original's page when the program has it; otherwise the slice's own.
    if (trade_ui_) {
        if (!trade_page_)
            trade_page_ = std::make_shared<const screens::trade_page>(*trade_ui_);
        // The races the ship has traded with (the original marks a race as it opens the page).
        auto& met = world_.get<variables>(player).values;
        met["trade.met." + std::to_string(row)] = 1;
        auto known = [this, player]() {
            std::vector<screens::original_trade_screen::known_race> out;
            const auto& vars = world_.get<variables>(player).values;
            for (std::size_t i = 0; i < prices_.size(); ++i) {
                const auto at = vars.find("trade.met." + std::to_string(i));
                if (at != vars.end() && at->second != 0)
                    out.push_back({static_cast<int>(i), screens::race_name(strings_, static_cast<int>(i) + 2), prices_[i]});
            }
            return out;
        };
        std::function<std::unique_ptr<ui::screen>()> engine;
        if (engine_ui_)
            engine = [this, player]() -> std::unique_ptr<ui::screen> {
                if (!engine_room_)
                    engine_room_ = std::make_shared<const screens::engine_room>(*engine_ui_);
                // The components the ship carries are the spares in the engine room: what the table holds
                // goes in, and what is fitted or taken off comes back out.
                auto& cargo = world_.get<trade::ship_cargo>(player);
                for (std::size_t item = 0; item < cargo.goods.components.size(); ++item)
                    player_ship_.spares[spare_cell_[item]] = cargo.goods.components[item];
                return std::make_unique<screens::engine_room_screen>(engine_room_, player_ship_, [this, player] {
                    auto& cargo = world_.get<trade::ship_cargo>(player);
                    for (std::size_t item = 0; item < cargo.goods.components.size(); ++item)
                        cargo.goods.components[item] = player_ship_.spares[spare_cell_[item]];
                });
            };
        return std::make_unique<screens::original_trade_screen>(
            trade_page_, screens::race_name(strings_, race), prices, world_.get<trade::ship_cargo>(player), on_deal,
            known, row, engine);
    }
    return std::make_unique<screens::trade_screen>(
        strings_, screens::race_name(strings_, race), prices, world_.get<trade::ship_cargo>(player), on_deal);
}

// The saved games the dialog lists: the names (as the file's own), newest first, at most forty.
// A saved game of the original (a *.SAV file in the same folder) is listed and read as well.
std::vector<std::string> lightspeed_game::saved_names() const {
    namespace fs = std::filesystem;
    auto lower = [](std::string text) {
        for (auto& c : text)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return text;
    };
    std::vector<std::pair<fs::file_time_type, std::string>> found;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(save_dir_, ec)) {
        const auto ext = lower(entry.path().extension().string());
        if (entry.is_regular_file(ec) && (ext == ".json" || ext == ".sav")) {
            const auto stem = entry.path().stem().string();
            const bool listed = std::ranges::any_of(
                found, [&](const auto& f) { return lower(f.second) == lower(stem); });
            if (!listed)
                found.emplace_back(entry.last_write_time(ec), stem);
        }
    }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::vector<std::string> names;
    for (const auto& [when, name] : found)
        if (names.size() < 40)
            names.push_back(name);
    return names;
}

// The file a name is read from: this game's own save, else a saved game of the original.
std::filesystem::path lightspeed_game::save_file_named(const std::string& name) const {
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
        if (ext == ".sav")
            original = entry.path();
    }
    if (!original.empty())
        return original;
    return save_dir_ / (lower(name) + ".json");
}

core::result<void> lightspeed_game::save_game() { return save_to(save_path()); }

core::result<void> lightspeed_game::save_to(const std::filesystem::path& file) {
    save::save_header header;
    header.game = build_id_;
    header.tick = ticks_;
    auto doc = save::write_save(world_, serializers_, header);
    doc["cluster"] = current_cluster_;
    // The ship: its fittings and damage, where it is between systems, and the system it left.
    {
        const auto in_file_order = systems_in_file_order(world_);
        int from = -1;
        for (std::size_t i = 0; i < in_file_order.size(); ++i)
            if (in_file_order[i] == journey_from_)
                from = static_cast<int>(i);
        nlohmann::json ship;
        ship["raw"] = std::vector<int>(player_ship_.raw.begin(), player_ship_.raw.end());
        ship["kinds"] = std::vector<int>(player_ship_.kind_counts.begin(), player_ship_.kind_counts.end());
        ship["spares"] = std::vector<int>(player_ship_.spares.begin(), player_ship_.spares.end());
        ship["flash"] = std::vector<int>(player_ship_.flash.begin(), player_ship_.flash.end());
        ship["space"] = std::vector<int>(space_position_.begin(), space_position_.end());
        ship["adrift"] = ship_adrift_;
        ship["from"] = from;
        doc["ship"] = std::move(ship);
    }
    std::error_code ec;
    std::filesystem::create_directories(save_dir_, ec);
    std::ofstream out(file, std::ios::binary);
    out << save::to_text(doc);
    if (!out)
        return fail(errc::io, "cannot write " + file.string());
    return {};
}

// The engine room's slots as a new game of the first game has them (16 bytes a slot: the slot's place on
// the panel and what sits there), in the five blocks of the saved game, as hexadecimal.
constexpr const char* new_game_slots[5] = {
        "140009002a001e001300ac53c4530500540009006a001e001300aa53c2530500"
        "340052004a0065001300ab53c35305001900200026002c002d00af53c7530200"
        "5900200066002c002d00ad53c55302003900410046004d002d00ae53c6530200"
        "17002d00270037001800b253ca53070057002d00670037001800b053c8530700"
        "3700350047003f001800b153c95307002800300036003e003800b453cc530600"
        "4800300056003e003900b353cb530600300029004e0032000900b553cd530400",
        "9c000900b2001d001300d953f35305009c003900b2004d001300d853f2530500"
        "f000090006011d001300d653f0530500f000390006014d001300d753f1530500"
        "ba000a00c4001e001c00d153eb530300de000a00e8001e001c00ce53e8530300"
        "ba003a00c4004e001c00d053ea530300de003a00e8004e001c00cf53e9530300"
        "b8002000c6002c003800d553ef530600b8002d00c6003a003900d453ee530600"
        "dc002000ea002c003900d253ec530600dc002d00ea003a003800d353ed530600"
        "c6002500dc0033000e00da53f4530800",
        "290080005500ad00060002541c54090046007100590083002500f65310540000"
        "4600a9005a00bb002500f853125400005a008d006c009f002500f75311540000"
        "2600a9003900bb002500f9531354000012008d0025009f002500fa5314540000"
        "26007100390083002500fb531554000039006c00460078002d00fc5316540200"
        "59007c00660088002d00fd53175402005900a4006600b0002d00fe5318540200"
        "3a00b5004600c0002d00ff53195402001900a5002600b1002d0000541a540200"
        "19007c00260088002d0001541b540200",
        "740067008200750039001e542c540600840067009200750038001f542d540600"
        "7400780093008200090020542e5404007b0084008b008e00180021542f540700"
        "7a0090008d00a20025002254305400007d00a3008a00af002d00235431540200"
        "7800b0008f00c5001300245432540500",
        "9e007900b1008b0025008f53a3530000f600790009018b0025008e53a2530000"
        "c4006100e3006b0009008c53a0530400c4009900e300a30009008d53a1530400"
        "be007900d1008b0029009453a8530100ca006d00dc00800029009553a9530100"
        "d6007900e8008b0029009253a6530100ca008400dd00980029009353a7530100"
        "b2007a00bd008a0016009153a5530700ea007a00f5008a0016009053a4530700"};

std::uint8_t hex_nibble(char c) { return static_cast<std::uint8_t>(c <= '9' ? c - '0' : c - 'a' + 10); }

/// The saved game's loose numbers the races' conversations read, by the address the original keeps them at (bytes, or
/// words with the low byte first).
struct loose_field {
    formats::original_save::field field;
    unsigned address;
    unsigned bytes;
};
constexpr loose_field loose_fields[] = {
    {formats::original_save::byte_a, 0x0, 1}, {formats::original_save::byte_b, 0x0, 1},
    {formats::original_save::byte_c, 0x0, 1}, {formats::original_save::byte_d, 0x0, 1},
    {formats::original_save::byte_e, 0x0, 1}, {formats::original_save::byte_f, 0x0, 1},
    {formats::original_save::stage, 0x0, 2},   {formats::original_save::unknown_e, 0x0, 2},
    {formats::original_save::unknown_f, 0x0, 2},
};

core::result<void> lightspeed_game::export_original_save(const std::filesystem::path& file) {
    using F = formats::original_save;
    if (std::filesystem::exists(file))
        return fail(errc::invalid, "a saved game of the original is not written over");
    const bool hs = build_id_.starts_with("hyperspeed");
    auto data = files_->read("clust" + std::to_string(current_cluster_) + ".bin");
    if (!data)
        return fail(errc::not_found, "no cluster to save");
    auto cluster = formats::parse_cluster(*data);
    if (!cluster)
        return std::unexpected(cluster.error());
    auto saved = formats::blank_sav(hs ? 3 : 1);
    saved.cluster = *cluster;
    const auto player = ensure_player(world_);
    const auto in_file_order = systems_in_file_order(world_);
    const auto where = world_.get<location>(player).system;
    std::size_t here = 0;
    for (std::size_t i = 0; i < in_file_order.size(); ++i)
        if (in_file_order[i] == where)
            here = i;
    saved.blocks[F::current_system].bytes[0] = static_cast<std::uint8_t>(here);
    saved.blocks[F::destination].bytes[0] = static_cast<std::uint8_t>(here);
    const auto& cargo = world_.get<trade::ship_cargo>(player);
    formats::set_sav_word(saved, F::fuel, 0, static_cast<std::uint16_t>(cargo.fuel));
    formats::set_sav_word(saved, F::missiles, 0, static_cast<std::uint16_t>(cargo.missiles));
    for (std::size_t r = 0; r < cargo.goods.resources.size(); ++r)
        formats::set_sav_word(saved, F::resource_counts, r, static_cast<std::uint16_t>(cargo.goods.resources[r]));
    auto& vars = world_.get<variables>(player).values;
    formats::set_sav_dword(saved, F::score, static_cast<std::uint32_t>(vars["score.total"]));
    for (std::size_t k = 0; k < player_ship_.spares.size(); ++k)
        formats::set_sav_word(saved, F::spares, k, static_cast<std::uint16_t>(player_ship_.spares[k]));
    for (std::size_t k = 0; k < player_ship_.kind_counts.size(); ++k)
        saved.blocks[F::kind_counts].bytes[k] = static_cast<std::uint8_t>(player_ship_.kind_counts[k]);
    race_bytes record_bytes(vars);
    const std::size_t race_count = hs ? 29 : 17;
    for (std::size_t r = 0; r < race_count; ++r)
        for (unsigned i = 0; i < 29; ++i)
            saved.blocks[F::race_records].bytes[r * 29 + i] =
                static_cast<std::uint8_t>(record_bytes.get(race_record(static_cast<int>(r) + 2, i)));
    for (std::size_t r = 0; r < race_count; ++r)   // (what the ship has done to each race since the counters were settled)
        for (unsigned i = 0; i < 23; ++i)
            saved.blocks[F::race_records_b].bytes[r * 23 + i] =
                static_cast<std::uint8_t>(record_bytes.get(race_counter(static_cast<int>(r) + 2, i)));
    for (std::size_t k = 0; k < player_ship_.flash.size(); ++k)
        formats::set_sav_word(saved, F::eight_words, k, static_cast<std::uint16_t>(player_ship_.flash[k]));
    for (std::size_t row = 0; row < prices_.size() && row < race_count; ++row) {
        auto& b = saved.blocks[F::prices].bytes;
        std::copy(prices_[row].sells.begin(), prices_[row].sells.end(), b.begin() + row * 46);
        std::copy(prices_[row].buys.begin(), prices_[row].buys.end(), b.begin() + row * 46 + 23);
    }
    // The ship, in the groups the original keeps it in (with the spare byte after the third and fourth).
    std::size_t at = 0;
    for (std::size_t g = F::ship_group_0; g <= F::ship_group_4; ++g) {
        auto& b = saved.blocks[g].bytes;
        for (auto& v : b)
            v = at < player_ship_.raw.size() ? player_ship_.raw[at++] : 0;
        if (g == F::ship_group_2 || g == F::ship_group_3)
            ++at;
    }
    {   // What a new game of the original holds in the blocks this game does not keep (the same for every cluster).
        const auto put = [&](F::field f, std::initializer_list<std::uint16_t> words) {
            std::size_t k = 0;
            for (const auto w : words)
                formats::set_sav_word(saved, f, k++, w);
        };
        put(F::engine_class, {3});
        put(F::stage, {16});
        put(F::unknown_e, {2});
        put(F::unknown_f, {3});
        put(F::triple, {0, 5, 10});
        put(F::last_system_state, {static_cast<std::uint16_t>(current_cluster_)});
        put(F::first_unknown, {static_cast<std::uint16_t>(space_position_[0])});
        put(F::second_unknown, {static_cast<std::uint16_t>(space_position_[1])});
        put(F::third_unknown, {static_cast<std::uint16_t>(space_position_[2])});
        for (const auto& l : loose_fields)   // (what the races' conversations have kept replaces the new game's)
            if (record_bytes.has(l.address))
                for (unsigned i = 0; i < l.bytes; ++i)
                    saved.blocks[l.field].bytes[i] = static_cast<std::uint8_t>(record_bytes.get(l.address + i));
        put(F::word_e, {0xFFFF});
        put(F::word_g, {0xFFFF});
        put(F::long_h, {0xFF9C, 0xFFFF});
        if (!hs) {
            for (std::size_t k = 0; k < 5; ++k) {
                auto& b = saved.blocks[F::hold_a + k].bytes;
                const char* text = new_game_slots[k];
                for (std::size_t i = 0; i < b.size(); ++i)
                    b[i] = static_cast<std::uint8_t>(hex_nibble(text[2 * i]) * 16 + hex_nibble(text[2 * i + 1]));
            }
        }
        if (hs) {
            put(F::hold_a, {5, 5, 5, 2, 2, 2, 7, 7, 7, 6, 6, 4});
            put(F::hold_b, {5, 5, 5, 5, 3, 3, 3, 3, 6, 6, 6, 6, 8});
            put(F::hold_c, {9, 0, 0, 0, 0, 0, 0, 2, 2, 2, 2, 2, 2});
            put(F::hold_d, {6, 6, 4, 7, 0, 2, 5});
            put(F::hold_e, {0, 0, 4, 4, 1, 1, 1, 1, 7, 7});
            const std::uint8_t more[10][4] = {{2, 1, 1, 4}, {0, 0, 0, 0}, {7, 6, 1, 0}, {0, 0, 0, 0}, {4, 3, 4, 2},
                                              {0, 0, 0, 0}, {2, 1, 1, 0}, {0, 0, 0, 0}, {2, 2, 2, 2}, {0, 0, 0, 0}};
            for (std::size_t k = 0; k < 10; ++k) {
                auto& b = saved.blocks[F::field_count + k].bytes;
                std::copy(more[k], more[k] + b.size(), b.begin());
            }
        }
    }
    auto bytes = formats::write_sav(saved);
    if (!bytes)
        return std::unexpected(bytes.error());
    std::ofstream out(file, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes->data()), static_cast<std::streamsize>(bytes->size()));
    if (!out)
        return fail(errc::io, "cannot write " + file.string());
    return {};
}

core::result<std::unique_ptr<ui::screen>>
lightspeed_game::import_original_save(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in)
        return fail(errc::not_found, "cannot read " + file.string());
    const core::byte_vector bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    auto saved = formats::parse_sav(bytes);
    if (!saved)
        return std::unexpected(saved.error());
    using F = formats::original_save;
    // Which cluster it is: the one whose systems have its names.
    int cluster_index = 0;
    for (const int candidate : {1, 2, 3, 4}) {
        auto data = files_->read("clust" + std::to_string(candidate) + ".bin");
        if (!data)
            continue;
        auto cluster = formats::parse_cluster(*data);
        if (cluster && cluster->systems.size() == saved->cluster.systems.size() &&
            std::equal(cluster->systems.begin(), cluster->systems.end(), saved->cluster.systems.begin(),
                       [](const auto& a, const auto& b) { return a.name == b.name; })) {
            cluster_index = candidate;
            break;
        }
    }
    if (cluster_index == 0)
        return fail(errc::invalid, "this saved game is of a cluster this game does not have");
    const auto here = saved->byte(F::current_system);
    if (here >= saved->cluster.systems.size())
        return fail(errc::bad_format, "saved game: the ship is at a system the cluster lacks");

    world_.clear();
    const auto systems = spawn_cluster(world_, saved->cluster);
    const auto player = ensure_player(world_, systems[here]);
    trade::ship_cargo cargo;
    cargo.fuel = saved->word(F::fuel);
    cargo.missiles = saved->word(F::missiles);
    for (std::size_t item = 0; item < cargo.goods.components.size(); ++item)
        cargo.goods.components[item] = static_cast<std::int16_t>(saved->word(F::spares, spare_cell_[item]));
    for (std::size_t r = 0; r < cargo.goods.resources.size(); ++r)
        cargo.goods.resources[r] = static_cast<std::int16_t>(saved->word(F::resource_counts, r));
    world_.emplace_or_replace<trade::ship_cargo>(player, cargo);
    auto& vars = world_.get<variables>(player).values;
    vars["score.total"] = saved->dword(F::score);
    vars["score.last"] = vars["score.total"];
    // The races' records: 29 bytes for each of races 2 to 18, which the races' conversations read
    // (the treaty is the eighth).
    race_bytes record_bytes(vars);
    start_races(record_bytes, saved->version == 3);
    const std::size_t race_count = saved->version == 3 ? 29 : 17; // (Hyperspeed has more races)
    for (std::size_t r = 0; r < race_count; ++r)
        for (unsigned i = 0; i < 29; ++i)
            record_bytes.set(race_record(static_cast<int>(r) + 2, i),
                             saved->byte(F::race_records, r * 29 + i));
    for (std::size_t r = 0; r < race_count; ++r) {
        const bool signed_ = saved->byte(F::race_records, r * 29 + 8) != 0;
        vars["treaty." + std::to_string(r + 2)] = signed_ ? 1 : 0;
        vars[treaty_variable(r)] = signed_ ? 1 : 0; // (the races' conversations read it so)
        // (Whether the race has been met is the byte two on, which a hostile ship's name needs.)
        char met[16];
        std::snprintf(met, sizeof met, "var.%x", 8 + 2 + 29 * static_cast<unsigned>(r));
        vars[met] = saved->byte(F::race_records, r * 29 + 10) != 0 ? 1 : 0;
    }

    for (std::size_t r = 0; r < race_count; ++r)
        for (unsigned i = 0; i < 23; ++i)
            record_bytes.set(race_counter(static_cast<int>(r) + 2, i), saved->byte(F::race_records_b, r * 23 + i));
    for (const auto& l : loose_fields)
        for (unsigned i = 0; i < l.bytes; ++i)
            record_bytes.set(l.address + i, saved->byte(l.field, i));
    // The ship, as the original keeps it.
    const auto ship = saved->ship_bytes();
    for (std::size_t k = 0; k < player_ship_.flash.size(); ++k)
        player_ship_.flash[k] = static_cast<std::int16_t>(saved->word(F::eight_words, k));
    std::copy(ship.begin(), ship.end(), player_ship_.raw.begin());
    for (std::size_t k = 0; k < player_ship_.kind_counts.size(); ++k)
        player_ship_.kind_counts[k] = saved->byte(F::kind_counts, k);
    for (std::size_t k = 0; k < player_ship_.spares.size(); ++k)
        player_ship_.spares[k] = static_cast<std::int16_t>(saved->word(F::spares, k));
    // What each race charges and pays.
    for (std::size_t row = 0; row < prices_.size() && row < race_count; ++row) {
        const auto& b = saved->blocks[F::prices].bytes;
        if (auto parsed = trade::price_row::from_bytes(
                std::span<const std::uint8_t>(b).subspan(row * 46, 46)))
            prices_[row] = *parsed;
    }
    current_cluster_ = cluster_index;
    ticks_ = 0;
    return make_chart();
}

core::result<std::unique_ptr<ui::screen>> lightspeed_game::load_game() { return load_from(save_path()); }

core::result<std::unique_ptr<ui::screen>> lightspeed_game::load_from(const std::filesystem::path& file) {
    if (auto ext = file.extension().string(); ext == ".SAV" || ext == ".sav")
        return import_original_save(file);
    std::ifstream in(file, std::ios::binary);
    if (!in)
        return fail(errc::not_found, "no saved game at " + file.string());
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    auto doc = save::parse_text(text);
    if (!doc)
        return std::unexpected(doc.error());
    entt::registry loaded;
    auto header = save::read_save(*doc, serializers_, loaded);
    if (!header)
        return std::unexpected(header.error());
    if (header->game != build_id_)
        return fail(errc::invalid, "this save is for " + header->game + ", not " + build_id_);
    world_ = std::move(loaded);
    current_cluster_ = doc->value("cluster", 1);
    ticks_ = header->tick;
    ship_adrift_ = false;
    journey_from_ = entt::null;
    if (const auto it = doc->find("ship"); it != doc->end() && it->is_object()) {
        auto fill = [&](const char* key, auto& out) {
            if (const auto f = it->find(key); f != it->end() && f->is_array() && f->size() == out.size())
                for (std::size_t i = 0; i < out.size(); ++i)
                    out[i] = static_cast<std::remove_reference_t<decltype(out[i])>>((*f)[i].template get<int>());
        };
        fill("raw", player_ship_.raw);
        fill("kinds", player_ship_.kind_counts);
        fill("spares", player_ship_.spares);
        fill("flash", player_ship_.flash);
        fill("space", space_position_);
        ship_adrift_ = it->value("adrift", false);
        const int from = it->value("from", -1);
        const auto in_file_order = systems_in_file_order(world_);
        if (from >= 0 && static_cast<std::size_t>(from) < in_file_order.size())
            journey_from_ = in_file_order[static_cast<std::size_t>(from)];
    }
    return make_chart();
}

} // namespace starspeed::games::lightspeed
