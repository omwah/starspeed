// What `starspeed-pack check` says of a pack's sprites (sprites/) and of a talk's speaker that is a
// sprite (a scene of scenes/2d/ of kind "sprite"). Each is made by changing one file of the example
// pack small-flight, whose wardens' speaker is a sprite (its mouth an Aseprite file the game reads,
// its body one brought in by `starspeed-pack sprite import`, which is tested here too).
#include "pack/pack_tool.h"
#include "pack_picture_files.h"
#include "temp_root.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;
using namespace starspeed::tools::pack;
using namespace starspeed::test_files;

const fs::path source = STARSPEED_SOURCE_DIR;

fs::path copy_of(const std::string& name) {
    const fs::path to = temp_root() / ("sprite_check_" + name);
    fs::remove_all(to);
    fs::copy(source / "packs/examples/small-flight", to, fs::copy_options::recursive);
    return to;
}

std::string text_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

/// `file`'s text with `from` (which must be in it) put as `to`.
void change(const fs::path& file, const std::string& from, const std::string& to) {
    auto text = text_of(file);
    const auto at = text.find(from);
    ASSERT_NE(at, std::string::npos) << from;
    text.replace(at, from.size(), to);
    std::ofstream(file, std::ios::binary) << text;
}

std::string all_of(const std::vector<problem>& found) {
    std::string out;
    for (const auto& p : found)
        out += format(p) + "\n";
    return out;
}

/// The problem of `file` that says `what`, or null.
const problem* told(const std::vector<problem>& found, std::string_view file,
                    std::string_view what) {
    const auto p = std::ranges::find_if(found, [&](const problem& p) {
        return p.file == file && p.what.find(what) != std::string::npos;
    });
    return p == found.end() ? nullptr : &*p;
}

} // namespace

TEST(pack_sprite_check, the_example_speaker_and_its_sprites_pass) {
    const auto found = check_pack(source / "packs/examples/small-flight");
    for (const auto& p : found)
        EXPECT_EQ(p.file.find("sprite"), std::string::npos) << format(p);
    EXPECT_FALSE(has_errors(found)) << all_of(found);
}

TEST(pack_sprite_check, a_sprite_changed_between_two_checks_is_read_again) {
    // (A check takes a sprite again from the one before it where its files are as they were: the
    // studio checks a pack after each change.)
    const auto pack = temp_root() / "sprite_check_again";
    fs::copy(source / "packs/examples/small-rooms", pack, fs::copy_options::recursive);
    EXPECT_FALSE(has_errors(check_pack(pack))) << all_of(check_pack(pack));
    const auto was = text_of(pack / "sprites/tide_clock.png");
    // Its picture is now a smaller one, which its frames lie outside.
    fs::copy_file(pack / "sprites/key.png", pack / "sprites/tide_clock.png",
                  fs::copy_options::overwrite_existing);
    const auto found = check_pack(pack);
    EXPECT_NE(told(found, "sprites/tide_clock.json", ""), nullptr) << all_of(found);
    std::ofstream(pack / "sprites/tide_clock.png", std::ios::binary) << was;
    EXPECT_FALSE(has_errors(check_pack(pack))) << all_of(check_pack(pack));
}

TEST(pack_sprite_check, a_pack_with_sprites_that_does_not_say_their_format_is_an_error) {
    // (A starspeed from before sprites played the example's wardens without their speaker, on the
    // plain page, and said nothing: format 3 makes it refuse the pack.)
    for (const auto& [name, given] :
         {std::pair{"format_2", std::string("format = 2\n")}, {"format_none", std::string()}}) {
        SCOPED_TRACE(name);
        const auto pack = copy_of(name);
        change(pack / "game.toml", "format = 11\n", given);
        const auto found = check_pack(pack);
        const auto* p = told(found, "game.toml", "which pack format 3 brought: say format = 3");
        ASSERT_NE(p, nullptr) << all_of(found);
        EXPECT_FALSE(p->warning);
        EXPECT_NE(p->what.find("scenes/2d/warden.json"), std::string::npos) << format(*p);
    }
}

