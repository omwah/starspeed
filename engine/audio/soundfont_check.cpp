#include "audio/soundfont_check.h"

#include "core/words.h"

#include <algorithm>
#include <cstddef>
#include <initializer_list>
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
    return core::fail(core::errc::invalid, core::tr("soundfont_check.soundfont", {why}));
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
            return refuse(
                core::tr("soundfont_check.has_whose_zones_out_order", {std::string(what)}));
    if (headers.at(headers.count() - 1, bag_at, 2) >= bags.count())
        return refuse(core::tr("soundfont_check.has_zones_does_not_hold", {std::string(what)}));
    for (std::size_t i = 0; i + 1 < bags.count(); ++i)
        if (bags.at(i, 0, 2) > bags.at(i + 1, 0, 2) || bags.at(i, 2, 2) > bags.at(i + 1, 2, 2))
            return refuse(core::tr("soundfont_check.has_zones_whose_generators_out"));
    if (bags.at(bags.count() - 1, 0, 2) >= gens.count() ||
        bags.at(bags.count() - 1, 2, 2) >= mods.count())
        return refuse(core::tr("soundfont_check.has_zones_generators_does_not"));
    return {};
}

} // namespace

core::result<void> check_soundfont(std::span<const std::uint8_t> file) {
    if (file.size() < 12 ||
        std::string_view(reinterpret_cast<const char*>(file.data()), 4) != "RIFF" ||
        std::string_view(reinterpret_cast<const char*>(file.data() + 8), 4) != "sfbk")
        return refuse(core::tr("soundfont_check.no_soundfont_2_bank"));
    const std::uint32_t size = le(file, 4, 4);
    if (size < 4 || size > file.size() - 8)
        return refuse(core::tr("soundfont_check.cut_short"));
    std::map<std::string, std::span<const std::uint8_t>> lists, sdta, pdta;
    std::size_t at = 12;
    const std::size_t end = 8 + size;
    while (at + 12 <= end) {
        const std::string id(reinterpret_cast<const char*>(file.data() + at), 4);
        const std::uint32_t length = le(file, at + 4, 4);
        if (length > end - at - 8)
            return refuse(core::tr("soundfont_check.cut_short"));
        // (The synthesiser reads parts as they come, so each must be a list of an even length.)
        if (id != "LIST" || length < 4 || length % 2 != 0)
            return refuse(core::tr("soundfont_check.has_part_not_list_parts"));
        if (!lists
                 .emplace(std::string(reinterpret_cast<const char*>(file.data() + at + 8), 4),
                          file.subspan(at + 12, length - 4))
                 .second)
            return refuse(core::tr("soundfont_check.has_part_twice"));
        at += 8 + length;
    }
    if (at != end)
        return refuse(core::tr("soundfont_check.cut_short"));
    if (!lists.contains("sdta") || !lists.contains("pdta") || !chunks_of(lists["sdta"], sdta) ||
        !chunks_of(lists["pdta"], pdta) || !sdta.contains("smpl"))
        return refuse(core::tr("soundfont_check.cut_short_has_no_samples"));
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
            return refuse(core::tr("soundfont_check.lacks_part_has_one_wrong"));
    if (phdr.count() < 2 || inst.count() < 2 || shdr.count() < 2)
        return refuse(core::tr("soundfont_check.has_no_preset_instrument_sample"));
    if (auto zones = check_zones(phdr, 24, pbag, pgen, pmod, "presets"); !zones)
        return zones;
    if (auto zones = check_zones(inst, 20, ibag, igen, imod, "instruments"); !zones)
        return zones;
    constexpr std::uint32_t instrument = 41, sample_id = 53;
    // How far the generators can move a sample's end and its loop's end, either way. A preset's and
    // an instrument's zones add up, so the widest of each is taken (fine offsets count one sample,
    // coarse ones 32768).
    struct reach {
        std::int64_t later = 0, earlier = 0;
    };
    const auto widest = [](const records& gens, std::uint32_t fine, std::uint32_t coarse) {
        std::int64_t most[2] = {0, 0}, least[2] = {0, 0};
        for (std::size_t i = 0; i < gens.count(); ++i) {
            const auto oper = gens.at(i, 0, 2);
            const auto amount = static_cast<std::int16_t>(gens.at(i, 2, 2));
            const int which = oper == fine ? 0 : oper == coarse ? 1 : -1;
            if (which < 0)
                continue;
            most[which] = std::max<std::int64_t>(most[which], amount);
            least[which] = std::min<std::int64_t>(least[which], amount);
        }
        return reach{most[0] + most[1] * 32768, -(least[0] + least[1] * 32768)};
    };
    const auto both = [&](std::uint32_t fine, std::uint32_t coarse) {
        const auto p = widest(pgen, fine, coarse), i = widest(igen, fine, coarse);
        return reach{p.later + i.later, p.earlier + i.earlier};
    };
    const reach end_moves = both(1, 12), loop_end_moves = both(3, 50);
    for (const auto* gens : {&pgen, &igen})
        for (std::size_t i = 0; i < gens->count(); ++i) {
            const auto oper = gens->at(i, 0, 2);
            const auto amount = gens->at(i, 2, 2);
            if (gens == &pgen && oper == instrument && amount + 1 >= inst.count())
                return refuse(core::tr("soundfont_check.names_instrument_does_not_have"));
            if (gens == &igen && oper == sample_id && amount + 1 >= shdr.count())
                return refuse(core::tr("soundfont_check.names_sample_does_not_have"));
        }
    // The synthesiser reads the sample after the one it plays, so a sample (and its loop) must end
    // at least two before the end of the data, however the generators move it, and not at its
    // start.
    for (std::size_t i = 0; i + 1 < shdr.count(); ++i) {
        const std::int64_t start = shdr.at(i, 20, 4), stop = shdr.at(i, 24, 4);
        const std::int64_t loop_start = shdr.at(i, 28, 4), loop_end = shdr.at(i, 32, 4);
        const auto last = static_cast<std::int64_t>(samples) - 2;
        if (start > stop || loop_end > stop || loop_start > loop_end ||
            (loop_end > 0 && loop_start < start))
            return refuse(core::tr("soundfont_check.has_sample_outside_sample_data"));
        if (stop + end_moves.later > last || stop - end_moves.earlier < 1)
            return refuse(core::tr("soundfont_check.has_sample_can_end_outside"));
        if (loop_end + loop_end_moves.later > last ||
            (loop_end_moves.earlier > 0 && loop_end - loop_end_moves.earlier < 1))
            return refuse(core::tr("soundfont_check.has_loop_can_end_outside"));
        if (shdr.at(i, 36, 4) == 0)
            return refuse(core::tr("soundfont_check.has_sample_no_rate"));
    }
    return {};
}

} // namespace starspeed::audio
