// The Long Ebb's files, judged as the pack tool judges any pack: every file reads, and every art and
// audio file is in the provenance ledger with the hash it has.
//
// The ledger (ASSETS.toml) is a record of where the pictures, models and sounds come from, so it lists
// those and nothing else. Which files they are is defined once, in tools/art_and_audio.toml, which the
// ledger's scripts read too (tools/art_and_audio.py). A test, a tool, a document, a layout, a rules or a
// words file is not in the ledger, and changing one cannot fail this test.
#include "pack/pack_tool.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <string>
#include <string_view>
#include <toml++/toml.hpp>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;
using namespace starspeed::tools::pack;

const fs::path game = fs::path(STARSPEED_SOURCE_DIR) / "games/long_ebb";

/// A directory and the extensions (lower case, with the dot) of the art and audio files in it.
struct rule {
    std::string directory;
    std::vector<std::string> extensions;
};

/// The rules of tools/art_and_audio.toml in the game in `dir`.
std::vector<rule> rules_of(const fs::path& dir) {
    std::vector<rule> out;
    const auto table = toml::parse_file((dir / "tools/art_and_audio.toml").string());
    const auto* const list = table["rule"].as_array();
    if (!list)
        return out;
    for (const auto& item : *list) {
        const auto* const t = item.as_table();
        if (!t)
            continue;
        rule r;
        r.directory = (*t)["directory"].value_or(std::string());
        if (const auto* const e = (*t)["extensions"].as_array())
            for (const auto& x : *e)
                r.extensions.push_back(x.value_or(std::string()));
        out.push_back(std::move(r));
    }
    return out;
}

