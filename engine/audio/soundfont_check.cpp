#include "audio/soundfont_check.h"

#include <cstddef>
#include <map>
#include <string>
#include <string_view>

namespace starspeed::audio {

namespace {

/// A little-endian number at `at` (the caller has checked the bytes are there).
std::uint32_t le(std::span<const std::uint8_t> b, std::size_t at, int size) {
    std::uint32_t v = 0;
    for (int i = size - 1; i >= 0; --i)
        v = (v << 8) | b[at + static_cast<std::size_t>(i)];
    return v;
}

/// The chunks of a list's body, by name, or false if one runs past it or a name comes twice.
bool chunks_of(std::span<const std::uint8_t> body,
               std::map<std::string, std::span<const std::uint8_t>>& out) {
    std::size_t at = 0;
    while (at + 8 <= body.size()) {
        const std::string id(reinterpret_cast<const char*>(body.data() + at), 4);
        const std::uint32_t size = le(body, at + 4, 4);
        if (size > body.size() - at - 8 || size % 2 != 0)
            return false;
        if (!out.emplace(id, body.subspan(at + 8, size)).second)
            return false;
        at += 8 + size;
    }
    return at == body.size();
}

/// The answer for a bank that is refused, and why.
core::result<void> refuse(const std::string& why) {
    return core::fail(core::errc::invalid, "the SoundFont " + why);
}

/// A list of records of `size` bytes, ending with a terminal one.
struct records {
    std::span<const std::uint8_t> bytes;
    std::size_t size = 0;
    /// How many records, the terminal one included.
    std::size_t count() const { return bytes.size() / size; }
    /// A field of a record.
    std::uint32_t at(std::size_t record, std::size_t offset, int width) const {
        return le(bytes, record * size + offset, width);
    }
};

/// Checks a list of zones (`bags`) and what they point at: the zones each header gives (at `bag_at`
/// in the header's record), the generators and modulators each zone gives.
core::result<void> check_zones(const records& headers, std::size_t bag_at, const records& bags,
                               const records& gens, const records& mods, std::string_view what) {
    for (std::size_t i = 0; i + 1 < headers.count(); ++i)
        if (headers.at(i, bag_at, 2) > headers.at(i + 1, bag_at, 2))
            return refuse("has " + std::string(what) + " whose zones are out of order");
    if (headers.at(headers.count() - 1, bag_at, 2) >= bags.count())
        return refuse("has " + std::string(what) + " with zones it does not hold");
    for (std::size_t i = 0; i + 1 < bags.count(); ++i)
        if (bags.at(i, 0, 2) > bags.at(i + 1, 0, 2) || bags.at(i, 2, 2) > bags.at(i + 1, 2, 2))
            return refuse("has zones whose generators are out of order");
    if (bags.at(bags.count() - 1, 0, 2) >= gens.count() ||
        bags.at(bags.count() - 1, 2, 2) >= mods.count())
        return refuse("has zones with generators it does not hold");
    return {};
}

} // namespace

core::result<void> check_soundfont(std::span<const std::uint8_t> file) {
    if (file.size() < 12 ||
        std::string_view(reinterpret_cast<const char*>(file.data()), 4) != "RIFF" ||
        std::string_view(reinterpret_cast<const char*>(file.data() + 8), 4) != "sfbk")
        return refuse("is no SoundFont 2 bank");
    const std::uint32_t size = le(file, 4, 4);
    if (size < 4 || size > file.size() - 8)
        return refuse("is cut short");
    std::map<std::string, std::span<const std::uint8_t>> lists, sdta, pdta;
    std::size_t at = 12;
    const std::size_t end = 8 + size;
    while (at + 12 <= end) {
        const std::string id(reinterpret_cast<const char*>(file.data() + at), 4);
        const std::uint32_t length = le(file, at + 4, 4);
        if (length > end - at - 8)
            return refuse("is cut short");
        // (The synthesiser reads parts as they come, so each must be a list of an even length.)
        if (id != "LIST" || length < 4 || length % 2 != 0)
            return refuse("has a part that is not a list of parts");
        if (!lists
                 .emplace(std::string(reinterpret_cast<const char*>(file.data() + at + 8), 4),
                          file.subspan(at + 12, length - 4))
                 .second)
            return refuse("has a part twice");
        at += 8 + length;
    }
    if (at != end)
        return refuse("is cut short");
    if (!lists.contains("sdta") || !lists.contains("pdta") || !chunks_of(lists["sdta"], sdta) ||
        !chunks_of(lists["pdta"], pdta) || !sdta.contains("smpl"))
        return refuse("is cut short or has no samples");
    const std::size_t samples = sdta["smpl"].size() / 2;
    const auto list = [&](const char* name, std::size_t record) -> records {
        const auto at_name = pdta.find(name);
        if (at_name == pdta.end() || at_name->second.size() % record != 0 ||
            at_name->second.size() / record < 1)
            return {};
        return {at_name->second, record};
    };
    const records phdr = list("phdr", 38), pbag = list("pbag", 4), pmod = list("pmod", 10),
                  pgen = list("pgen", 4), inst = list("inst", 22), ibag = list("ibag", 4),
                  imod = list("imod", 10), igen = list("igen", 4), shdr = list("shdr", 46);
    for (const auto* r : {&phdr, &pbag, &pmod, &pgen, &inst, &ibag, &imod, &igen, &shdr})
        if (r->size == 0)
            return refuse("lacks a part, or has one of the wrong size");
    if (phdr.count() < 2 || inst.count() < 2 || shdr.count() < 2)
        return refuse("has no preset, instrument or sample");
    if (auto zones = check_zones(phdr, 24, pbag, pgen, pmod, "presets"); !zones)
        return zones;
    if (auto zones = check_zones(inst, 20, ibag, igen, imod, "instruments"); !zones)
        return zones;
    constexpr std::uint32_t instrument = 41, sample_id = 53, end_offset = 1, end_coarse_offset = 12;
    for (const auto* gens : {&pgen, &igen})
        for (std::size_t i = 0; i < gens->count(); ++i) {
            const auto oper = gens->at(i, 0, 2);
            const auto amount = gens->at(i, 2, 2);
            if (gens == &pgen && oper == instrument && amount + 1 >= inst.count())
                return refuse("names an instrument it does not have");
            if (gens == &igen && oper == sample_id && amount + 1 >= shdr.count())
                return refuse("names a sample it does not have");
            if ((oper == end_offset || oper == end_coarse_offset) && amount != 0 && amount < 0x8000)
                return refuse("moves the end of a sample later");
        }
    for (std::size_t i = 0; i + 1 < shdr.count(); ++i) {
        const auto start = shdr.at(i, 20, 4), stop = shdr.at(i, 24, 4);
        const auto loop_start = shdr.at(i, 28, 4), loop_end = shdr.at(i, 32, 4);
        if (start > stop || stop >= samples || loop_end > stop || loop_start > loop_end ||
            (loop_end > 0 && loop_start < start))
            return refuse("has a sample outside its sample data");
        if (shdr.at(i, 36, 4) == 0)
            return refuse("has a sample with no rate");
    }
    return {};
}

} // namespace starspeed::audio