TEST(pack_sprite_check, a_sprite_in_full_colour_passes_and_needs_the_format_that_brought_it) {
    const auto pack = copy_of("full_colour");
    std::ostringstream out, err;
    // (Format 10, in which such a sprite is not read.)
    change(pack / "game.toml", "format = 11\n", "format = 10\n");
    ASSERT_EQ(run({"sprite", "import", (source / "tests/fixtures/sprites/rgba.ase").string(),
                   "--out", (pack / "sprites").string()},
                  out, err),
              0)
        << err.str();
    const auto found = check_pack(pack);
    const auto* p = told(found, "game.toml",
                         "The sprite sprites/rgba.json is in full colour, which pack format 11 "
                         "brought. Say format = 11");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_FALSE(p->warning);
    change(pack / "game.toml", "format = 10\n", "format = 11\n");
    EXPECT_FALSE(has_errors(check_pack(pack))) << all_of(check_pack(pack));
    // A mask on a sheet of palette colours is refused.
    for (const char* file : {"speaker.json", "speaker.png"})
        fs::copy_file(source / "tests/fixtures/sprites" / file, pack / "sprites" / file);
    change(pack / "sprites/speaker.json", "\"format\": 1,",
           "\"format\": 1, \"dye_mask\": \"speaker.png\",");
    EXPECT_NE(
        told(check_pack(pack), "sprites/speaker.json", "'dye_mask' goes with a sheet in full"),
        nullptr);
}

TEST(pack_sprite_check, a_suits_cloth_that_its_costumes_mask_shows_nowhere_is_a_warning) {
    const auto pack = copy_of("cloths");
    // (A costume of four pixels in full colour, two of them cloth.)
    starspeed::content::image sheet;
    sheet.width = 4, sheet.height = 1;
    sheet.format = starspeed::content::pixel_format::rgba8;
    sheet.pixels = {9, 9, 9, 255, 40, 40, 40, 255, 90, 90, 90, 255, 8, 8, 8, 255};
    auto mask = sheet;
    mask.pixels = {0, 0, 0, 255, 255, 0, 0, 255, 255, 0, 0, 255, 0, 0, 0, 0};
    write_png(pack / "sprites/suit.png", sheet);
    write_png(pack / "sprites/suit_dyes.png", mask);
    std::ofstream(pack / "sprites/suit.json")
        << R"({"format": 1, "sheet": "suit.png", "dye_mask": "suit_dyes.png",
               "frames": [{"cut": [0, 0, 4, 1], "ticks": 1}],
               "tags": {"stand_s": {"from": 0, "to": 0}}})";
    std::ofstream(pack / "pilot.json")
        << R"({"words": {"title": "T", "suit": "S", "colours": "C", "name": "N", "another": "A",
                         "begin": "B", "back": "K"}, "names": ["Ada"],
               "suits": [{"id": "s", "name": "S", "costume": "suit", "ramps":
                 {"jacket": {"mask": [255, 0, 0], "colours": [[40, 40, 40], [90, 90, 90]]}},
                 "schemes": [{"id": "a", "name": "A",
                              "colours": {"jacket": [[80, 0, 0], [200, 0, 0]]}}]}]})";
    auto found = check_pack(pack);
    EXPECT_FALSE(has_errors(found)) << all_of(found);
    EXPECT_EQ(told(found, "pilot.json", "that no pixel of the costume"), nullptr) << all_of(found);
    change(pack / "pilot.json", "[255, 0, 0]", "[0, 0, 255]");
    found = check_pack(pack);
    const auto* p = told(found, "pilot.json", "a cloth 'jacket' that no pixel of the costume");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_TRUE(p->warning);
    // What the costume wears over it is dyed too: the cloth may be there alone.
    std::filesystem::copy_file(pack / "sprites/suit.png", pack / "sprites/hat.png");
    for (std::size_t i = 0; i < mask.pixels.size(); i += 4)
        std::swap(mask.pixels[i], mask.pixels[i + 2]);
    write_png(pack / "sprites/hat_dyes.png", mask);
    std::ofstream(pack / "sprites/hat.json")
        << R"({"format": 1, "sheet": "hat.png", "dye_mask": "hat_dyes.png",
               "frames": [{"cut": [0, 0, 4, 1], "ticks": 1}],
               "tags": {"hat": {"from": 0, "to": 0}}})";
    change(pack / "sprites/suit.json", R"("tags")",
           R"("points": {"head": {"at": [1, 0]}},
              "layers": {"hat": {"sprite": "hat", "at_point": "head", "tags": {"stand_s": "hat"}}},
              "tags")");
    found = check_pack(pack);
    EXPECT_FALSE(has_errors(found)) << all_of(found);
    EXPECT_EQ(told(found, "pilot.json", "that no pixel of the costume"), nullptr) << all_of(found);
}