/// Whether `path` (in the game, written with '/') is art or audio by `rules`: inside a rule's directory
/// and with one of its extensions.
bool is_art_or_audio(const std::string& path, const std::vector<rule>& rules) {
    const auto dot = path.rfind('.');
    if (dot == std::string::npos)
        return false;
    std::string extension = path.substr(dot);
    std::ranges::transform(extension, extension.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return std::ranges::any_of(rules, [&](const rule& r) {
        return path.starts_with(r.directory + "/") &&
               std::ranges::find(r.extensions, extension) != r.extensions.end();
    });
}

/// The licence a file of the game must be under: CC0 1.0, but the General MIDI bank, cut down from
/// MuseScore's MS Basic, keeps that bank's MIT licence (see the game's LICENSE), and so do the composed
/// pieces' recordings, played on MS Basic's samples. The ledger allows both, so this is what holds MIT
/// to those files.
std::string licence_for(const std::string& path) {
    constexpr std::string_view mit[] = {"music/ebb.sf2",
                                        "audio/title_gm.ogg",
                                        "audio/talk_vellid_gm.ogg",
                                        "audio/talk_orrow_gm.ogg",
                                        "audio/talk_sesh_gm.ogg",
                                        "audio/talk_warden_gm.ogg",
                                        "audio/ending_wintering_gm.ogg",
                                        "audio/ending_cast_off_gm.ogg",
                                        "audio/ending_fair_wind_gm.ogg",
                                        "audio/flight_early_gm.ogg",
                                        "audio/flight_middle_gm.ogg",
                                        "audio/flight_late_gm.ogg",
                                        "audio/fight_early_gm.ogg",
                                        "audio/fight_middle_gm.ogg",
                                        "audio/fight_late_gm.ogg"};
    return std::ranges::find(mit, path) != std::end(mit) ? "MIT" : "CC0-1.0";
}

/// What the provenance check says of the art and audio in `dir` against `ledger`: its problems but the
/// ones that a file outside the definition is not listed, and the ones that name a file the ledger lists
/// though it is not art or audio, or under another licence than licence_for gives.
std::vector<problem> art_and_audio_problems(const fs::path& dir, const fs::path& ledger) {
    const auto rules = rules_of(dir);
    std::vector<problem> out;
    for (const auto& p : check_provenance(dir, ledger))
        if (p.what != "this file is not listed in the ledger" || is_art_or_audio(p.file, rules))
            out.push_back(p);
    const auto table = toml::parse_file(ledger.string());
    if (const auto* const list = table["file"].as_array())
        for (const auto& item : *list)
            if (const auto* const t = item.as_table())
                if (const auto path = (*t)["path"].value<std::string>()) {
                    if (!is_art_or_audio(*path, rules))
                        out.push_back({*path, "(file)", "the ledger lists this file, and it is not art or audio"});
                    if ((*t)["licence"].value_or(std::string()) != licence_for(*path))
                        out.push_back({*path, "licence", "must be " + licence_for(*path)});
                }
    return out;
}

/// The problems found, one to a line, for a failure's message.
std::string told(const std::vector<problem>& found) {
    std::string out;
    for (const auto& p : found)
        out += format(p) + "\n";
    return out;
}

/// Writes `text` to `path`, making its folders.
void write(const fs::path& path, std::string_view text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

} // namespace

TEST(long_ebb_pack, passes_the_pack_check) {
    // (Its tools' and tests' own tables lie where no run reads them, and the folder judgement
    // warns of them, and of the costume only a script names, scripts/bridge.lua: nothing else is
    // told.)
    const std::vector<std::string> own = {"content/ships.json", "content/stations.json",
                                          "words/screens.json",
                                          "sprites/automaton_porter_loaded.json"};
    auto found = check_pack(game);
    for (const auto& file : own) {
        const auto told_of = [&](const problem& p) { return p.warning && p.file == file; };
        EXPECT_EQ(std::erase_if(found, told_of), 1u) << file;
    }
    EXPECT_TRUE(found.empty()) << told(found);
}

TEST(long_ebb_pack, lists_every_file_in_its_provenance_ledger_with_the_hash_it_has) {
    const auto found = art_and_audio_problems(game, game / "ASSETS.toml");
    EXPECT_TRUE(found.empty()) << told(found);
}

TEST(long_ebb_pack, takes_art_and_audio_by_directory_and_extension) {
    const auto rules = rules_of(game);
    EXPECT_FALSE(rules.empty());
    for (const char* art :
         {"pictures/cockpit.png", "pictures/systems/harbour.png", "scenes/2d/warden.png",
          "fonts/body.png", "models/hammer.glb", "audio/lance.wav", "music/title_gm.mid",
          "music/bank.sf2", "pictures/UPPER.PNG"})
        EXPECT_TRUE(is_art_or_audio(art, rules)) << art;
    for (const char* other : {"README.md", "LICENSE", "ASSETS.toml", "tests/long_ebb_pack_test.cpp",
                              "tools/pictures.py", "tools/palette.json", "tools/art_and_audio.toml",
                              "layouts/cockpit.json", "rules/fights.json", "words/warden.json",
                              "dialog/vellid.json", "scenes/2d/warden.json", "pictures/sheets.cuts.json",
                              "fonts/body.json", "models/ships.json", "content/ships.json",
                              "scripts/fights.lua", "tools/build/pictures/x.png", "music", "png"})
        EXPECT_FALSE(is_art_or_audio(other, rules)) << other;
}

TEST(long_ebb_pack, asks_of_a_ledger_the_art_and_audio_and_not_the_other_files) {
    const auto dir = fs::temp_directory_path() / "long_ebb_pack_test_scope";
    fs::remove_all(dir);
    write(dir / "tools/art_and_audio.toml", "[[rule]]\ndirectory = \"pictures\"\nextensions = [\".png\"]\n");
    write(dir / "pictures/a.png", "a");
    write(dir / "tests/some_test.cpp", "a test");
    write(dir / "tools/some_tool.py", "a tool");
    write(dir / "README.md", "a document");
    const std::string ledger_head = "[ledger]\nversion = 1\nallowed = [\"CC0-1.0\"]\n";
    // the hash of "a"
    const std::string listed = "[[file]]\npath = \"pictures/a.png\"\ngenerator = \"by hand\"\nlicence = \"CC0-1.0\"\n"
                               "sha256 = \"ca978112ca1bbdcafac231b39a23dc4da786eff8147c4e72b9807785afee48bb\"\n";

    write(dir / "ASSETS.toml", ledger_head + listed);
    EXPECT_TRUE(art_and_audio_problems(dir, dir / "ASSETS.toml").empty());

    // an art file that is not listed, and one whose hash has changed, are told
    write(dir / "ASSETS.toml", ledger_head);
    auto found = art_and_audio_problems(dir, dir / "ASSETS.toml");
    ASSERT_EQ(found.size(), 1u) << told(found);
    EXPECT_EQ(found[0].file, "pictures/a.png");
    write(dir / "pictures/a.png", "b");
    write(dir / "ASSETS.toml", ledger_head + listed);
    found = art_and_audio_problems(dir, dir / "ASSETS.toml");
    ASSERT_EQ(found.size(), 1u) << told(found);
    EXPECT_EQ(found[0].place, "sha256");

    // a file that is not art or audio is not asked for, and listed it is told
    write(dir / "pictures/a.png", "a");
    write(dir / "tests/some_test.cpp", "a test, changed");
    EXPECT_TRUE(art_and_audio_problems(dir, dir / "ASSETS.toml").empty());
    write(dir / "ASSETS.toml",
          ledger_head + listed +
              "[[file]]\npath = \"README.md\"\ngenerator = \"by hand\"\nlicence = \"CC0-1.0\"\n"
              "sha256 = \"0000000000000000000000000000000000000000000000000000000000000000\"\n");
    found = art_and_audio_problems(dir, dir / "ASSETS.toml");
    EXPECT_TRUE(std::ranges::any_of(found, [](const problem& p) {
        return p.file == "README.md" && p.what == "the ledger lists this file, and it is not art or audio";
    })) << told(found);

    // MIT, though the ledger allows it, is the General MIDI bank's (and its recordings'): on any
    // other file it is told,
    // and so is the bank under another licence.
    const std::string both = "[ledger]\nversion = 1\nallowed = [\"CC0-1.0\", \"MIT\"]\n";
    write(dir / "tools/art_and_audio.toml", "[[rule]]\ndirectory = \"pictures\"\nextensions = [\".png\"]\n"
                                            "[[rule]]\ndirectory = \"music\"\nextensions = [\".sf2\"]\n");
    write(dir / "music/ebb.sf2", "a");
    const auto bank = [](std::string_view licence) {
        return "[[file]]\npath = \"music/ebb.sf2\"\ngenerator = \"by hand\"\nlicence = \"" + std::string(licence) +
               "\"\nsha256 = \"ca978112ca1bbdcafac231b39a23dc4da786eff8147c4e72b9807785afee48bb\"\n";
    };
    write(dir / "ASSETS.toml", both + listed + bank("MIT"));
    found = art_and_audio_problems(dir, dir / "ASSETS.toml");
    EXPECT_TRUE(found.empty()) << told(found);
    std::string elsewhere = listed;
    elsewhere.replace(elsewhere.find("CC0-1.0"), 7, "MIT");
    write(dir / "ASSETS.toml", both + elsewhere + bank("MIT"));
    found = art_and_audio_problems(dir, dir / "ASSETS.toml");
    ASSERT_EQ(found.size(), 1u) << told(found);
    EXPECT_EQ(found[0].file, "pictures/a.png");
    EXPECT_EQ(found[0].place, "licence");
    write(dir / "ASSETS.toml", both + listed + bank("CC0-1.0"));
    found = art_and_audio_problems(dir, dir / "ASSETS.toml");
    ASSERT_EQ(found.size(), 1u) << told(found);
    EXPECT_EQ(found[0].file, "music/ebb.sf2");
    EXPECT_EQ(found[0].place, "licence");
    fs::remove_all(dir);
}
