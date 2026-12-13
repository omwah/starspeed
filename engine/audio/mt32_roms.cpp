#include "audio/mt32_roms.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <system_error>

#ifdef STARSPEED_HAVE_MT32EMU
#include <mt32emu/c_interface/c_interface.h>
#endif

namespace starspeed::audio {

std::vector<std::filesystem::path> mt32_search_folders(const std::string& named,
                                                       const std::filesystem::path& data_dir,
                                                       const std::filesystem::path& game_dir) {
    std::vector<std::filesystem::path> out;
    if (!named.empty()) {
        std::filesystem::path first = named;
        if (const char* home = std::getenv("HOME"); home && *home && named.starts_with("~/"))
            first = std::filesystem::path(home) / named.substr(2);
        out.push_back(std::move(first));
    }
    if (!data_dir.empty())
        out.push_back(data_dir / "mt32-roms");
    if (!game_dir.empty())
        out.push_back(game_dir);
    return out;
}

namespace {

/// No ROM image is longer.
constexpr std::uintmax_t largest_rom = 2 * 1024 * 1024;

struct machine {
    const char* control;
    bool cm32l; ///< takes the CM-32L's longer PCM ROM
};

/// The control ROMs, the one to be preferred first.
constexpr std::array machines = {
    machine{"ctrl_mt32_1_07", false}, machine{"ctrl_mt32_1_06", false}, machine{"ctrl_mt32_1_05", false},
    machine{"ctrl_mt32_1_04", false}, machine{"ctrl_mt32_bluer", false}, machine{"ctrl_mt32_2_07", false},
    machine{"ctrl_mt32_2_06", false}, machine{"ctrl_mt32_2_04", false}, machine{"ctrl_mt32_2_03", false},
    machine{"ctrl_cm32l_1_02", true}, machine{"ctrl_cm32l_1_00", true}, machine{"ctrl_cm32ln_1_00", true},
};

} // namespace

std::optional<mt32_rom_set> choose_mt32_roms(const std::vector<mt32_rom_file>& files) {
    const auto find = [&](const std::string& id) -> const mt32_rom_file* {
        for (const auto& f : files)
            if (f.id == id)
                return &f;
        return nullptr;
    };
    /// The ROM whole, else its two halves.
    const auto rom = [&](const std::string& whole, const std::string& first,
                         const std::string& second) -> std::vector<std::filesystem::path> {
        if (const auto* f = find(whole))
            return {f->path};
        const auto* a = find(first);
        const auto* b = find(second);
        if (a && b)
            return {a->path, b->path};
        return {};
    };
    for (const auto& m : machines) {
        const std::string id = m.control;
        mt32_rom_set set;
        set.control = rom(id, id + "_a", id + "_b");
        if (set.control.empty())
            continue;
        if (!m.cm32l) {
            set.pcm = rom("pcm_mt32", "pcm_mt32_l", "pcm_mt32_h");
        } else {
            // (The first half of a CM-32L's PCM ROM is the MT-32's whole one, and is known by that name.)
            set.pcm = rom("pcm_cm32l", "pcm_cm32l_l", "pcm_cm32l_h");
            if (set.pcm.empty())
                set.pcm = rom("pcm_cm32l", "pcm_mt32", "pcm_cm32l_h");
        }
        if (set.pcm.empty())
            continue;
        set.name = id + (m.cm32l ? ", pcm_cm32l" : ", pcm_mt32");
        return set;
    }
    return std::nullopt;
}

std::optional<mt32_rom_set> find_mt32_roms(std::span<const std::filesystem::path> directories) {
    for (const auto& directory : directories)
        if (!directory.empty())
            if (auto set = choose_mt32_roms(scan_mt32_roms(directory)))
                return set;
    return std::nullopt;
}

#ifdef STARSPEED_HAVE_MT32EMU

bool mt32_available() { return true; }

std::vector<mt32_rom_file> scan_mt32_roms(const std::filesystem::path& directory) {
    namespace fs = std::filesystem;
    std::vector<fs::path> candidates;
    std::error_code ec;
    const auto list = [&](const fs::path& dir, std::vector<fs::path>* inner) {
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            std::error_code at;
            if (it->is_directory(at)) {
                if (inner)
                    inner->push_back(it->path());
            } else if (it->is_regular_file(at)) {
                const auto size = it->file_size(at);
                if (!at && size > 0 && size <= largest_rom)
                    candidates.push_back(it->path());
            }
        }
        ec.clear();
    };
    std::vector<fs::path> inner;
    list(directory, &inner);
    for (const auto& dir : inner)
        list(dir, nullptr);
    std::sort(candidates.begin(), candidates.end()); // (the same choice every time among copies)

    std::vector<mt32_rom_file> found;
    for (const auto& path : candidates) {
        mt32emu_rom_info info{};
        if (mt32emu_identify_rom_file(&info, path.string().c_str(), nullptr) != MT32EMU_RC_OK)
            continue;
        if (const char* id = info.control_rom_id ? info.control_rom_id : info.pcm_rom_id)
            found.push_back({path, id});
    }
    return found;
}

#else

bool mt32_available() { return false; }

std::vector<mt32_rom_file> scan_mt32_roms(const std::filesystem::path&) { return {}; }

#endif

} // namespace starspeed::audio
