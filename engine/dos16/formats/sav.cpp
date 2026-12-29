#include "dos16/formats/sav.h"

#include "core/words.h"
#include "dos16/formats/cluster.h"

#include <algorithm>
#include <span>

namespace starspeed::formats {

namespace {
using field = original_save::field;

struct shape {
    std::uint16_t size, count;
};
constexpr std::array<shape, original_save::field_count> shapes = {{
    {2, 1},   {2, 1},   {2, 1},   {1, 1},  {1, 1},   {2, 1},   {2, 1},  {4, 1},   {2, 1},
    {2, 1},   {2, 1},   {2, 1},   {2, 1},  {2, 1},   {2, 1},   {2, 3},  {46, 17}, {2, 14},
    {2, 4},   {1, 11},  {1, 11},  {2, 33}, {29, 17}, {23, 17}, {1, 1},  {1, 1},   {1, 1},
    {1, 1},   {1, 1},   {1, 1},   {30, 1}, {36, 1},  {39, 1},  {39, 1}, {21, 1},  {2, 8},
    {16, 12}, {16, 13}, {16, 13}, {16, 7}, {16, 10}, {2, 1},   {4, 1},  {4, 1},   {2, 1},
    {4, 1},   {2, 1},   {4, 1},   {2, 1},  {4, 1},   {4, 1},   {1, 1},  {2, 1},
}};
static_assert(shapes.size() == original_save::field_count);

/// Hyperspeed's save (version 3) has the same blocks in the same order, but for 29 species where
/// Lightspeed has 17, the engine room's slots only by their first word, and ten more blocks at the
/// end (the extra ones are what Hyperspeed adds to the ship's state).
constexpr std::array<shape, original_save::field_count + original_save::extra_blocks> later_shapes =
    [] {
        std::array<shape, original_save::field_count + original_save::extra_blocks> out{};
        for (std::size_t i = 0; i < shapes.size(); ++i)
            out[i] = shapes[i];
        out[original_save::prices] = {46, 29};
        out[original_save::species_records] = {29, 29};
        out[original_save::species_records_b] = {23, 29};
        out[original_save::hold_a] = {2, 12};
        out[original_save::hold_b] = {2, 13};
        out[original_save::hold_c] = {2, 13};
        out[original_save::hold_d] = {2, 7};
        out[original_save::hold_e] = {2, 10};
        constexpr shape extra[original_save::extra_blocks] = {
            {4, 1}, {4, 1}, {3, 1}, {3, 1}, {4, 1}, {4, 1}, {3, 1}, {3, 1}, {4, 1}, {4, 1}};
        for (std::size_t i = 0; i < original_save::extra_blocks; ++i)
            out[original_save::field_count + i] = extra[i];
        return out;
    }();

std::uint16_t u16(core::byte_view v, std::size_t at) {
    return static_cast<std::uint16_t>(v[at] | (v[at + 1] << 8));
}
} // namespace

std::array<std::uint16_t, 2> sav_field_shape(field f, std::uint16_t version) {
    if (version == 3) {
        const auto& s = later_shapes[static_cast<std::size_t>(f)];
        return {s.size, s.count};
    }
    const auto& s = shapes[static_cast<std::size_t>(f)];
    return {s.size, s.count};
}

core::result<original_save> parse_sav(core::byte_view file) {
    using core::errc;
    using core::fail;
    if (file.size() < 4)
        return fail(errc::bad_format, core::tr("sav.saved_game_too_short"));
    original_save out;
    out.version = u16(file, 0);
    if (out.version != 1 && out.version != 3)
        return fail(errc::unsupported,
                    core::tr("sav.saved_game_unknown_version", {std::to_string(out.version)}));
    const std::size_t count = u16(file, 2);
    // The cluster's file is its count and the three tables; the save has the same after the
    // version.
    const std::size_t cluster_bytes = 2 + count * 97;
    if (file.size() < 2 + cluster_bytes)
        return fail(errc::bad_format, core::tr("sav.saved_game_cut_short_cluster"));
    auto cluster = parse_cluster(file.subspan(2, cluster_bytes));
    if (!cluster)
        return std::unexpected(cluster.error());
    out.cluster = std::move(*cluster);
    std::size_t at = 2 + cluster_bytes;
    const std::span<const shape> table =
        out.version == 3 ? std::span<const shape>(later_shapes) : std::span<const shape>(shapes);
    for (const auto& s : table) {
        const std::size_t n = static_cast<std::size_t>(s.size) * s.count;
        if (at + n > file.size())
            return fail(errc::bad_format, core::tr("sav.saved_game_cut_short"));
        original_save::block b;
        b.size = s.size, b.count = s.count;
        b.bytes.assign(file.begin() + static_cast<std::ptrdiff_t>(at),
                       file.begin() + static_cast<std::ptrdiff_t>(at + n));
        out.blocks.push_back(std::move(b));
        at += n;
    }
    if (at != file.size())
        return fail(errc::bad_format,
                    core::tr("sav.saved_game_bytes_left_over", {std::to_string(file.size() - at)}));
    return out;
}

core::result<core::byte_vector> write_sav(const original_save& save) {
    using core::errc;
    using core::fail;
    if (save.version != 1 && save.version != 3)
        return fail(errc::unsupported, core::tr("sav.saved_game_cannot_write_version",
                                                {std::to_string(save.version)}));
    const std::span<const shape> table =
        save.version == 3 ? std::span<const shape>(later_shapes) : std::span<const shape>(shapes);
    if (save.blocks.size() != table.size())
        return fail(errc::invalid,
                    core::tr("sav.saved_game_version_save_has",
                             {std::to_string(save.version), std::to_string(table.size()),
                              std::to_string(save.blocks.size())}));
    core::byte_vector out;
    out.push_back(static_cast<std::uint8_t>(save.version & 0xff));
    out.push_back(static_cast<std::uint8_t>(save.version >> 8));
    const auto cluster = write_cluster(save.cluster);
    out.insert(out.end(), cluster.begin(), cluster.end());
    for (std::size_t i = 0; i < table.size(); ++i) {
        const auto& b = save.blocks[i];
        if (b.bytes.size() != static_cast<std::size_t>(table[i].size) * table[i].count)
            return fail(errc::invalid,
                        core::tr("sav.saved_game_block_not_size", {std::to_string(i)}));
        out.insert(out.end(), b.bytes.begin(), b.bytes.end());
    }
    return out;
}

original_save blank_sav(std::uint16_t version) {
    original_save save;
    save.version = version;
    const std::size_t count = version == 3
                                  ? original_save::field_count + original_save::extra_blocks
                                  : original_save::field_count;
    save.blocks.resize(count);
    for (std::size_t f = 0; f < count; ++f) {
        const auto [size, n] = sav_field_shape(static_cast<original_save::field>(f), version);
        save.blocks[f].bytes.assign(std::size_t{size} * n, 0);
    }
    return save;
}

void set_sav_word(original_save& save, original_save::field f, std::size_t index,
                  std::uint16_t value) {
    auto& b = save.blocks[f].bytes;
    if (index * 2 + 1 >= b.size())
        return;
    b[index * 2] = static_cast<std::uint8_t>(value & 0xff);
    b[index * 2 + 1] = static_cast<std::uint8_t>(value >> 8);
}

void set_sav_dword(original_save& save, original_save::field f, std::uint32_t value) {
    auto& b = save.blocks[f].bytes;
    for (std::size_t i = 0; i < 4 && i < b.size(); ++i)
        b[i] = static_cast<std::uint8_t>(value >> (8 * i));
}

std::uint16_t original_save::word(field f, std::size_t index) const {
    const auto& b = blocks[static_cast<std::size_t>(f)];
    return static_cast<std::uint16_t>(b.bytes[index * 2] | (b.bytes[index * 2 + 1] << 8));
}

std::uint8_t original_save::byte(field f, std::size_t index) const {
    return blocks[static_cast<std::size_t>(f)].bytes[index];
}

std::uint32_t original_save::dword(field f) const {
    const auto& b = blocks[static_cast<std::size_t>(f)].bytes;
    return static_cast<std::uint32_t>(b[0] | (b[1] << 8) | (b[2] << 16) |
                                      (static_cast<std::uint32_t>(b[3]) << 24));
}

std::vector<std::uint8_t> original_save::ship_bytes() const {
    std::vector<std::uint8_t> out;
    for (std::size_t g = ship_group_0; g <= ship_group_4; ++g) {
        out.insert(out.end(), blocks[g].bytes.begin(), blocks[g].bytes.end());
        // (The ship's state has a spare byte after its third and fourth groups that is not saved.)
        if (g == ship_group_2 || g == ship_group_3)
            out.push_back(0);
    }
    return out;
}

} // namespace starspeed::formats
