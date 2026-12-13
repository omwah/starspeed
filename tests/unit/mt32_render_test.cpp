// The MT-32 render tool: its arguments, the places the ROMs are looked for, the WAV it writes, what
// it says of a file it cannot read, and (only where the player's own ROMs are named in
// STARSPEED_MT32_ROMS) a render of a C major scale.
#include "formats/modern/midi.h"
#include "audio/mt32_roms.h"
#include "mt32_render/mt32_render.h"
#include "temp_root.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
using namespace starspeed::tools::mt32_render;
namespace core = starspeed::core;
namespace formats = starspeed::formats;

core::byte_vector read_file(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return core::byte_vector((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

void write_file(const fs::path& file, const core::byte_vector& bytes) {
    fs::create_directories(file.parent_path());
    std::ofstream out(file, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

/// The notes of C major from middle C up, a quarter note each at 120 beats a minute, on the
/// channel an MT-32 plays its first part on.
core::byte_vector scale() {
    formats::midi_track track;
    track.channel(0, 0xC0, 1, 0);
    std::uint32_t at = 0;
    for (const int key : {60, 62, 64, 65, 67, 69, 71, 72}) {
        track.channel(at, 0x90, 1, key, 100);
        track.channel(at + 400, 0x80, 1, key, 0);
        at += 480;
    }
    const std::vector<formats::midi_track> tracks{track};
    return formats::encode_midi(480, tracks, at);
}

std::vector<std::string> args_of(std::initializer_list<const char*> list) {
    return {list.begin(), list.end()};
}

TEST(mt32_render_args, read_the_two_files_and_the_options) {
    const auto a = args_of({"in.mid", "out.wav"});
    const auto plain = parse_args(a);
    ASSERT_TRUE(plain) << plain.error().message;
    EXPECT_EQ(plain->input, "in.mid");
    EXPECT_EQ(plain->output, "out.wav");
    EXPECT_EQ(plain->rate, 44100);
    EXPECT_FALSE(plain->seconds);
    EXPECT_FALSE(plain->roms);

    const auto b = args_of({"--roms", "/roms", "a.mid", "--seconds", "12.5", "b.wav", "--rate", "32000"});
    const auto full = parse_args(b);
    ASSERT_TRUE(full) << full.error().message;
    EXPECT_EQ(*full->roms, fs::path("/roms"));
    EXPECT_EQ(full->input, "a.mid");
    EXPECT_EQ(full->output, "b.wav");
    EXPECT_EQ(*full->seconds, 12.5);
    EXPECT_EQ(full->rate, 32000);
}

TEST(mt32_render_args, refuse_what_is_missing_unknown_or_out_of_range) {
    const auto refused = [](std::initializer_list<const char*> list) {
        const auto given = args_of(list);
        const auto read = parse_args(given);
        return read ? std::string() : read.error().message;
    };
    EXPECT_NE(refused({}).find("MIDI file"), std::string::npos);
    EXPECT_NE(refused({"in.mid"}).find("MIDI file"), std::string::npos);
    EXPECT_NE(refused({"a.mid", "b.wav", "c"}).find("one MIDI file"), std::string::npos);
    EXPECT_NE(refused({"a.mid", "b.wav", "--loud"}).find("--loud"), std::string::npos);
    EXPECT_NE(refused({"a.mid", "b.wav", "--rate"}).find("needs a value"), std::string::npos);
    EXPECT_NE(refused({"a.mid", "b.wav", "--rate", "100"}).find("--rate"), std::string::npos);
    EXPECT_NE(refused({"a.mid", "b.wav", "--rate", "44100.5"}).find("--rate"), std::string::npos);
    EXPECT_NE(refused({"a.mid", "b.wav", "--rate", "fast"}).find("--rate"), std::string::npos);
    EXPECT_NE(refused({"a.mid", "b.wav", "--seconds", "0"}).find("--seconds"), std::string::npos);
    EXPECT_NE(refused({"a.mid", "b.wav", "--seconds", "100000"}).find("--seconds"), std::string::npos);
    EXPECT_NE(refused({"a.mid", "b.wav", "--seconds", "nan"}).find("--seconds"), std::string::npos);
    EXPECT_NE(refused({"a.mid", "b.wav", "--roms", ""}).find("--roms"), std::string::npos);
}

TEST(mt32_render_args, name_the_folders_the_roms_are_looked_for_in_by_order) {
    options plain;
    EXPECT_EQ(rom_folders(plain, "", "", ""), std::vector<fs::path>{});
    EXPECT_EQ(rom_folders(plain, "/env", "/set", "/data"),
              (std::vector<fs::path>{"/env", "/set", fs::path("/data") / "mt32-roms"}));
    EXPECT_EQ(rom_folders(plain, "", "/set", "/data"),
              (std::vector<fs::path>{"/set", fs::path("/data") / "mt32-roms"}));
    options named;
    named.roms = "/mine";
    EXPECT_EQ(rom_folders(named, "/env", "/set", "/data"), std::vector<fs::path>{"/mine"});
}

TEST(mt32_render_wav, is_a_16_bit_stereo_file_of_the_frames) {
    const std::vector<std::int16_t> frames{1, -2, 300, -400};
    const auto wav = stereo_wav(frames, 44100);
    ASSERT_EQ(wav.size(), 44u + 8u);
    EXPECT_EQ(std::string(wav.begin(), wav.begin() + 4), "RIFF");
    EXPECT_EQ(std::string(wav.begin() + 8, wav.begin() + 16), "WAVEfmt ");
    EXPECT_EQ(wav[22], 2); // (channels)
    EXPECT_EQ(wav[24] | wav[25] << 8, 44100);
    EXPECT_EQ(wav[34], 16); // (bits)
    EXPECT_EQ(wav[40], 8);  // (the bytes of the data)
    EXPECT_EQ(wav[44], 1);
    EXPECT_EQ(wav[46], 0xFE); // (-2 as 16 bits: FE FF)
    EXPECT_EQ(wav[47], 0xFF);
    EXPECT_EQ(wav[50], 0x70); // (-400: FE70)
    EXPECT_EQ(wav[51], 0xFE);
}

class mt32_render_files : public ::testing::Test {
protected:
    void SetUp() override {
        dir = starspeed::test_files::temp_root() / "mt32_render";
        fs::remove_all(dir);
        fs::create_directories(dir / "roms");
    }
    int run_with(std::initializer_list<const char*> list) {
        const auto given = args_of(list);
        out.str(""), err.str("");
        return run(given, out, err);
    }
    fs::path dir;
    std::ostringstream out, err;
};

TEST_F(mt32_render_files, a_bad_command_line_exits_with_2_and_says_how_it_is_used) {
    EXPECT_EQ(run_with({}), 2);
    EXPECT_NE(err.str().find("usage:"), std::string::npos) << err.str();
    EXPECT_EQ(run_with({"--help"}), 0);
    EXPECT_NE(out.str().find("not shipped"), std::string::npos);
}

TEST_F(mt32_render_files, a_file_that_cannot_be_read_or_is_no_midi_file_exits_with_2) {
    const auto roms = (dir / "roms").string();
    const auto wav = (dir / "out.wav").string();
    EXPECT_EQ(run_with({"--roms", roms.c_str(), (dir / "absent.mid").string().c_str(), wav.c_str()}), 2);
    EXPECT_NE(err.str().find("cannot be read"), std::string::npos) << err.str();
    EXPECT_NE(err.str().find("absent.mid"), std::string::npos) << err.str();

    write_file(dir / "text.mid", {'n', 'o', 't', ' ', 'm', 'i', 'd', 'i'});
    EXPECT_EQ(run_with({"--roms", roms.c_str(), (dir / "text.mid").string().c_str(), wav.c_str()}), 2);
    EXPECT_NE(err.str().find("MIDI"), std::string::npos) << err.str();
    EXPECT_FALSE(fs::exists(dir / "out.wav"));
}

TEST_F(mt32_render_files, roms_that_are_not_there_exit_with_2_and_say_they_are_the_players_own) {
    write_file(dir / "scale.mid", scale());
    const auto roms = (dir / "roms").string();
    const auto in = (dir / "scale.mid").string();
    const auto wav = (dir / "out.wav").string();
    EXPECT_EQ(run_with({"--roms", roms.c_str(), in.c_str(), wav.c_str()}), 2);
    EXPECT_NE(err.str().find("ROMs"), std::string::npos) << err.str();
    EXPECT_NE(err.str().find("not shipped"), std::string::npos) << err.str();
    EXPECT_NE(err.str().find(roms), std::string::npos) << err.str();
    EXPECT_FALSE(fs::exists(dir / "out.wav"));
}

// Only with the player's ROMs: they are not in any repository, so the test names them itself.
TEST_F(mt32_render_files, renders_a_scale_through_the_emulated_mt32) {
    const char* roms = std::getenv("STARSPEED_MT32_ROMS");
    if (!roms || !*roms)
        GTEST_SKIP() << "STARSPEED_MT32_ROMS is not set";
    write_file(dir / "scale.mid", scale());
    const auto in = (dir / "scale.mid").string();
    const auto wav = (dir / "scale.wav").string();
    const int status = run_with({"--roms", roms, in.c_str(), wav.c_str()});
    if (status == 2 && err.str().find("synthesiser") != std::string::npos)
        GTEST_SKIP() << err.str(); // (a build without the emulator)
    ASSERT_EQ(status, 0) << err.str();
    const auto file = read_file(dir / "scale.wav");
    ASSERT_GT(file.size(), 44u);
    // Eight quarter notes at 120 beats a minute are four seconds, and three more of what rings on.
    const auto frames = (file.size() - 44) / 4;
    EXPECT_EQ(frames, 7u * 44100u);
    EXPECT_NE(out.str().find("peak level:"), std::string::npos) << out.str();
    EXPECT_NE(out.str().find("most partials"), std::string::npos) << out.str();
    int peak = 0;
    for (std::size_t i = 44; i + 1 < file.size(); i += 2)
        peak = std::max(peak, std::abs(static_cast<std::int16_t>(file[i] | file[i + 1] << 8)));
    EXPECT_GT(peak, 1000) << out.str(); // (it sounds)
    EXPECT_EQ(out.str().find("nothing is heard"), std::string::npos) << out.str();

    // An asked-for length is the length: two seconds.
    EXPECT_EQ(run_with({"--roms", roms, in.c_str(), wav.c_str(), "--seconds", "2", "--rate", "22050"}), 0)
        << err.str();
    EXPECT_EQ((read_file(dir / "scale.wav").size() - 44) / 4, 2u * 22050u);
}

TEST_F(mt32_render_files, an_output_that_is_the_input_file_is_refused_and_the_file_is_left_alone) {
    write_file(dir / "scale.mid", scale());
    const auto in = (dir / "scale.mid").string();
    const auto before = fs::file_size(dir / "scale.mid");
    EXPECT_EQ(run_with({"--roms", (dir / "roms").string().c_str(), in.c_str(), in.c_str()}), 2);
    EXPECT_NE(err.str().find("is the input file"), std::string::npos) << err.str();
    EXPECT_EQ(fs::file_size(dir / "scale.mid"), before);
    // The same file by another way of writing its name.
    const auto roundabout = (dir / "roms" / ".." / "scale.mid").string();
    EXPECT_EQ(run_with({"--roms", (dir / "roms").string().c_str(), in.c_str(), roundabout.c_str()}), 2);
    EXPECT_EQ(fs::file_size(dir / "scale.mid"), before);
}

TEST_F(mt32_render_files, a_wav_that_cannot_be_written_exits_with_2_and_leaves_no_half_file) {
    const char* roms = std::getenv("STARSPEED_MT32_ROMS");
    if (!roms || !*roms)
        GTEST_SKIP() << "STARSPEED_MT32_ROMS is not set";
    write_file(dir / "scale.mid", scale());
    const auto in = (dir / "scale.mid").string();
    const auto wav = (dir / "no_such_folder" / "out.wav").string();
    EXPECT_EQ(run_with({"--roms", roms, in.c_str(), wav.c_str(), "--seconds", "1"}), 2);
    EXPECT_NE(err.str().find("cannot be written"), std::string::npos) << err.str();
    EXPECT_FALSE(fs::exists(dir / "no_such_folder"));
    // A file that is there already is not left half written either: it is replaced whole.
    const auto good = (dir / "out.wav").string();
    write_file(dir / "out.wav", {'o', 'l', 'd'});
    EXPECT_EQ(run_with({"--roms", roms, in.c_str(), good.c_str(), "--seconds", "1"}), 0) << err.str();
    EXPECT_GT(fs::file_size(dir / "out.wav"), 1000u);
    EXPECT_FALSE(fs::exists(dir / "out.wav.part"));
}

TEST_F(mt32_render_files, an_input_with_the_name_the_output_is_written_under_is_refused_too) {
    write_file(dir / "song.wav.part", scale());
    const auto in = (dir / "song.wav.part").string();
    const auto out_name = (dir / "song.wav").string();
    const auto before = fs::file_size(dir / "song.wav.part");
    EXPECT_EQ(run_with({"--roms", (dir / "roms").string().c_str(), in.c_str(), out_name.c_str()}), 2);
    EXPECT_NE(err.str().find("written under"), std::string::npos) << err.str();
    EXPECT_EQ(fs::file_size(dir / "song.wav.part"), before);
    EXPECT_FALSE(fs::exists(dir / "song.wav"));
}

TEST(mt32_render_args, share_the_games_lookup_of_the_roms_folders) {
    // The settings' folder (a leading ~/ is the home folder), the data folder's `mt32-roms`, then
    // the game's own folder; an empty name is left out. The game and the tool use the same code.
    EXPECT_EQ(starspeed::audio::mt32_search_folders("/set", "/data", "/game"),
              (std::vector<fs::path>{"/set", fs::path("/data") / "mt32-roms", "/game"}));
    EXPECT_EQ(starspeed::audio::mt32_search_folders("", "/data", ""),
              (std::vector<fs::path>{fs::path("/data") / "mt32-roms"}));
    EXPECT_TRUE(starspeed::audio::mt32_search_folders("", "", "").empty());
}

} // namespace
