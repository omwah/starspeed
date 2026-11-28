#pragma once

// Finding the ROMs of an MT-32 or CM-32L among the player's files. The program has none of its own.

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace starspeed::audio {

/// A ROM image the synthesiser knows, in one file.
struct mt32_rom_file {
    std::filesystem::path path;
    std::string id; ///< the synthesiser's name for it, such as "ctrl_mt32_1_07" or "pcm_mt32_l"
};

/// What the synthesiser needs: a control ROM and a PCM (sample) ROM, each whole in one file or in two halves.
struct mt32_rom_set {
    std::vector<std::filesystem::path> control;
    std::vector<std::filesystem::path> pcm;
    std::string name; ///< what was found, for a message: "ctrl_mt32_1_07, pcm_mt32"
};

/// Whether this build has the synthesiser at all.
bool mt32_available();

/// The best complete set among the ROM images: an MT-32 of the first generation (the newest of them first), which is
/// what the games' music was written on, then a later MT-32, then a CM-32L.
std::optional<mt32_rom_set> choose_mt32_roms(const std::vector<mt32_rom_file>& files);

/// The ROM images in `directory` and the directories just inside it, told by their contents, whatever their names.
/// Nothing is written. Empty in a build without the synthesiser.
std::vector<mt32_rom_file> scan_mt32_roms(const std::filesystem::path& directory);

/// The set to use from the first of `directories` that holds a complete one; empty names are passed over.
std::optional<mt32_rom_set> find_mt32_roms(std::span<const std::filesystem::path> directories);

} // namespace starspeed::audio
