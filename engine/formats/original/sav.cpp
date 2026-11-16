#include "formats/original/sav.h"

#include "formats/original/cluster.h"

#include <algorithm>

namespace starspeed::formats {

namespace {
using field = original_save::field;

struct shape {
    std::uint16_t size, count;
};
constexpr std::array<shape, original_save::field_count> shapes = {{
    {2, 1}, {2, 1}, {2, 1}, {1, 1}, {1, 1}, {2, 1}, {2, 1}, {4, 1}, {2, 1}, {2, 1}, {2, 1}, {2, 1},
    {2, 1}, {2, 1}, {2, 1}, {2, 3}, {46, 17}, {2, 14}, {2, 4}, {1, 11}, {1, 11}, {2, 33},
    {29, 17}, {23, 17}, {1, 1}, {1, 1}, {1, 1}, {1, 1}, {1, 1}, {1, 1}, {30, 1}, {36, 1},
    {39, 1}, {39, 1}, {21, 1}, {2, 8}, {16, 12}, {16, 13}, {16, 13}, {16, 7}, {16, 10}, {2, 1},
    {4, 1}, {4, 1}, {2, 1}, {4, 1}, {2, 1}, {4, 1}, {2, 1}, {4, 1}, {4, 1}, {1, 1}, {2, 1},
}};
static_assert(shapes.size() == original_save::field_count);

std::uint16_t u16(core::byte_view v, std::size_t at) {
    return static_cast<std::uint16_t>(v[at] | (v[at + 1] << 8));
}
} // namespace

std::array<std::uint16_t, 2> sav_field_shape(field f) {
    const auto& s = shapes[static_cast<std::size_t>(f)];
    return {s.size, s.count};
}

core::result<original_save> parse_sav(core::byte_view file) {
    using core::fail;
    using core::errc;
    if (file.size() < 4)
        return fail(errc::bad_format, "saved game: too short");
    original_save out;
    out.version = u16(file, 0);
    if (out.version != 1)
        return fail(errc::unsupported, "saved game: unknown version " + std::to_string(out.version));
    const std::size_t count = u16(file, 2);
    // The cluster's file is its count and the three tables; the save has the same after the version.
    const std::size_t cluster_bytes = 2 + count * 97;
    if (file.size() < 2 + cluster_bytes)
        return fail(errc::bad_format, "saved game: cut short in the cluster");
    auto cluster = parse_cluster(file.subspan(2, cluster_bytes));
    if (!cluster)
        return std::unexpected(cluster.error());
    out.cluster = std::move(*cluster);
    std::size_t at = 2 + cluster_bytes;
    for (const auto& s : shapes) {
        const std::size_t n = static_cast<std::size_t>(s.size) * s.count;
        if (at + n > file.size())
            return fail(errc::bad_format, "saved game: cut short");
        original_save::block b;
        b.size = s.size, b.count = s.count;
        b.bytes.assign(file.begin() + static_cast<std::ptrdiff_t>(at),
                       file.begin() + static_cast<std::ptrdiff_t>(at + n));
        out.blocks.push_back(std::move(b));
        at += n;
    }
    if (at != file.size())
        return fail(errc::bad_format, "saved game: " + std::to_string(file.size() - at) + " bytes left over");
    return out;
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
    return static_cast<std::uint32_t>(b[0] | (b[1] << 8) | (b[2] << 16) | (static_cast<std::uint32_t>(b[3]) << 24));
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