TEST(pack_sprite_check, a_frame_cut_outside_its_sheet_is_an_error_naming_the_sprite_and_the_frame) {
    const auto pack = copy_of("outside");
    change(pack / "sprites/warden.json", "[2240, 0, 320, 384]", "[2250, 0, 320, 384]");
    const auto found = check_pack(pack);
    const auto* p = told(found, "sprites/warden.json",
                         "is not wholly inside the sheet warden.png (2560 by 384)");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_FALSE(p->warning);
    EXPECT_NE(p->what.find("'frames' 7"), std::string::npos) << format(*p);
    // (The speaker that names it says why it cannot be shown, in the sprite's own words; the mouth
    // its layer names is still named.)
    EXPECT_NE(told(found, "scenes/2d/warden.json", "sprites/warden.json: 'frames' 7"), nullptr)
        << all_of(found);
    EXPECT_EQ(told(found, "sprites/warden_mouth.ase", "never shows it"), nullptr) << all_of(found);
}

TEST(pack_sprite_check, a_speaker_whose_sprite_lacks_its_talk_tag_is_an_error) {
    const auto pack = copy_of("no_talk");
    change(pack / "scenes/2d/warden.json", R"("talk": "talk")", R"("talk": "shout")");
    const auto found = check_pack(pack);
    const auto* p = told(found, "scenes/2d/warden.json", "the sprite warden has no tag 'shout'");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_FALSE(p->warning);
}

TEST(pack_sprite_check, an_event_outside_its_tag_and_a_layer_of_a_missing_sprite_are_errors) {
    auto pack = copy_of("event");
    change(pack / "sprites/warden.json", R"("hit": "pixels")",
           R"("events": {"idle": {"5": "blink"}}, "hit": "pixels")");
    auto found = check_pack(pack);
    ASSERT_NE(told(found, "sprites/warden.json", "is not a frame of the tag (0 to 3)"), nullptr)
        << all_of(found);
    pack = copy_of("layer");
    change(pack / "sprites/warden.json", R"("sprite": "warden_mouth")", R"("sprite": "lips")");
    found = check_pack(pack);
    ASSERT_NE(told(found, "sprites/warden.json",
                   "sprites/lips.json: there is no such file (nor sprites/lips.ase)"),
              nullptr)
        << all_of(found);
    // (The mouth's sprite is then named by nothing: a warning.)
    const auto* unused = told(found, "sprites/warden_mouth.ase", "the game never shows it");
    ASSERT_NE(unused, nullptr) << all_of(found);
    EXPECT_TRUE(unused->warning);
}

TEST(pack_sprite_check, a_sprite_no_speaker_or_layer_names_is_a_warning) {
    const auto pack = copy_of("unnamed");
    fs::copy_file(pack / "sprites/warden.json", pack / "sprites/spare.json");
    const auto found = check_pack(pack);
    const auto* p = told(found, "sprites/spare.json", "no speaker");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_TRUE(p->warning);
    EXPECT_FALSE(has_errors(found)) << all_of(found);
}

