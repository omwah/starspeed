// The saved game of the original, read and written: the codec of the `.SAV` file.
#include "core/words.h"
#include "dos16/formats/sav.h"
#include "games/common/campaign/game_internal.h"
#include "games/dos16/campaign/original_campaign.h"

#include <array>
#include <span>

namespace starspeed::games::common {

/// The codec (a friend of the campaign: it reads and sets what the game holds).
class original_save_codec final : public original_saves {
public:
    core::result<void> write(campaign& c, const std::filesystem::path& file) const override;
    core::result<std::unique_ptr<ui::screen>>
    read(campaign& c, const std::filesystem::path& file) const override;
};

std::unique_ptr<original_saves> make_original_saves() {
    return std::make_unique<original_save_codec>();
}

// The engine room's slots as a new game of the first game has them (16 bytes a slot: the slot's
// place on the panel and what sits there), in the five blocks of the saved game, as hexadecimal.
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

std::uint8_t hex_nibble(char c) {
    return static_cast<std::uint8_t>(c <= '9' ? c - '0' : c - 'a' + 10);
}

/// The saved game's loose numbers the species' conversations read, each under its variable's name
/// (a word as its low byte and its high byte).
struct loose_field {
    formats::original_save::field field;
    std::array<std::string, 2> names; ///< the second only for a word
};

/// What a game names for a field of the saved game, else the program's own name for it.
std::string saved_name(const hooks::species_layout& program, const char* field) {
    const auto it = program.saved_variables.find(field);
    return it == program.saved_variables.end() ? std::string("saved.") + field : it->second;
}

/// The scores a saved game keeps from the last talk with a species that goes by how far the score
/// has moved since (the game says which species').
std::vector<std::pair<formats::original_save::field, std::string>>
score_marks_of(const hooks::species_layout& program) {
    return {
        {formats::original_save::long_h, saved_name(program, "long_h")},
        {formats::original_save::long_a, saved_name(program, "long_a")},
        {formats::original_save::long_i, "score.last"},
    };
}

std::vector<loose_field> loose_fields_of(const hooks::species_layout& program) {
    return {
        {formats::original_save::byte_a, {"saved.byte_a"}},
        {formats::original_save::byte_b, {saved_name(program, "byte_b")}},
        {formats::original_save::byte_c, {"saved.byte_c"}},
        {formats::original_save::byte_d, {"saved.byte_d"}},
        {formats::original_save::byte_e, {saved_name(program, "byte_e")}},
        {formats::original_save::byte_f, {saved_name(program, "byte_f")}},
        {formats::original_save::stage, {"saved.stage.low", "saved.stage.high"}},
        {formats::original_save::unknown_e, {"saved.word_e.low", "saved.word_e.high"}},
        {formats::original_save::unknown_f, {"saved.word_f.low", "saved.word_f.high"}},
        {formats::original_save::word_c,
         {world_var::named_species}}, ///< the species last spoken of
        {formats::original_save::byte_j, {"saved.byte_j"}},
    };
}

/// The blocks of a saved game that this game does not use. What an imported one held is kept in the
/// world's variables
/// (`sav.<block>.<byte>`) and written out again.
std::vector<std::size_t> kept_blocks(std::uint16_t version) {
    using F = formats::original_save;
    std::vector<std::size_t> kept = {F::unknown_d,  F::unknown_g, F::triple, F::words_14,
                                     F::kind_group, F::hold_a,    F::hold_b, F::hold_c,
                                     F::hold_d,     F::hold_e,    F::long_b, F::long_d,
                                     F::word_e,     F::long_f,    F::word_g};
    if (version == 3)
        for (std::size_t p = 0; p < 5;
             ++p) // (every other one of the extra blocks is the installations', used here)
            kept.push_back(F::field_count + 2 * p);
    return kept;
}

std::string kept_byte(std::size_t block, std::size_t byte) {
    return "sav." + std::to_string(block) + "." + std::to_string(byte);
}

core::result<void> original_save_codec::write(campaign& c,
                                              const std::filesystem::path& file) const {
    using F = formats::original_save;
    if (!c.has_original_saves() || !c.ships().player_model().systems())
        return fail(errc::unsupported, core::tr("original_save.game_has_no_saved_game"));
    if (std::filesystem::exists(file))
        return fail(errc::invalid, core::tr("original_save.saved_game_original_not_written"));
    if (!c.absent_mod_states_.empty() || (c.mod_states_ && c.mod_states_->holds_state()))
        std::fputs(core::tr("original_save.warning_saved_game_original_cannot").c_str(), stderr);
    const bool hs = c.data().program.save_layout == 3;
    auto found = c.content_->cluster(c.current_cluster_);
    if (!found)
        return fail(errc::not_found, core::tr("original_save.no_cluster_save"));
    auto& cluster = *found;
    if (!cluster)
        return std::unexpected(cluster.error());
    auto saved = formats::blank_sav(hs ? 3 : 1);
    saved.cluster = *cluster;
    const auto player = ensure_player(c.world_);
    const auto in_file_order = systems_in_file_order(c.world_);
    const auto where = c.world_.get<location>(player).system;
    std::size_t here = 0;
    for (std::size_t i = 0; i < in_file_order.size(); ++i)
        if (in_file_order[i] == where)
            here = i;
    saved.blocks[F::current_system].bytes[0] = static_cast<std::uint8_t>(here);
    {
        const auto& kept_vars = c.world_.get<variables>(player).values;
        const auto kept = kept_vars.find(world_var::chart_selected);
        const bool chosen = kept != kept_vars.end() && kept->second > 0 &&
                            static_cast<std::size_t>(kept->second) <= in_file_order.size();
        saved.blocks[F::destination].bytes[0] =
            static_cast<std::uint8_t>(chosen ? static_cast<std::size_t>(kept->second) - 1 : here);
    }
    const auto& cargo = c.world_.get<trade::ship_cargo>(player);
    formats::set_sav_word(saved, F::fuel, 0, static_cast<std::uint16_t>(cargo.fuel));
    formats::set_sav_word(saved, F::missiles, 0, static_cast<std::uint16_t>(cargo.missiles));
    for (std::size_t r = 0; r < cargo.goods.resources.size(); ++r)
        formats::set_sav_word(saved, F::resource_counts, r,
                              static_cast<std::uint16_t>(cargo.goods.resources[r]));
    auto& vars = c.world_.get<variables>(player).values;
    formats::set_sav_dword(saved, F::score, static_cast<std::uint32_t>(vars["score.total"]));
    formats::set_sav_word(saved, F::congratulated, 0,
                          static_cast<std::uint16_t>(vars[world_var::congratulated]));
    for (std::size_t k = 0; k < c.ships().player_ship().spares.size(); ++k)
        formats::set_sav_word(saved, F::spares, k,
                              static_cast<std::uint16_t>(c.ships().player_ship().spares[k]));
    for (std::size_t k = 0; k < c.ships().player_ship().kind_counts.size(); ++k)
        saved.blocks[F::kind_counts].bytes[k] =
            static_cast<std::uint8_t>(c.ships().player_ship().kind_counts[k]);
    species_bytes record_bytes(vars, c.data().program.fight_counts_in_rows);
    const std::size_t species_count = hs ? 29 : 17;
    for (std::size_t r = 0; r < species_count; ++r)
        for (unsigned i = 0; i < 29; ++i)
            saved.blocks[F::species_records].bytes[r * 29 + i] = static_cast<std::uint8_t>(
                record_bytes.get(species_record(static_cast<int>(r) + 2, i)));
    for (std::size_t r = 0; r < species_count;
         ++r) // (what the ship has done to each species since the counters were settled)
        for (unsigned i = 0; i < 23; ++i)
            saved.blocks[F::species_records_b].bytes[r * 23 + i] = static_cast<std::uint8_t>(
                record_bytes.get(record_bytes.counter(static_cast<int>(r) + 2, i)));
    for (std::size_t k = 0; k < c.ships().player_ship().flash.size(); ++k)
        formats::set_sav_word(saved, F::eight_words, k,
                              static_cast<std::uint16_t>(c.ships().player_ship().flash[k]));
    for (std::size_t row = 0; row < c.trading().prices().size() && row < species_count; ++row) {
        auto& b = saved.blocks[F::prices].bytes;
        std::copy(c.trading().prices()[row].sells.begin(), c.trading().prices()[row].sells.end(),
                  b.begin() + row * 46);
        std::copy(c.trading().prices()[row].buys.begin(), c.trading().prices()[row].buys.end(),
                  b.begin() + row * 46 + 23);
    }
    // The ship, in the groups the original keeps it in (with the spare byte after the third and
    // fourth).
    std::size_t at = 0;
    for (std::size_t g = F::ship_group_0; g <= F::ship_group_4; ++g) {
        auto& b = saved.blocks[g].bytes;
        for (auto& v : b)
            v = at < c.ships().player_ship().raw.size() ? c.ships().player_ship().raw[at++] : 0;
        if (g == F::ship_group_2 || g == F::ship_group_3)
            ++at;
    }
    { // What a new game of the original holds in the blocks this game does not keep (the same for
      // every cluster).
        const auto put = [&](F::field f, std::initializer_list<std::uint16_t> words) {
            std::size_t k = 0;
            for (const auto w : words)
                formats::set_sav_word(saved, f, k++, w);
        };
        const auto* hold = c.world_.try_get<survey::mining_hold>(player);
        put(F::engine_class,
            {static_cast<std::uint16_t>(hold ? hold->pods
                                             : c.data().numbers.starting_pods)}); // (mining pods)
        put(F::stage, {16});
        put(F::unknown_e, {2});
        put(F::unknown_f, {3});
        put(F::triple, {0, 5, 10});
        put(F::last_system_state, {static_cast<std::uint16_t>(c.current_cluster_)});
        put(F::first_unknown, {static_cast<std::uint16_t>(c.travelling().space_position()[0])});
        put(F::second_unknown, {static_cast<std::uint16_t>(c.travelling().space_position()[1])});
        put(F::third_unknown, {static_cast<std::uint16_t>(c.travelling().space_position()[2])});
        for (const auto& l : loose_fields_of(c.data().layout)) // (what the species' conversations
                                                               // have kept replaces the new game's)
            if (record_bytes.has(l.names[0]))
                for (unsigned i = 0; i < l.names.size() && !l.names[i].empty(); ++i)
                    saved.blocks[l.field].bytes[i] =
                        static_cast<std::uint8_t>(record_bytes.get(l.names[i]));
        put(F::word_e, {0xFFFF});
        put(F::word_g, {0xFFFF});
        if (!hs) {
            for (std::size_t k = 0; k < 5; ++k) {
                auto& b = saved.blocks[F::hold_a + k].bytes;
                const char* text = new_game_slots[k];
                for (std::size_t i = 0; i < b.size(); ++i)
                    b[i] = static_cast<std::uint8_t>(hex_nibble(text[2 * i]) * 16 +
                                                     hex_nibble(text[2 * i + 1]));
            }
        }
        if (hs) {
            put(F::hold_a, {5, 5, 5, 2, 2, 2, 7, 7, 7, 6, 6, 4});
            put(F::hold_b, {5, 5, 5, 5, 3, 3, 3, 3, 6, 6, 6, 6, 8});
            put(F::hold_c, {9, 0, 0, 0, 0, 0, 0, 2, 2, 2, 2, 2, 2});
            put(F::hold_d, {6, 6, 4, 7, 0, 2, 5});
            put(F::hold_e, {0, 0, 4, 4, 1, 1, 1, 1, 7, 7});
            const std::uint8_t more[10][4] = {
                {2, 1, 1, 4}, {0, 0, 0, 0}, {7, 6, 1, 0}, {0, 0, 0, 0}, {4, 3, 4, 2},
                {0, 0, 0, 0}, {2, 1, 1, 0}, {0, 0, 0, 0}, {2, 2, 2, 2}, {0, 0, 0, 0}};
            for (std::size_t k = 0; k < 10; ++k) {
                auto& b = saved.blocks[F::field_count + k].bytes;
                std::copy(more[k], more[k] + b.size(), b.begin());
            }
            for (int p = 0; p < 5; ++p) {
                auto& given = saved.blocks[F::field_count + 2 * p + 1].bytes;
                for (std::size_t k = 0; k < given.size(); ++k)
                    given[k] = static_cast<std::uint8_t>(
                        vars["colony." + std::to_string(p) + ".given." + std::to_string(k)]);
            }
        }
    }
    for (const auto& [field, name] : score_marks_of(c.data().layout))
        formats::set_sav_dword(saved, field, static_cast<std::uint32_t>(vars[name]));
    for (const auto b : kept_blocks(saved.version))
        for (std::size_t i = 0; i < saved.blocks[b].bytes.size(); ++i)
            if (const auto it = vars.find(kept_byte(b, i)); it != vars.end())
                saved.blocks[b].bytes[i] = static_cast<std::uint8_t>(it->second);
    auto bytes = formats::write_sav(saved);
    if (!bytes)
        return std::unexpected(bytes.error());
    std::ofstream out(file, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes->data()),
              static_cast<std::streamsize>(bytes->size()));
    if (!out)
        return fail(errc::io, core::tr("original_save.cannot_write", {file.string()}));
    return {};
}

