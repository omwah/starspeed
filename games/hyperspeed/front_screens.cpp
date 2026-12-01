#include "games/hyperspeed/front_screens.h"

#include "formats/original/cat.h"
#include "formats/original/fnt.h"
#include "formats/original/model.h"
#include "formats/original/packed.h"
#include "formats/original/pan.h"
#include "formats/original/pic.h"
#include "games/common/campaign/game_data_files.h"
#include "games/common/campaign/game_internal.h"
#include "games/common/campaign/program_content.h"
#include "games/common/hooks/game_data.h"
#include "games/common/screens/animation_screen.h"
#include "games/common/screens/credits_screen.h"
#include "games/common/screens/screens.h"
#include "games/common/screens/slide_screen.h"
#include "games/common/ui/quit_prompt.h"
#include "games/hyperspeed/briefing_screen.h"
#include "import/detect.h"

#include <filesystem>
#include <optional>

namespace starspeed::games::hyperspeed {

using core::errc;
using core::fail;

namespace {
/// The NUL-ended name at the start of a table row.
std::string name_of(const core::byte_vector& row) {
    std::string name;
    for (const auto c : row) {
        if (c == 0)
            break;
        name.push_back(static_cast<char>(c));
    }
    return name;
}
} // namespace

core::result<std::unique_ptr<front_screens>> front_screens::load(const vfs::vfs& files,
                                                                 common::campaign* campaign) {
    auto detected = import::detect_game(files);
    if (!detected)
        return std::unexpected(detected.error());
    if (detected->build->game != import::game_id::hyperspeed)
        return fail(errc::unsupported, "this is not Hyperspeed");

    std::unique_ptr<front_screens> g(new front_screens);
    g->files_ = &files;

    // (The campaign has read the program file already; without one it is read here.)
    std::optional<content::game_content> own;
    if (!campaign) {
        auto read = common::read_program_content(files, *detected);
        if (!read)
            return std::unexpected(read.error());
        own = std::move(*read);
    }
    const content::game_content* const content = campaign ? &campaign->program_content() : &*own;
    for (const char* id : {"intro.pictures", "intro.presents"})
        if (const auto it = content->blobs.find(id); it != content->blobs.end())
            for (const auto& row : it->second)
                if (auto name = name_of(row); !name.empty())
                    g->logos_.push_back(std::move(name));

    // The animations the opening plays: the fourth of the VGA names is the title's.
    if (const auto* name = content->strings.find("intro.animation.3"))
        g->title_animation_ = *name;

    if (const auto* name = content->strings.find("intro.animation.0"))
        g->briefing_animation_ = *name;
    auto first_name = [&](const char* id) {
        if (const auto it = content->blobs.find(id);
            it != content->blobs.end() && !it->second.empty())
            return name_of(it->second.front());
        return std::string{};
    };
    g->briefing_text_ = first_name("intro.text");
    g->briefing_font_file_ = first_name("intro.font");
    g->briefing_colours_ = first_name("intro.briefing_colours");
    g->end_colours_ = first_name("intro.end_colours");
    if (const auto* name = content->strings.find("intro.animation.1"))
        g->walk_animation_ = *name;
    if (const auto* name = content->strings.find("intro.animation.2"))
        g->drop_animation_ = *name;

    // The ship pages. Each set names its model file, and a list of the models it shows and of
    // their distances (the lists are shared between sets, as the program's are).
    if (const auto tables = content->blobs.find("math.tables"),
        octants = content->blobs.find("math.octants");
        tables != content->blobs.end() && octants != content->blobs.end() &&
        !octants->second.empty() && octants->second[0].size() >= 32) {
        core::byte_vector bytes;
        for (const auto& part : tables->second)
            bytes.insert(bytes.end(), part.begin(), part.end());
        std::array<std::uint16_t, 16> oct{};
        for (std::size_t i = 0; i < 16; ++i)
            oct[i] = static_cast<std::uint16_t>(octants->second[0][2 * i] |
                                                octants->second[0][2 * i + 1] << 8);
        if (bytes.size() >= 0x3C00)
            g->trig_ =
                std::make_shared<const space3d::trig>(core::byte_view(bytes.data(), 0x3C00), oct);
    }
    {
        // How many models each set shows (the program's loops say so).
        constexpr std::size_t counts[5] = {4, 5, 4, 3, 3};
        const auto row = [&](const std::string& id) -> const core::byte_vector* {
            const auto it = content->blobs.find(id);
            return it == content->blobs.end() || it->second.empty() ? nullptr : &it->second.front();
        };
        for (std::size_t i = 0; i < 5; ++i) {
            const auto* file = row("intro.ship_file." + std::to_string(i));
            const auto* models = row(i == 0 ? "intro.ship_models.0" : "intro.ship_models.1");
            const auto* distances = row("intro.ship_distances." + std::to_string(i));
            if (!file || !models || !distances || models->size() < counts[i])
                break;
            ship_plan plan;
            plan.file = name_of(*file);
            // (The names end in the original's extension; the files here are .ZDT.)
            if (const auto dot = plan.file.find('.'); dot != std::string::npos)
                plan.file = plan.file.substr(0, dot) + ".ZDT";
            for (std::size_t m = 0; m < counts[i]; ++m)
                plan.order.push_back((*models)[m]);
            for (std::size_t m = 0; m + 1 < distances->size(); m += 2)
                plan.distances.push_back(
                    static_cast<std::int16_t>((*distances)[m] | (*distances)[m + 1] << 8));
            g->ship_plans_.push_back(std::move(plan));
        }
    }

    // The cockpit the credits and the menu are drawn in: its picture, tables and lights, and what
    // a new ship is fitted with.
    const auto blob = [&](const char* id) -> const core::byte_vector* {
        const auto it = content->blobs.find(id);
        return it == content->blobs.end() || it->second.empty() ? nullptr : &it->second.front();
    };
    if (const auto* name = blob("cockpit.picture"))
        for (const auto c : *name) {
            if (c == 0)
                break;
            g->cockpit_name_.push_back(static_cast<char>(c));
        }
    if (const auto* stars = blob("cockpit.star_tables")) {
        const auto word = [&](std::size_t at) {
            return at + 1 < stars->size()
                       ? static_cast<std::int16_t>((*stars)[at] | (*stars)[at + 1] << 8)
                       : std::int16_t{0};
        };
        for (std::size_t i = 0; i < g->star_tables_.colours.size(); ++i)
            g->star_tables_.colours[i] = word(2 * i);
        for (std::size_t i = 0; i < g->star_tables_.speeds.size(); ++i)
            g->star_tables_.speeds[i] = word(8 + 2 * i);
        g->star_tables_.vga_ramp = true;
    }
    if (const auto* lights = blob("cockpit.lights"))
        for (std::size_t at = 0; at + 8 <= lights->size(); at += 8)
            g->lights_.push_back({(*lights)[at] | (*lights)[at + 1] << 8,
                                  (*lights)[at + 2] | (*lights)[at + 3] << 8, (*lights)[at + 4],
                                  (*lights)[at + 5]});
    if (const auto* glow = blob("cockpit.glow_shades"))
        for (std::size_t i = 0; i < g->glow_shades_.size() && 2 * i + 1 < glow->size(); ++i)
            g->glow_shades_[i] = (*glow)[2 * i] | (*glow)[2 * i + 1] << 8;
    if (const auto* blink = blob("cockpit.blink_tables")) {
        const auto colour = [&](std::size_t at) {
            return at + 3 <= blink->size()
                       ? flight::palette_blink::colour{(*blink)[at], (*blink)[at + 1],
                                                       (*blink)[at + 2]}
                       : flight::palette_blink::colour{};
        };
        for (std::size_t i = 0; i < g->blink_tables_.pulse.size(); ++i)
            g->blink_tables_.pulse[i] = colour(3 * i);
        for (std::size_t i = 0; i < g->blink_tables_.amber.size(); ++i)
            g->blink_tables_.amber[i] = colour(12 + 3 * i);
        for (std::size_t i = 0; i < g->blink_tables_.blue.size(); ++i)
            g->blink_tables_.blue[i] = colour(60 + 3 * i);
    }
    if (const auto* fitting = blob("ship.new_fitting"))
        if (const auto* picks = blob("ship.damage_picks"))
            g->new_ship_ = combat::ship_systems(*fitting, *picks);
    // The pages' words.
    if (const auto* words = blob("menu.pages"))
        if (const auto* table = blob("menu.page_table"))
            g->pages_ = screens::word_pages(*words, *table);

    // The body font: the second font of SPACE.FNT.
    auto fnt_bytes = files.read("space.fnt");
    if (!fnt_bytes)
        return std::unexpected(fnt_bytes.error());
    auto fonts = formats::parse_fnt(*fnt_bytes);
    if (!fonts)
        return std::unexpected(fonts.error());
    if (fonts->size() < 2 || (*fonts)[1].glyphs.empty())
        return fail(errc::bad_format, "space.fnt has no usable font");
    g->font_ = (*fonts)[1];
    g->campaign_ = campaign;
    g->own_module_ = detected->build->module_id;
    return g;
}

std::unique_ptr<ui::screen> front_screens::make_title_screen() {
    std::vector<screens::title_screen::entry> entries;
    if (pages_.size() > 5 && !pages_[5].empty())
        entries.push_back({pages_[5][0], true, [this]() {
                               auto menu = make_options_menu();
                               return menu ? ui::screen_action::push(std::move(menu))
                                           : ui::screen_action::none();
                           }});
    entries.push_back({"QUIT", true, []() { return ui::ask_to_quit(); }});
    return std::make_unique<screens::title_screen>("HYPERSPEED", std::move(entries));
}

std::unique_ptr<ui::screen> front_screens::make_opening() {
    using common::detail::then_screen;
    // What the title's animation leads to, then the logos that lead to it.
    auto title = [this]() -> std::unique_ptr<ui::screen> {
        auto words = [this]() -> std::unique_ptr<ui::screen> {
            if (auto briefing = make_briefing()) // (the briefing dissolves into the credits itself)
                return briefing;
            return make_credits();
        };
        auto animation = make_title_animation();
        const auto* watched = dynamic_cast<const screens::animation_screen*>(animation.get());
        if (!watched)
            return words();
        return std::make_unique<then_screen>(std::move(animation),
                                             [watched, words]() -> std::unique_ptr<ui::screen> {
                                                 return watched->skipped() ? nullptr : words();
                                             });
    };
    auto logos = make_intro();
    if (!logos)
        return title();
    return std::make_unique<then_screen>(std::move(logos), title);
}

std::unique_ptr<ui::screen> front_screens::make_intro() {
    if (logos_.empty())
        return nullptr;
    std::vector<std::shared_ptr<const content::image>> pictures;
    for (const auto& name : logos_) {
        auto bytes = files_->read(name);
        if (!bytes)
            return nullptr;
        auto img = formats::load_pic_image(*bytes);
        if (!img)
            return nullptr;
        pictures.push_back(std::make_shared<const content::image>(std::move(*img)));
    }
    auto show =
        std::make_unique<screens::slide_screen>(std::move(pictures), screens::slide_screen::hold);
    // The opening's tune starts with the logos and goes on until a game is started from the menu.
    show->play_first(hooks::cue_table::opening_tune);
    return show;
}

std::unique_ptr<ui::screen> front_screens::make_title_animation() {
    if (title_animation_.empty())
        return nullptr;
    auto bytes = files_->read(title_animation_);
    if (!bytes)
        return nullptr;
    auto pan = formats::parse_pan(*bytes);
    if (!pan || !pan->background)
        return nullptr;
    return std::make_unique<screens::animation_screen>(
        std::make_shared<const formats::pan_file>(std::move(*pan)));
}

std::unique_ptr<ui::screen> front_screens::make_briefing() {
    if (briefing_animation_.empty() || briefing_text_.empty() || briefing_font_file_.empty() ||
        briefing_colours_.empty())
        return nullptr;
    briefing_assets assets;
    // (As the data has it when the briefing is made; without a campaign, as the module ships it.)
    if (campaign_)
        assets.end_cue = campaign_->data().cues.opening_next;
    else if (const auto shipped = common::shipped_game_data(own_module_))
        assets.end_cue = shipped->cues.opening_next;

    auto pan_bytes = files_->read(briefing_animation_);
    if (!pan_bytes)
        return nullptr;
    auto pan = formats::parse_pan(*pan_bytes);
    if (!pan || !pan->background)
        return nullptr;
    assets.figure = std::make_shared<const formats::pan_file>(std::move(*pan));

    // The colours: members of the catalog of palettes, named like the files but for their
    // extension.
    auto catalog_bytes = files_->read("pal3d.cat");
    if (!catalog_bytes)
        return nullptr;
    auto members = formats::parse_cat(*catalog_bytes);
    if (!members)
        return nullptr;
    const auto colours_named = [&](const std::string& file) -> std::optional<content::palette> {
        std::string member = file.substr(0, file.find('.')) + ".PAL";
        for (auto& c : member)
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        for (const auto& m : *members) {
            std::string name = m.name;
            for (auto& c : name)
                c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            if (name != member)
                continue;
            auto pic = formats::parse_pic(formats::cat_member(*catalog_bytes, m));
            if (pic && pic->palette)
                return pic->palette->colors;
        }
        return std::nullopt;
    };
    auto colours = colours_named(briefing_colours_);
    if (!colours)
        return nullptr;
    assets.colours = *colours;
    if (!end_colours_.empty())
        if (auto end = colours_named(end_colours_))
            assets.end_colours = *end;
    const auto load_pan = [&](const std::string& file) -> std::shared_ptr<const formats::pan_file> {
        if (file.empty())
            return nullptr;
        auto bytes = files_->read(file);
        if (!bytes)
            return nullptr;
        auto parsed = formats::parse_pan(*bytes);
        if (!parsed || !parsed->background)
            return nullptr;
        return std::make_shared<const formats::pan_file>(std::move(*parsed));
    };
    assets.walk = load_pan(walk_animation_);
    assets.drop = load_pan(drop_animation_);

    // The words: a count, that many offsets, the size of the text, and the text (pages end in
    // NUL, lines in a carriage return).
    auto text = files_->read(briefing_text_);
    if (!text || text->size() < 4)
        return nullptr;
    auto word = [&](std::size_t at) {
        return static_cast<std::size_t>((*text)[at] | (*text)[at + 1] << 8);
    };
    const std::size_t count = word(0);
    if (text->size() < 2 * count + 4)
        return nullptr;
    const std::size_t size = word(2 + 2 * count), base = 4 + 2 * count;
    for (std::size_t i = 0; i < count; ++i) {
        std::size_t from = base + word(2 + 2 * i);
        std::string page;
        while (from < text->size() && from < base + size && (*text)[from] != 0)
            page.push_back(static_cast<char>((*text)[from++]));
        assets.pages.push_back(std::move(page));
    }

    // The font: the file's fonts are numbered from one, and the original loads the ninth.
    auto fnt_bytes = files_->read(briefing_font_file_);
    if (!fnt_bytes)
        return nullptr;
    auto fonts = formats::parse_fnt(*fnt_bytes);
    if (!fonts || fonts->size() < 9)
        return nullptr;
    assets.font = (*fonts)[8];

    // The ships: where a set has no models to show, the briefing goes without them.
    if (trig_ && ship_plans_.size() == 5) {
        assets.trig = trig_;
        if (campaign_)
            assets.presentation = &campaign_->presentation_service();
        // (Each set's captions follow the last's; the first set's end with a long look at a model.)
        constexpr int first_text[5] = {5, 0x11, 0x1b, 0x23, 0x29};
        constexpr int labels[5] = {-1, 0x30, 0x31, 0x32, 0x33};
        for (std::size_t i = 0; i < ship_plans_.size(); ++i) {
            auto bytes = files_->read(ship_plans_[i].file);
            auto unpacked = bytes ? formats::unpack_data_file(*bytes) : bytes;
            auto catalog =
                unpacked ? formats::parse_model_catalog(*unpacked)
                         : core::result<formats::model_catalog>(std::unexpected(unpacked.error()));
            if (!catalog) {
                assets.ships.clear();
                assets.trig = nullptr;
                break;
            }
            ship_set set;
            catalog->name = ship_plans_[i].file;
            set.models = std::make_shared<const formats::model_catalog>(std::move(*catalog));
            set.order = ship_plans_[i].order;
            set.distances = ship_plans_[i].distances;
            set.first_text = first_text[i];
            set.label = labels[i];
            set.big_view = i == 0;
            assets.ships.push_back(std::move(set));
        }
    }
    assets.after = [this] { return make_credits(); }; // (the briefing dissolves into the credits)
    return std::make_unique<briefing_screen>(std::move(assets));
}

bool front_screens::menu_assets(screens::cockpit_menu_screen::assets& a) {
    if (cockpit_name_.empty() || pages_.size() < 6)
        return false;
    if (!cockpit_) {
        auto bytes = files_->read(cockpit_name_);
        if (!bytes)
            return false;
        auto img = formats::load_pic_image(*bytes);
        if (!img)
            return false;
        cockpit_ = std::make_shared<const content::image>(std::move(*img));
    }
    if (!ship_palette_) {
        // The colours the ships are drawn in (the catalog's US3D), under the cockpit's own.
        auto catalog = files_->read("pal3d.cat");
        auto members =
            catalog
                ? formats::parse_cat(*catalog)
                : core::result<std::vector<formats::cat_entry>>(std::unexpected(catalog.error()));
        if (!members)
            return false;
        for (const auto& m : *members) {
            std::string name = m.name;
            for (auto& c : name)
                c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            if (name != "US3D.PAL")
                continue;
            auto pic = formats::parse_pic(formats::cat_member(*catalog, m));
            if (pic && pic->palette)
                ship_palette_ = pic->palette->colors;
        }
        if (!ship_palette_)
            return false;
    }
    a.cockpit.picture = cockpit_;
    a.cockpit.lights = lights_;
    for (std::size_t i = 0; i < a.cockpit.glow_shades.size(); ++i)
        a.cockpit.glow_shades[i] = static_cast<std::uint16_t>(glow_shades_[i]);
    a.cockpit.blink_tables = blink_tables_;
    a.palette = *ship_palette_;
    if (cockpit_->pal)
        for (std::size_t i = 0; i < 192; ++i)
            a.palette.colors[i] = cockpit_->pal->colors[i];
    a.palette.colors[0x13] = content::palette::from_vga6(0, 0x3F, 0); // (the menus' green)
    a.font = font_;
    a.star_tables = star_tables_;
    a.instruments.ship = &new_ship_;
    return true;
}

namespace {
// (The third choice is the fourth cluster and the fourth choice the third, as the original has
// them.)
constexpr int cluster_of_choice[] = {1, 2, 4, 3};
} // namespace

std::unique_ptr<ui::screen> front_screens::make_credits() {
    screens::cockpit_menu_screen::assets a;
    if (!menu_assets(a))
        return nullptr;
    std::vector<screens::credits_screen::page> pages;
    // (The first five pages: a title, the blank where its rule goes, and the lines.)
    for (std::size_t i = 0; i < 5; ++i) {
        const auto& words = pages_[i];
        screens::credits_screen::page page;
        page.title = words[0];
        page.lines.assign(words.begin() + 2, words.end());
        pages.push_back(std::move(page));
    }
    return std::make_unique<screens::credits_screen>(
        std::move(a), std::move(pages), campaign_ ? campaign_->chance() : core::shared_rng{});
}

std::unique_ptr<ui::screen> front_screens::make_ship_view() {
    return campaign_ ? campaign_->make_ship_view() : nullptr;
}

std::unique_ptr<ui::screen> front_screens::make_alien_menu() {
    if (!campaign_)
        return nullptr; // (every choice leads into the campaign)
    screens::cockpit_menu_screen::assets a;
    if (!campaign_ || pages_.size() < 7 || !menu_assets(a))
        return nullptr;
    const auto& words = pages_[6];
    std::vector<screens::cockpit_menu_screen::item> items;
    for (auto it = words.begin() + 2; it != words.end(); ++it)
        items.push_back({*it, true});
    auto self = std::make_shared<screens::cockpit_menu_screen*>(nullptr);
    auto menu = std::make_unique<screens::cockpit_menu_screen>(
        "alien_menu", std::move(a), words[0], std::move(items),
        [this, self](std::size_t i) -> ui::screen_action {
            auto fight = campaign_->make_practice(static_cast<int>(i) + 2);
            return fight ? (*self)->leave_for(ui::screen_action::replace(std::move(fight)))
                         : ui::screen_action::none();
        },
        campaign_->chance());
    menu->set_back(ui::screen_action::pop());
    *self = menu.get();
    campaign_->set_menu_departure(*menu);
    return menu;
}

std::unique_ptr<ui::screen> front_screens::make_cluster_menu() {
    if (!campaign_)
        return nullptr; // (every choice leads into the campaign)
    screens::cockpit_menu_screen::assets a;
    if (!campaign_ || pages_.size() < 8 || !menu_assets(a))
        return nullptr;
    const auto& words = pages_[7];
    std::vector<screens::cockpit_menu_screen::item> items;
    for (auto it = words.begin() + 2; it != words.end(); ++it)
        items.push_back({*it, true});
    auto self = std::make_shared<screens::cockpit_menu_screen*>(nullptr);
    auto menu = std::make_unique<screens::cockpit_menu_screen>(
        "cluster_menu", std::move(a), words[0], std::move(items),
        [this, self](std::size_t i) -> ui::screen_action {
            auto chart = campaign_->begin_new_game_from(**self, i < 4 ? cluster_of_choice[i]
                                                                      : static_cast<int>(i) + 1);
            return chart ? (*self)->leave_for(ui::screen_action::replace(std::move(chart)))
                         : ui::screen_action::none();
        },
        campaign_->chance());
    menu->set_back(ui::screen_action::pop());
    *self = menu.get();
    campaign_->set_menu_departure(*menu);
    return menu;
}

std::unique_ptr<ui::screen> front_screens::make_options_menu() {
    screens::cockpit_menu_screen::assets a;
    if (!menu_assets(a))
        return nullptr;
    const auto& words = pages_[5];
    std::vector<screens::cockpit_menu_screen::item> items;
    const bool ships = trig_ && files_->exists("us3d.zdt");
    for (auto it = words.begin() + 2; it != words.end(); ++it)
        items.push_back({*it, false}); // (nothing behind most of them yet)
    if (items.size() >= 4)
        items[3].enabled = ships;
    if (items.size() >= 3)
        items[2].enabled = campaign_ && pages_.size() > 6;
    if (items.size() >= 1)
        items[0].enabled = campaign_ && pages_.size() > 7;
    if (items.size() >= 2)
        items[1].enabled = campaign_ != nullptr;
    const bool port_menus = campaign_ && campaign_->has_port_menus();
    if (port_menus && pages_.size() > 7) {
        if (items.size() >= 4)
            items[2].label = "Practice Combat", items[3].label = "View Ships";
        // (The clusters' names and their order are the cluster menu's.)
        std::vector<common::campaign::cluster_choice> clusters;
        for (std::size_t i = 2; i < pages_[7].size() && i - 2 < std::size(cluster_of_choice); ++i)
            clusters.push_back({pages_[7][i], cluster_of_choice[i - 2]});
        campaign_->set_cluster_choices(std::move(clusters));
    }
    auto self = std::make_shared<screens::cockpit_menu_screen*>(nullptr);
    auto menu = std::make_unique<screens::cockpit_menu_screen>(
        "main_menu", std::move(a), words[0], std::move(items),
        [this, self, port_menus](std::size_t i) -> ui::screen_action {
            if (i == 3)
                if (auto view = port_menus ? campaign_->make_view_clusters() : make_ship_view())
                    return ui::screen_action::push(std::move(view));
            if (i == 1) {
                auto sink = std::make_shared<std::unique_ptr<ui::screen>>();
                if (auto dialog = campaign_->file_dialog_page(false, sink)) {
                    (*self)->leave_for_what_comes(std::move(sink));
                    return ui::screen_action::push(std::move(dialog));
                }
            }
            if (i == 0)
                if (auto picker = make_cluster_menu())
                    return ui::screen_action::push(std::move(picker));
            if (i == 2)
                if (auto picker =
                        port_menus ? campaign_->make_practice_clusters() : make_alien_menu())
                    return ui::screen_action::push(std::move(picker));
            return ui::screen_action::none();
        },
        campaign_ ? campaign_->chance() : core::shared_rng{});
    *self = menu.get();
    if (campaign_) {
        campaign_->set_menu_departure(*menu);
        campaign_->add_menu_lines(*menu);
    }
    return menu;
}

namespace {

class own_title final : public hooks::port_pages_forward {
public:
    own_title(std::unique_ptr<hooks::port_pages> next,
              std::function<front_screens*(hooks::campaign_view&)> screens)
        : port_pages_forward(std::move(next)), screens_(std::move(screens)) {}

    std::unique_ptr<ui::screen> title(hooks::campaign_view& view) override {
        auto* const screens = screens_(view);
        auto menu = screens ? screens->make_options_menu() : nullptr;
        return menu ? std::move(menu) : base().title(view);
    }

private:
    std::function<front_screens*(hooks::campaign_view&)> screens_;
};

} // namespace

std::unique_ptr<hooks::port_pages>
make_port_pages(std::unique_ptr<hooks::port_pages> next,
                std::function<front_screens*(hooks::campaign_view&)> screens) {
    return std::make_unique<own_title>(std::move(next), std::move(screens));
}

} // namespace starspeed::games::hyperspeed