TEST(pack_sprite_check, a_key_a_sprite_speaker_does_not_take_is_an_error) {
    const auto pack = copy_of("not_a_flip_book");
    change(pack / "scenes/2d/warden.json", R"("kind": "sprite")",
           R"("kind": "sprite", "loop": [0])");
    const auto found = check_pack(pack);
    ASSERT_NE(told(found, "scenes/2d/warden.json", "'loop' is not a key of a sprite speaker"),
              nullptr)
        << all_of(found);
}

TEST(pack_sprite_check, frames_whose_cuts_come_to_more_than_64_megapixels_are_an_error) {
    const auto pack = copy_of("too_many_pixels");
    // (The warden's whole sheet, 2560 by 384, cut 69 times: 67829760 pixels.)
    std::string frames = "[";
    for (int k = 0; k < 69; ++k)
        frames += std::string(k ? ", " : "") + R"({"cut": [0, 0, 2560, 384], "ticks": 1})";
    std::ofstream(pack / "sprites/huge.json", std::ios::binary)
        << R"({"format": 1, "sheet": "warden.png", "frames": )" << frames
        << R"(], "tags": {"idle": {"from": 0, "to": 0}}})";
    const auto found = check_pack(pack);
    const auto* p = told(found, "sprites/huge.json",
                         "the frames' cuts come to more than 67108864 pixels (64 MPx) all told");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_FALSE(p->warning);
    EXPECT_EQ(p->place, "'frames' 68") << format(*p);
}

TEST(pack_sprite_check, a_next_that_names_a_mirror_passes_and_one_that_names_nothing_is_an_error) {
    auto pack = copy_of("next_mirror");
    change(pack / "sprites/warden.json", R"("idle": {"from": 0, "to": 3},)",
           R"("idle": {"from": 0, "to": 3, "mirror_as": "idle_w"},
    "nod": {"from": 4, "to": 5, "repeat": 1, "next": "idle_w"},)");
    auto found = check_pack(pack);
    // (A tag the Aseprite file beside it has not is told, as a warning: the next import loses it.)
    const auto* stale =
        told(found, "sprites/warden.json", "it has a tag 'nod', which the .ase has not");
    ASSERT_NE(stale, nullptr) << all_of(found);
    EXPECT_TRUE(stale->warning);
    fs::remove(pack / "sprites/warden.ase");
    found = check_pack(pack);
    for (const auto& p : found)
        EXPECT_NE(p.file, "sprites/warden.json") << format(p);
    pack = copy_of("next_nothing");
    change(pack / "sprites/warden.json", R"("idle": {"from": 0, "to": 3},)",
           R"("idle": {"from": 0, "to": 3, "next": "idle_w"},)");
    found = check_pack(pack);
    ASSERT_NE(told(found, "sprites/warden.json",
                   "'next' must name a tag of 'tags' or one a 'mirror_as' makes"),
              nullptr)
        << all_of(found);
}

TEST(pack_sprite_check, an_aseprite_sprite_cut_short_or_on_another_palette_is_an_error) {
    auto pack = copy_of("ase_cut");
    // (The warden's mouth, sprites/warden_mouth.ase, which the game reads as it is.)
    auto mouth = text_of(pack / "sprites/warden_mouth.ase");
    mouth.resize(mouth.size() - 40);
    std::ofstream(pack / "sprites/warden_mouth.ase", std::ios::binary) << mouth;
    auto found = check_pack(pack);
    const auto* p = told(found, "sprites/warden_mouth.ase", "is cut short");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_FALSE(p->warning);
    // (The sprite whose layer it is says so too, in its words.)
    EXPECT_NE(told(found, "sprites/warden.json", "sprites/warden_mouth.ase: is cut short"), nullptr)
        << all_of(found);

    pack = copy_of("ase_palette");
    fs::copy_file(source / "tests/fixtures/sprites/other_palette.ase", pack / "sprites/odd.ase");
    found = check_pack(pack);
    p = told(found, "sprites/odd.ase",
             "its palette differs from the game's (that of pictures/title.png, behind the menus) "
             "in entries 1-255");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_FALSE(p->warning);
}

