#include "games/common/campaign/game_internal.h"
#include "games/common/old_names.h"

namespace starspeed::games::common {

// The saved games the dialog lists: the names (as the file's own), newest first, at most forty.
// A saved game of the original (a *.SAV file in the same folder) is listed and read as well.
std::vector<std::string> campaign::saved_names() const {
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
        if (ext == ".sav")
            original = entry.path();
    }
    if (!original.empty())
        return original;
    return save_dir_ / (lower(name) + ".json");
}

core::result<void> campaign::save_game() { return save_to(save_path()); }

nlohmann::json campaign::mod_state_now() {
    nlohmann::json out = absent_mod_states_;
    if (mod_states_) {
        const auto loaded = mod_states_->collect();
        for (const auto& [id, record] : loaded.items())
            out[id] = record;
    }
    return out;
}

core::result<void> campaign::save_to(const std::filesystem::path& file) {
    publish(hooks::before_save{});
    save::save_header header;
    header.game = build_id_;
    header.tick = ticks_;
    header.mods = player_mods_;
    auto doc = save::write_save(world_, serializers_, header);
    doc["cluster"] = current_cluster_;
    if (auto kept = mod_state_now();
        !kept.empty()) // (without mods a saved game is as it always was)
        doc["mod_state"] = std::move(kept);
    // For tools that read a saved game without the game's files: what the cluster asks for, and the names of the
    // items (by item number) and of the species (from species 2). The program does not read these back.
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
    // The price rows a talk (or an imported game) has changed, by row: what is charged, then what is paid.
    if (first_prices_)
        for (std::size_t row = 0; row < prices_.size() && row < first_prices_->size(); ++row) {
            const auto &now = prices_[row], &first = (*first_prices_)[row];
            if (now.sells == first.sells && now.buys == first.buys)
                continue;
            std::vector<int> bytes(now.sells.begin(), now.sells.end());
            bytes.insert(bytes.end(), now.buys.begin(), now.buys.end());
            doc["prices"][std::to_string(row)] = std::move(bytes);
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

/// The saved game's loose numbers the species' conversations read, each under its variable's name (a word as its
/// low byte and its high byte).
struct loose_field {
    formats::original_save::field field;
    std::array<const char*, 2> names; ///< the second only for a word
};
/// The scores a saved game keeps from the last talk with a species that goes by how far the score has moved since: the
/// Fel's, the Jot's and the Monad's.
constexpr std::pair<formats::original_save::field, const char*> score_marks[] = {
    {formats::original_save::long_h, "fel.last_contact"},
    {formats::original_save::long_a, "jot.last_contact"},
    {formats::original_save::long_i, "score.last"},
};

constexpr loose_field loose_fields[] = {
    {formats::original_save::byte_a, {"saved.byte_a"}},
    {formats::original_save::byte_b, {"fel_stage"}},
    {formats::original_save::byte_c, {"saved.byte_c"}},
    {formats::original_save::byte_d, {"saved.byte_d"}},
    {formats::original_save::byte_e, {"cicis_stage"}},
    {formats::original_save::byte_f, {"brood_stage"}},
    {formats::original_save::stage, {"saved.stage.low", "saved.stage.high"}},
    {formats::original_save::unknown_e, {"saved.word_e.low", "saved.word_e.high"}},
    {formats::original_save::unknown_f, {"saved.word_f.low", "saved.word_f.high"}},
    {formats::original_save::word_c, {world_var::named_species}}, ///< the species last spoken of
    {formats::original_save::byte_j, {"saved.byte_j"}},
};

/// The blocks of a saved game that this game does not use. What an imported one held is kept in the world's variables
/// (`sav.<block>.<byte>`) and written out again.
std::vector<std::size_t> kept_blocks(std::uint16_t version) {
    using F = formats::original_save;
    std::vector<std::size_t> kept = {F::unknown_d, F::unknown_g, F::triple,  F::words_14,
                                     F::kind_group,   F::hold_a,    F::hold_b,    F::hold_c,  F::hold_d,
                                     F::hold_e,       F::long_b,    F::long_d,    F::word_e,  F::long_f,
                                     F::word_g};
    if (version == 3)
        for (std::size_t p = 0; p < 5; ++p) // (every other one of the extra blocks is the installations', used here)
            kept.push_back(F::field_count + 2 * p);
    return kept;
}

std::string kept_byte(std::size_t block, std::size_t byte) {
    return "sav." + std::to_string(block) + "." + std::to_string(byte);
}

core::result<void> campaign::export_original_save(const std::filesystem::path& file) {
    using F = formats::original_save;
    if (std::filesystem::exists(file))
        return fail(errc::invalid, "a saved game of the original is not written over");
    if (!absent_mod_states_.empty() || (mod_states_ && mod_states_->holds_state()))
        std::fprintf(
            stderr,
            "warning: a saved game of the original cannot hold what mods keep; it is left out\n");
    const bool hs = data().program.save_layout == 3;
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
    {
        const auto& kept_vars = world_.get<variables>(player).values;
        const auto kept = kept_vars.find(world_var::chart_selected);
        const bool chosen = kept != kept_vars.end() && kept->second > 0 &&
                            static_cast<std::size_t>(kept->second) <= in_file_order.size();
        saved.blocks[F::destination].bytes[0] =
            static_cast<std::uint8_t>(chosen ? static_cast<std::size_t>(kept->second) - 1 : here);
    }
    const auto& cargo = world_.get<trade::ship_cargo>(player);
    formats::set_sav_word(saved, F::fuel, 0, static_cast<std::uint16_t>(cargo.fuel));
    formats::set_sav_word(saved, F::missiles, 0, static_cast<std::uint16_t>(cargo.missiles));
    for (std::size_t r = 0; r < cargo.goods.resources.size(); ++r)
        formats::set_sav_word(saved, F::resource_counts, r, static_cast<std::uint16_t>(cargo.goods.resources[r]));
    auto& vars = world_.get<variables>(player).values;
    formats::set_sav_dword(saved, F::score, static_cast<std::uint32_t>(vars["score.total"]));
    formats::set_sav_word(saved, F::congratulated, 0, static_cast<std::uint16_t>(vars[world_var::congratulated]));
    for (std::size_t k = 0; k < player_ship_.spares.size(); ++k)
        formats::set_sav_word(saved, F::spares, k, static_cast<std::uint16_t>(player_ship_.spares[k]));
    for (std::size_t k = 0; k < player_ship_.kind_counts.size(); ++k)
        saved.blocks[F::kind_counts].bytes[k] = static_cast<std::uint8_t>(player_ship_.kind_counts[k]);
    species_bytes record_bytes(vars, this->data().program.fight_counts_in_rows);
    const std::size_t species_count = hs ? 29 : 17;
    for (std::size_t r = 0; r < species_count; ++r)
        for (unsigned i = 0; i < 29; ++i)
            saved.blocks[F::species_records].bytes[r * 29 + i] =
                static_cast<std::uint8_t>(record_bytes.get(species_record(static_cast<int>(r) + 2, i)));
    for (std::size_t r = 0; r < species_count; ++r)   // (what the ship has done to each species since the counters were settled)
        for (unsigned i = 0; i < 23; ++i)
            saved.blocks[F::species_records_b].bytes[r * 23 + i] =
                static_cast<std::uint8_t>(record_bytes.get(record_bytes.counter(static_cast<int>(r) + 2, i)));
    for (std::size_t k = 0; k < player_ship_.flash.size(); ++k)
        formats::set_sav_word(saved, F::eight_words, k, static_cast<std::uint16_t>(player_ship_.flash[k]));
    for (std::size_t row = 0; row < prices_.size() && row < species_count; ++row) {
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
        const auto* hold = world_.try_get<survey::mining_hold>(player);
        put(F::engine_class, {static_cast<std::uint16_t>(hold ? hold->pods : survey::starting_pods)}); // (mining pods)
        put(F::stage, {16});
        put(F::unknown_e, {2});
        put(F::unknown_f, {3});
        put(F::triple, {0, 5, 10});
        put(F::last_system_state, {static_cast<std::uint16_t>(current_cluster_)});
        put(F::first_unknown, {static_cast<std::uint16_t>(space_position_[0])});
        put(F::second_unknown, {static_cast<std::uint16_t>(space_position_[1])});
        put(F::third_unknown, {static_cast<std::uint16_t>(space_position_[2])});
        for (const auto& l : loose_fields)   // (what the species' conversations have kept replaces the new game's)
            if (record_bytes.has(l.names[0]))
                for (unsigned i = 0; i < l.names.size() && l.names[i]; ++i)
                    saved.blocks[l.field].bytes[i] = static_cast<std::uint8_t>(record_bytes.get(l.names[i]));
        put(F::word_e, {0xFFFF});
        put(F::word_g, {0xFFFF});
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
            for (int p = 0; p < 5; ++p) {
                auto& given = saved.blocks[F::field_count + 2 * p + 1].bytes;
                for (std::size_t k = 0; k < given.size(); ++k)
                    given[k] = static_cast<std::uint8_t>(vars["colony." + std::to_string(p) + ".given." + std::to_string(k)]);
            }
        }
    }
    for (const auto& [field, name] : score_marks)
        formats::set_sav_dword(saved, field, static_cast<std::uint32_t>(vars[name]));
    for (const auto b : kept_blocks(saved.version))
        for (std::size_t i = 0; i < saved.blocks[b].bytes.size(); ++i)
            if (const auto it = vars.find(kept_byte(b, i)); it != vars.end())
                saved.blocks[b].bytes[i] = static_cast<std::uint8_t>(it->second);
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
campaign::import_original_save(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in)
        return fail(errc::not_found, "cannot read " + file.string());
    const core::byte_vector bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    auto saved = formats::parse_sav(bytes);
    if (!saved)
        return std::unexpected(saved.error());
    using F = formats::original_save;
    // Which cluster it is: the one whose systems stand where its systems stand (their names change as the game goes
    // on, so they do not tell).
    int cluster_index = 0;
    std::size_t most = saved->cluster.systems.size() / 2; // (over half of them, to be that cluster)
    for (const int candidate : {1, 2, 3, 4}) {
        auto data = files_->read("clust" + std::to_string(candidate) + ".bin");
        if (!data)
            continue;
        auto cluster = formats::parse_cluster(*data);
        if (!cluster || cluster->systems.size() != saved->cluster.systems.size())
            continue;
        std::size_t same = 0;
        for (std::size_t i = 0; i < cluster->systems.size(); ++i) {
            const auto& a = cluster->systems[i];
            const auto& b = saved->cluster.systems[i];
            same += a.x == b.x && a.y == b.y && a.z == b.z;
        }
        if (same > most)
            most = same, cluster_index = candidate;
    }
    if (cluster_index == 0)
        return fail(errc::invalid, "this saved game is of a cluster this game does not have");
    const auto here = saved->byte(F::current_system);
    if (here >= saved->cluster.systems.size())
        return fail(errc::bad_format, "saved game: the ship is at a system the cluster lacks");

    forget_game();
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
    survey::mining_hold hold;
    hold.pods = saved->word(F::engine_class); // (the mining pods)
    world_.emplace_or_replace<survey::mining_hold>(player, hold);
    auto& vars = world_.get<variables>(player).values;
    if (const auto to = saved->byte(F::destination); to < systems.size())
        vars[world_var::chart_selected] = to + 1;
    // (What the ship has scored since it last added up is added now: here the score is one number.)
    vars["score.total"] = static_cast<std::int64_t>(saved->dword(F::score)) +
                          static_cast<std::int16_t>(saved->word(F::score_pending));
    for (const auto& [field, name] : score_marks)
        vars[name] = static_cast<std::int32_t>(saved->dword(field));
    for (const auto b : kept_blocks(saved->version))
        for (std::size_t i = 0; i < saved->blocks[b].bytes.size(); ++i)
            vars[kept_byte(b, i)] = saved->blocks[b].bytes[i];
    vars[world_var::congratulated] = saved->word(F::congratulated) != 0 ? 1 : 0;
    // The species' records: 29 bytes for each of species 2 to 18, which the species' conversations read
    // (the treaty is the eighth).
    species_bytes record_bytes(vars, data().program.fight_counts_in_rows);
    const std::size_t species_count = saved->version == 3 ? 29 : 17; // (Hyperspeed has more species)
    for (std::size_t r = 0; r < species_count; ++r)
        for (unsigned i = 0; i < 29; ++i)
            record_bytes.set(species_record(static_cast<int>(r) + 2, i),
                             saved->byte(F::species_records, r * 29 + i));
    for (std::size_t r = 0; r < species_count; ++r) {
        const bool signed_ = saved->byte(F::species_records, r * 29 + 8) != 0;
        vars["treaty." + std::to_string(r + 2)] = signed_ ? 1 : 0;
        vars[treaty_variable(r)] = signed_ ? 1 : 0; // (the species' conversations read it so)
        // (Whether the species has been met is the byte two on, which a hostile ship's name needs.)
        vars[species_field(static_cast<int>(r) + 2, 10)] = saved->byte(F::species_records, r * 29 + 10) != 0 ? 1 : 0;
    }

    for (std::size_t r = 0; r < species_count; ++r)
        for (unsigned i = 0; i < 23; ++i)
            record_bytes.set(record_bytes.counter(static_cast<int>(r) + 2, i), saved->byte(F::species_records_b, r * 23 + i));
    for (const auto& l : loose_fields)
        for (unsigned i = 0; i < l.names.size() && l.names[i]; ++i)
            record_bytes.set(l.names[i], saved->byte(l.field, i));
    if (saved->version == 3) // (what the Humans' installations have been given: every second of the extra blocks)
        for (int p = 0; p < 5; ++p) {
            const auto& given = saved->blocks[F::field_count + 2 * p + 1].bytes;
            for (std::size_t k = 0; k < given.size(); ++k)
                vars["colony." + std::to_string(p) + ".given." + std::to_string(k)] = given[k];
        }
    // The ship, as the original keeps it.
    const auto ship = saved->ship_bytes();
    for (std::size_t k = 0; k < player_ship_.flash.size(); ++k)
        player_ship_.flash[k] = static_cast<std::int16_t>(saved->word(F::eight_words, k));
    std::copy(ship.begin(), ship.end(), player_ship_.raw.begin());
    for (std::size_t k = 0; k < player_ship_.kind_counts.size(); ++k)
        player_ship_.kind_counts[k] = saved->byte(F::kind_counts, k);
    for (std::size_t k = 0; k < player_ship_.spares.size(); ++k)
        player_ship_.spares[k] = static_cast<std::int16_t>(saved->word(F::spares, k));
    // What each species charges and pays.
    for (std::size_t row = 0; row < prices_.size() && row < species_count; ++row) {
        const auto& b = saved->blocks[F::prices].bytes;
        if (auto parsed = trade::price_row::from_bytes(
                std::span<const std::uint8_t>(b).subspan(row * 46, 46)))
            prices_[row] = *parsed;
    }
    // The ship's place in space: at its system, or off it (between systems, or as a new game starts).
    {
        constexpr F::field place[] = {F::first_unknown, F::second_unknown, F::third_unknown};
        for (std::size_t i = 0; i < 3; ++i)
            space_position_[i] = static_cast<std::int16_t>(saved->word(place[i]));
        const auto& at = world_.get<star_system_info>(systems[here]);
        ship_adrift_ = space_position_ != std::array<std::int16_t, 3>{at.x, at.y, at.z};
    }
    current_cluster_ = cluster_index;
    ticks_ = 0;
    publish(hooks::game_loaded{});
    return make_loaded_cockpit();
}

core::result<std::unique_ptr<ui::screen>> campaign::load_game() { return load_from(save_path()); }

core::result<std::unique_ptr<ui::screen>> campaign::load_from(const std::filesystem::path& file) {
    if (auto ext = file.extension().string(); ext == ".SAV" || ext == ".sav")
        return import_original_save(file);
    std::ifstream in(file, std::ios::binary);
    if (!in)
        return fail(errc::not_found, "no saved game at " + file.string());
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    auto doc = save::parse_text(text);
    if (!doc)
        return std::unexpected(doc.error());
    if (doc->is_object() && doc->value("version", 0) == 1)
        old_names::convert_version_1_save(*doc);
    entt::registry loaded;
    auto header = save::read_save(*doc, serializers_, loaded);
    if (!header)
        return std::unexpected(header.error());
    if (header->game != build_id_)
        return fail(errc::invalid, "this save is for " + header->game + ", not " + build_id_);
    // (A mod that is gone is no reason to refuse a game: what it kept in the world is carried along as it is.)
    for (const auto& saved : header->mods)
        if (std::none_of(player_mods_.begin(), player_mods_.end(),
                         [&](const save::mod_record& m) { return m.id == saved.id; }))
            std::fprintf(stderr, "warning: this game was saved with the mod '%s', which is not loaded\n",
                         saved.id.c_str());
    forget_game();
    world_ = std::move(loaded);
    current_cluster_ = doc->value("cluster", 1);
    ticks_ = header->tick;
    ship_adrift_ = false;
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
    // (A save without them has the program's prices, which `forget_game` has put back.)
    if (const auto it = doc->find("prices"); it != doc->end() && it->is_object())
        for (std::size_t row = 0; row < prices_.size(); ++row) {
            const auto f = it->find(std::to_string(row));
            if (f == it->end() || !f->is_array() || f->size() != 2 * trade::item_count)
                continue;
            std::vector<std::uint8_t> bytes;
            for (const auto& v : *f)
                bytes.push_back(static_cast<std::uint8_t>(v.get<int>()));
            if (auto parsed = trade::price_row::from_bytes(bytes))
                prices_[row] = *parsed;
        }
    for (auto [entity, held] : world_.view<variables>().each())
        drop_system_changes(held.values);
    if (const auto it = doc->find("mod_state"); it != doc->end() && it->is_object())
        absent_mod_states_ = mod_states_ ? mod_states_->restore(*it) : *it;
    publish(hooks::game_loaded{});
    return make_loaded_cockpit();
}

} // namespace starspeed::games::common