core::result<std::unique_ptr<ui::screen>>
original_save_codec::read(campaign& c, const std::filesystem::path& file) const {
    const untold_scope quiet(c.untold_); // (as any load: see `load_from`)
    if (!c.has_original_saves() || !c.ships().player_model().systems())
        return fail(errc::unsupported, core::tr("original_save.game_has_no_saved_game"));
    std::ifstream in(file, std::ios::binary);
    if (!in)
        return fail(errc::not_found, core::tr("original_save.cannot_read", {file.string()}));
    const core::byte_vector bytes((std::istreambuf_iterator<char>(in)),
                                  std::istreambuf_iterator<char>());
    auto saved = formats::parse_sav(bytes);
    if (!saved)
        return std::unexpected(saved.error());
    using F = formats::original_save;
    // Which cluster it is: the one whose systems stand where its systems stand (their names change
    // as the game goes on, so they do not tell).
    int cluster_index = 0;
    std::size_t most = saved->cluster.systems.size() / 2; // (over half of them, to be that cluster)
    for (const int candidate : {1, 2, 3, 4}) {
        const auto found = c.content_->cluster(candidate);
        if (!found || !*found || (*found)->systems.size() != saved->cluster.systems.size())
            continue;
        std::size_t same = 0;
        for (std::size_t i = 0; i < (*found)->systems.size(); ++i) {
            const auto& a = (*found)->systems[i];
            const auto& b = saved->cluster.systems[i];
            same += a.x == b.x && a.y == b.y && a.z == b.z;
        }
        if (same > most)
            most = same, cluster_index = candidate;
    }
    if (cluster_index == 0)
        return fail(errc::invalid, core::tr("original_save.saved_game_cluster_game_does"));
    const auto here = saved->byte(F::current_system);
    if (here >= saved->cluster.systems.size())
        return fail(errc::bad_format, core::tr("original_save.saved_game_ship_system_cluster"));

    c.forget_game();
    c.world_.clear();
    const auto systems = spawn_cluster(c.world_, saved->cluster);
    const auto player = ensure_player(c.world_, systems[here]);
    trade::ship_cargo cargo;
    cargo.fuel = saved->word(F::fuel);
    cargo.missiles = saved->word(F::missiles);
    for (std::size_t item = 0; item < cargo.goods.components.size(); ++item)
        cargo.goods.components[item] =
            static_cast<std::int16_t>(saved->word(F::spares, c.ship_part().spare_cell[item]));
    for (std::size_t r = 0; r < cargo.goods.resources.size(); ++r)
        cargo.goods.resources[r] = static_cast<std::int16_t>(saved->word(F::resource_counts, r));
    c.world_.emplace_or_replace<trade::ship_cargo>(player, cargo);
    survey::mining_hold hold;
    hold.pods = saved->word(F::engine_class); // (the mining pods)
    c.world_.emplace_or_replace<survey::mining_hold>(player, hold);
    auto& vars = c.world_.get<variables>(player).values;
    if (const auto to = saved->byte(F::destination); to < systems.size())
        vars[world_var::chart_selected] = to + 1;
    // (What the ship has scored since it last added up is added now: here the score is one number.)
    vars["score.total"] = static_cast<std::int64_t>(saved->dword(F::score)) +
                          static_cast<std::int16_t>(saved->word(F::score_pending));
    for (const auto& [field, name] : score_marks_of(c.data().layout))
        vars[name] = static_cast<std::int32_t>(saved->dword(field));
    for (const auto b : kept_blocks(saved->version))
        for (std::size_t i = 0; i < saved->blocks[b].bytes.size(); ++i)
            vars[kept_byte(b, i)] = saved->blocks[b].bytes[i];
    vars[world_var::congratulated] = saved->word(F::congratulated) != 0 ? 1 : 0;
    // The species' records: 29 bytes for each of species 2 to 18, which the species' conversations
    // read (the treaty is the eighth).
    species_bytes record_bytes(vars, c.data().program.fight_counts_in_rows);
    const std::size_t species_count =
        saved->version == 3 ? 29 : 17; // (Hyperspeed has more species)
    for (std::size_t r = 0; r < species_count; ++r)
        for (unsigned i = 0; i < 29; ++i)
            record_bytes.set(species_record(static_cast<int>(r) + 2, i),
                             saved->byte(F::species_records, r * 29 + i));
    for (std::size_t r = 0; r < species_count; ++r) {
        const bool signed_ = saved->byte(F::species_records, r * 29 + 8) != 0;
        vars["treaty." + std::to_string(r + 2)] = signed_ ? 1 : 0;
        vars[treaty_variable(r)] = signed_ ? 1 : 0; // (the species' conversations read it so)
        // (Whether the species has been met is the byte two on, which a hostile ship's name needs.)
        vars[species_field(static_cast<int>(r) + 2, 10)] =
            saved->byte(F::species_records, r * 29 + 10) != 0 ? 1 : 0;
    }

    for (std::size_t r = 0; r < species_count; ++r)
        for (unsigned i = 0; i < 23; ++i)
            record_bytes.set(record_bytes.counter(static_cast<int>(r) + 2, i),
                             saved->byte(F::species_records_b, r * 23 + i));
    for (const auto& l : loose_fields_of(c.data().layout))
        for (unsigned i = 0; i < l.names.size() && !l.names[i].empty(); ++i)
            record_bytes.set(l.names[i], saved->byte(l.field, i));
    if (saved->version == 3) // (what the saved games of the first cluster have been given: every
                             // second of the extra blocks)
        for (int p = 0; p < 5; ++p) {
            const auto& given = saved->blocks[F::field_count + 2 * p + 1].bytes;
            for (std::size_t k = 0; k < given.size(); ++k)
                vars["colony." + std::to_string(p) + ".given." + std::to_string(k)] = given[k];
        }
    // The ship, as the original keeps it.
    const auto ship = saved->ship_bytes();
    for (std::size_t k = 0; k < c.ships().player_ship().flash.size(); ++k)
        c.ships().player_ship().flash[k] =
            static_cast<std::int16_t>(saved->word(F::eight_words, k));
    std::copy(ship.begin(), ship.end(), c.ships().player_ship().raw.begin());
    for (std::size_t k = 0; k < c.ships().player_ship().kind_counts.size(); ++k)
        c.ships().player_ship().kind_counts[k] = saved->byte(F::kind_counts, k);
    for (std::size_t k = 0; k < c.ships().player_ship().spares.size(); ++k)
        c.ships().player_ship().spares[k] = static_cast<std::int16_t>(saved->word(F::spares, k));
    // What each species charges and pays.
    for (std::size_t row = 0; row < c.trading().prices().size() && row < species_count; ++row) {
        const auto& b = saved->blocks[F::prices].bytes;
        if (auto parsed = trade::price_row::from_bytes(
                std::span<const std::uint8_t>(b).subspan(row * 46, 46)))
            c.trading().prices()[row] = *parsed;
    }
    // The ship's place in space: at its system, or off it (between systems, or as a new game
    // starts).
    {
        constexpr F::field place[] = {F::first_unknown, F::second_unknown, F::third_unknown};
        for (std::size_t i = 0; i < 3; ++i)
            c.travelling().space_position()[i] = static_cast<std::int16_t>(saved->word(place[i]));
        const auto& at = c.world_.get<star_system_info>(systems[here]);
        c.travelling().ship_adrift() =
            c.travelling().space_position() != std::array<std::int16_t, 3>{at.x, at.y, at.z};
    }
    c.current_cluster_ = cluster_index;
    c.ticks_ = 0;
    c.publish(hooks::game_loaded{});
    auto cockpit = c.make_loaded_cockpit();
    if (cockpit) // (told as the screen the game resumes at as it opens)
        cockpit->mark_opened_by_load();
    return cockpit;
}

} // namespace starspeed::games::common