TEST(pack_sprite_check, a_json_that_is_not_what_the_aseprite_file_beside_it_imports_to_is_told) {
    const auto pack = copy_of("ase_stale");
    change(pack / "sprites/warden.json", R"("origin": [160, 383], "ticks": 150},)",
           R"("origin": [160, 383], "ticks": 151},)");
    const auto found = check_pack(pack);
    const auto* p = told(found, "sprites/warden.json",
                         "is not what sprites/warden.ase imports to (frame 0 is shown for 151 "
                         "ticks, in the .ase 150), and the game reads this file");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_TRUE(p->warning);
    EXPECT_FALSE(has_errors(found)) << all_of(found);
}

TEST(pack_sprite_check, the_import_writes_the_json_and_sheet_the_example_ships_and_their_ledger) {
    const auto pack = copy_of("import");
    const auto shipped = text_of(pack / "sprites/warden.json");
    fs::remove(pack / "sprites/warden.png");
    std::ostringstream out, err;
    const auto ase = (pack / "sprites/warden.ase").string();
    ASSERT_EQ(run({"sprite", "import", ase, "--ledger", "--licence", "CC0-1.0"}, out, err), 0)
        << err.str();
    // The same JSON, byte for byte (its mouth layer and "hit" kept), and the same sheet as the
    // ledger has.
    EXPECT_EQ(text_of(pack / "sprites/warden.json"), shipped);
    EXPECT_TRUE(check_provenance(pack, pack / "ASSETS.toml").empty())
        << all_of(check_provenance(pack, pack / "ASSETS.toml"));
    EXPECT_NE(out.str().find("wrote sprites/warden.json and sprites/warden.png: 8 frames, 2 "
                             "tags, 1 point, from sprites/warden.ase (in full colour)"),
              std::string::npos)
        << out.str();
    EXPECT_NE(out.str().find("path = \"sprites/warden.png\"\ngenerator = \"starspeed-pack sprite "
                             "import\"\ncommand = \"starspeed-pack sprite import "
                             "sprites/warden.ase\"\ninputs = [\"sprites/warden.ase\"]\n"),
              std::string::npos)
        << out.str();
    // A layer kept from the JSON that names no sprite: told, and nothing written.
    change(pack / "sprites/warden.json", R"("sprite": "warden_mouth")", R"("sprite": "lips")");
    const auto before = text_of(pack / "sprites/warden.json");
    std::ostringstream out2, err2;
    EXPECT_EQ(run({"sprite", "import", ase}, out2, err2), 1);
    EXPECT_NE(err2.str().find("sprites/lips.json: there is no such file (nor sprites/lips.ase)"),
              std::string::npos)
        << err2.str();
    EXPECT_NE(err2.str().find("nothing is written"), std::string::npos) << err2.str();
    EXPECT_EQ(text_of(pack / "sprites/warden.json"), before);
    // A file the game would refuse is refused, and the ledger needs the licence.
    std::ostringstream out3, err3;
    EXPECT_EQ(run({"sprite", "import", (source / "tests/fixtures/sprites/grey.ase").string(),
                   "--out", (pack / "elsewhere").string()},
                  out3, err3),
              1);
    EXPECT_NE(err3.str().find("is in grey"), std::string::npos) << err3.str();
    EXPECT_FALSE(fs::exists(pack / "elsewhere/grey.json"));
    std::ostringstream out4, err4;
    EXPECT_EQ(run({"sprite", "import", ase, "--ledger"}, out4, err4), 2);
    EXPECT_NE(err4.str().find("--ledger needs --licence"), std::string::npos) << err4.str();
    // A JSON there before that cannot be read is not written over: what it holds by hand would be lost.
    for (const std::string spoilt : {"{\"format\": 1,", "[1, 2]"}) {
        std::ofstream(pack / "sprites/warden.json", std::ios::binary) << spoilt;
        std::ostringstream out5, err5;
        EXPECT_EQ(run({"sprite", "import", ase}, out5, err5), 1) << spoilt;
        EXPECT_NE(err5.str().find("the sprite's JSON there before"), std::string::npos) << err5.str();
        EXPECT_NE(err5.str().find("would be lost"), std::string::npos) << err5.str();
        EXPECT_EQ(text_of(pack / "sprites/warden.json"), spoilt);
    }
}

