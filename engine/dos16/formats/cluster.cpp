#include "dos16/formats/cluster.h"

#include "core/words.h"

namespace starspeed::formats {

using core::errc;
using core::fail;

namespace {
constexpr std::size_t system_size = 50, state_size = 36, occupant_size = 11;
constexpr std::size_t name_offset = 14, name_size = 30;
} // namespace

core::result<content::cluster> parse_cluster(core::byte_view file) {
    core::byte_reader r(file);
    const std::size_t count = r.u16();
    if (!r.ok())
        return fail(errc::bad_format, core::tr("cluster.cluster_file_shorter_than_count"));
    const std::size_t expected = 2 + count * (system_size + state_size + occupant_size);
    if (file.size() != expected) {
        return fail(errc::bad_format, core::tr("cluster.cluster_size_does_not_match",
                                               {std::to_string(file.size()), std::to_string(count),
                                                std::to_string(expected)}));
    }
    content::cluster c;
    c.systems.resize(count);
    for (auto& s : c.systems) {
        const auto rec = r.bytes(system_size);
        core::byte_reader h(rec);
        s.x = static_cast<std::int16_t>(h.u16());
        s.y = static_cast<std::int16_t>(h.u16());
        s.z = static_cast<std::int16_t>(h.u16());
        for (auto& b : s.header_reserved)
            b = h.u8();
        s.species = h.u8();
        for (auto& b : s.header_fields)
            b = h.u8();
        // The name field is NUL-terminated text followed by padding.
        std::string name;
        for (std::size_t i = 0; i < name_size; ++i) {
            const char ch = static_cast<char>(rec[name_offset + i]);
            if (ch == '\0')
                break;
            name += ch;
        }
        s.name = std::move(name);
        for (std::size_t i = 0; i < 6; ++i)
            s.trailer[i] = rec[name_offset + name_size + i];
    }
    for (auto& s : c.systems) {
        const auto rec = r.bytes(state_size);
        std::copy(rec.begin(), rec.end(), s.state.begin());
    }
    for (auto& s : c.systems) {
        const auto rec = r.bytes(occupant_size);
        s.deposits.assign(rec.begin(), rec.end());
    }
    return c;
}

core::byte_vector write_cluster(const content::cluster& c) {
    core::byte_vector out;
    auto put16 = [&](std::uint16_t v) {
        out.push_back(static_cast<std::uint8_t>(v)),
            out.push_back(static_cast<std::uint8_t>(v >> 8));
    };
    put16(static_cast<std::uint16_t>(c.systems.size()));
    for (const auto& s : c.systems) {
        put16(static_cast<std::uint16_t>(s.x)), put16(static_cast<std::uint16_t>(s.y)),
            put16(static_cast<std::uint16_t>(s.z));
        out.insert(out.end(), s.header_reserved.begin(), s.header_reserved.end());
        out.push_back(s.species);
        out.insert(out.end(), s.header_fields.begin(), s.header_fields.end());
        std::string field = s.name.substr(0, name_size - 1);
        field += '\0';
        field.resize(name_size, ' '); // the original pads with spaces after the terminator
        out.insert(out.end(), field.begin(), field.end());
        out.insert(out.end(), s.trailer.begin(), s.trailer.end());
    }
    for (const auto& s : c.systems)
        out.insert(out.end(), s.state.begin(), s.state.end());
    for (const auto& s : c.systems)
        for (std::size_t i = 0; i < occupant_size; ++i) // (the file has eleven, none or not)
            out.push_back(i < s.deposits.size() ? s.deposits[i] : std::uint8_t{0xFF});
    return out;
}

} // namespace starspeed::formats
