#include "games/lightspeed/game_internal.h"

namespace starspeed::games::lightspeed {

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
    if (profile_.own_ending)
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
        start_races(bytes, profile_.extra_races);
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
    if (current_cluster_ == 3 && profile_.later_clusters)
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
    if (profile_.own_ending)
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
        if (world_.get<variables>(e).get(world_var::carries_item) != 0)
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
    vars[world_var::escape_cost] += 6;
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
        else if (current_cluster_ == 3 && profile_.later_clusters)
            third_cluster_events();
        else if (current_cluster_ == 4 && profile_.later_clusters)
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
            if (profile_.arrival_events)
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
        w.hyperspeed = profile_.hyperspeed_combat_rules;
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

} // namespace starspeed::games::lightspeed
