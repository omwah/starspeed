// What `starspeed-pack check` says of the MIDI files a cue plays on the MT-32: that they are there,
// are MIDI files the game reads, and what an MT-32 cannot play as written.
#include "formats/modern/midi.h"
#include "pack/pack_tool.h"
#include "temp_root.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <string>
#include <string_view>
#include <vector>

namespace {

namespace fs = std::filesystem;
using namespace starspeed::tools::pack;
namespace formats = starspeed::formats;

const fs::path source = STARSPEED_SOURCE_DIR;

void write(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

void write_bytes(const fs::path& file, const std::vector<std::uint8_t>& bytes) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary)
        .write(reinterpret_cast<const char*>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
}

/// A copy of the fixture pack, with a tune on the MT-32 named by `cues.json`.
fs::path pack_with_tune(const std::string& name) {
    const fs::path to = starspeed::test_files::temp_root() / name;
    fs::remove_all(to);
    fs::copy(source / "tests/fixtures/pack", to, fs::copy_options::recursive);
    write(to / "cues.json",
          R"({"cues": {"music.title": {"sources": [{"mt32": "music/title.mid", "loop": true}]}}})");
    return to;
}

bool has_problem(const std::vector<problem>& found, bool warning, std::string_view file,
                 std::string_view what) {
    return std::ranges::any_of(found, [&](const problem& p) {
        return p.warning == warning && p.file == file && p.what.find(what) != std::string::npos;
    });
}

std::string all_of(const std::vector<problem>& found) {
    std::string out;
    for (const auto& p : found)
        out += format(p) + "\n";
    return out;
}

/// A song on channels 2 to 9 and the rhythm channel, with one reverb message for the MT-32.
std::vector<std::uint8_t> good_song() {
    formats::midi_track t;
    t.system(0, std::vector<std::uint8_t>{0x41, 0x10, 0x16, 0x12, 0x10, 0x00, 0x01, 0x00, 0x03,
                                          0x00, 0x6C, 0xF7});
    for (int channel = 1; channel < 9; ++channel)
        t.channel(0, 0x90, channel, 60 + channel, 100);
    t.channel(0, 0x99, 9, 36, 100);
    t.channel(960, 0x80, 1, 61, 0);
    const std::vector<formats::midi_track> tracks{t};
    return formats::encode_midi(480, tracks);
}

TEST(pack_mt32_check, a_song_for_the_mt32_passes) {
    const auto pack = pack_with_tune("mt32_good");
    write_bytes(pack / "music/title.mid", good_song());
    const auto found = check_pack(pack);
    EXPECT_TRUE(found.empty()) << all_of(found);
}

TEST(pack_mt32_check, a_song_that_is_missing_or_no_midi_file_fails) {
    const auto missing = pack_with_tune("mt32_missing");
    const auto found = check_pack(missing);
    EXPECT_TRUE(has_problem(found, false, "cues.json", "there is no file 'music/title.mid'"))
        << all_of(found);

    const auto text = pack_with_tune("mt32_text");
    write(text / "music/title.mid", "this is not a MIDI file at all");
    const auto no_midi = check_pack(text);
    EXPECT_TRUE(has_problem(no_midi, false, "music/title.mid", "MIDI")) << all_of(no_midi);

    // Longer than the game plays: a note after ten minutes.
    const auto long_song = pack_with_tune("mt32_long");
    formats::midi_track t;
    t.channel(0, 0x90, 1, 60, 100);
    t.channel(1201 * 480, 0x80, 1, 60, 0);
    const std::vector<formats::midi_track> tracks{t};
    write_bytes(long_song / "music/title.mid", formats::encode_midi(480, tracks));
    const auto too_long = check_pack(long_song);
    EXPECT_TRUE(has_problem(too_long, false, "music/title.mid", "ten minutes")) << all_of(too_long);
}

TEST(pack_mt32_check, a_file_that_is_not_named_midi_is_refused_by_the_cue) {
    const auto pack = pack_with_tune("mt32_wav");
    write(pack / "cues.json",
          R"({"cues": {"music.title": {"sources": [{"mt32": "music/title.wav"}]}}})");
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, false, "cues.json", "MIDI file")) << all_of(found);
}

TEST(pack_mt32_check, tells_of_what_an_mt32_cannot_play_as_written_without_failing) {
    const auto pack = pack_with_tune("mt32_warnings");
    formats::midi_track t;
    for (int channel = 0; channel < 9; ++channel) // (nine channels besides the tenth)
        t.channel(0, 0x90, channel, 60, 100);
    t.system(0, std::vector<std::uint8_t>{0x7E, 0x7F, 0x09, 0x01, 0xF7}); // (a General MIDI reset)
    std::vector<std::uint8_t> long_message(1100, 0x10);
    long_message[0] = 0x41, long_message[2] = 0x16, long_message.back() = 0xF7;
    t.system(0, long_message);
    t.channel(480, 0x80, 0, 60, 0);
    const std::vector<formats::midi_track> tracks{t};
    write_bytes(pack / "music/title.mid", formats::encode_midi(480, tracks));
    const auto found = check_pack(pack);
    EXPECT_TRUE(has_problem(found, true, "music/title.mid", "9 channels")) << all_of(found);
    EXPECT_TRUE(has_problem(found, true, "music/title.mid", "1101 bytes")) << all_of(found);
    EXPECT_TRUE(has_problem(found, true, "music/title.mid", "not for an MT-32")) << all_of(found);
    EXPECT_FALSE(has_errors(found)) << all_of(found);

    // Channel 1 alone: no part plays it unless a message gives it one.
    const auto first = pack_with_tune("mt32_channel_one");
    formats::midi_track one;
    one.channel(0, 0x90, 0, 60, 100);
    one.channel(480, 0x80, 0, 60, 0);
    const std::vector<formats::midi_track> ones{one};
    write_bytes(first / "music/title.mid", formats::encode_midi(480, ones));
    const auto told = check_pack(first);
    EXPECT_TRUE(has_problem(told, true, "music/title.mid", "channel 1")) << all_of(told);
    EXPECT_FALSE(has_errors(told)) << all_of(told);
}

} // namespace