TEST(pack_sprite_check, an_aseprite_file_that_cannot_be_read_beside_its_json_is_a_warning) {
    // (The game reads sprites/warden.json; sprites/warden.ase is only what it was imported from.)
    const auto pack = copy_of("ase_beside");
    auto body = text_of(pack / "sprites/warden.ase");
    body.resize(body.size() - 10);
    std::ofstream(pack / "sprites/warden.ase", std::ios::binary) << body;
    const auto found = check_pack(pack);
    const auto* p = told(found, "sprites/warden.ase",
                         "cannot be imported again (is cut short: its header says it is");
    ASSERT_NE(p, nullptr) << all_of(found);
    EXPECT_TRUE(p->warning);
    EXPECT_NE(p->what.find("the game reads sprites/warden.json, not this file"), std::string::npos)
        << format(*p);
    EXPECT_FALSE(has_errors(found)) << all_of(found);
}

TEST(pack_sprite_check,
     the_import_takes_the_files_own_palette_where_the_menus_have_none_as_the_game_does) {
    const auto pack = copy_of("import_full_colour");
    starspeed::content::image title;
    title.width = 4, title.height = 4;
    title.format = starspeed::content::pixel_format::rgba8;
    title.pixels.assign(64, 200);
    starspeed::test_files::write_png(pack / "pictures/title.png", title);
    std::ostringstream out, err;
    // (A mouth on a palette.)
    const auto mouth = pack / "sprites/mouth_256.ase";
    fs::copy_file(source / "tests/fixtures/sprites/mouth_256.ase", mouth);
    ASSERT_EQ(run({"sprite", "import", mouth.string(), "--out", (pack / "out").string()}, out, err),
              0)
        << err.str();
    EXPECT_EQ(out.str().find("on the game's palette"), std::string::npos) << out.str();
    // The check, as the game, holds it to no palette either.
    const auto found = check_pack(pack);
    EXPECT_EQ(told(found, "sprites/mouth_256.ase", "palette"), nullptr) << all_of(found);
    // A .aseprite file is not one the game reads.
    fs::copy_file(pack / "sprites/warden_mouth.ase", pack / "mouth.aseprite");
    std::ostringstream out2, err2;
    EXPECT_EQ(run({"sprite", "import", (pack / "mouth.aseprite").string()}, out2, err2), 1);
    EXPECT_NE(err2.str().find("the game reads sprites/<name>.ase"), std::string::npos)
        << err2.str();
}

TEST(pack_sprite_check, the_ledgers_entries_escape_quotes_and_backslashes) {
    const auto pack = copy_of("import_quotes");
#ifdef _WIN32
    // (No Windows file name has either: there the licence alone has them.)
    const std::string name = "title.png", escaped = "title.png\"";
#else
    const std::string name = "ti\"t\\le.png", escaped = "ti\\\"t\\\\le.png\"";
#endif
    const auto palette = pack / name;
    fs::copy_file(pack / "pictures/title.png", palette);
    std::ostringstream out, err;
    const auto mouth = pack / "sprites/mouth_256.ase";
    fs::copy_file(source / "tests/fixtures/sprites/mouth_256.ase", mouth);
    ASSERT_EQ(run({"sprite", "import", mouth.string(), "--out", (pack / "out").string(),
                   "--palette", palette.string(), "--ledger", "--licence", "a\"b\\c"},
                  out, err),
              0)
        << err.str();
    EXPECT_NE(out.str().find("licence = \"a\\\"b\\\\c\""), std::string::npos) << out.str();
    EXPECT_NE(out.str().find(escaped), std::string::npos) << out.str();
}
