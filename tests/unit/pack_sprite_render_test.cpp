// `starspeed-pack sprite render`: the files it writes, their entries in a pack's ledger, and the
// files and ledgers it leaves as they are.
#include "moving_models.h"
#include "pack/pack_tool.h"
#include "pack/sprite_render.h"
#include "temp_root.h"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <nlohmann/json.hpp>
#include <sstream>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;
using namespace starspeed::tools::pack;

const fs::path outpost = fs::path(STARSPEED_SOURCE_DIR) / "packs/examples/small-outpost";

std::string text_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void write(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary | std::ios::trunc) << text;
}

fs::path copied(const std::string& name) {
    const fs::path to = starspeed::test_files::temp_root() / name;
    fs::remove_all(to);
    fs::copy(outpost, to, fs::copy_options::recursive);
    return to;
}

struct outcome {
    int status = 0;
    std::string out, err;
};

outcome render(const fs::path& model, std::vector<std::string> more) {
    std::vector<std::string> args{"sprite", "render", model.string()};
    args.insert(args.end(), more.begin(), more.end());
    std::ostringstream out, err;
    const int status = run(args, out, err);
    return {status, out.str(), err.str()};
}

std::size_t times(const std::string& text, const std::string& what) {
    std::size_t out = 0;
    for (auto at = text.find(what); at != std::string::npos; at = text.find(what, at + 1))
        ++out;
    return out;
}

std::string told(const std::vector<problem>& found) {
    std::string out;
    for (const auto& one : found)
        out += format(one) + "\n";
    return out;
}

TEST(pack_sprite_render, a_new_sprite_and_one_drawn_again_are_listed_once_with_the_models_licence) {
    const auto pack = copied("sprite_render_listed");
    for (const char* height : {"40", "52"}) {
        const auto done = render(pack / "models/repair_bot.glb",
                                 {"--name", "mender", "--clip", "Walk=go", "--height", height});
        ASSERT_EQ(done.status, 0) << done.err;
        const auto ledger = text_of(pack / "ASSETS.toml");
        EXPECT_EQ(times(ledger, "\"sprites/mender.png\""), 1u);
        EXPECT_EQ(times(ledger, "--height " + std::string(height)), 2u);
        const auto found = check_provenance(pack, pack / "ASSETS.toml");
        EXPECT_TRUE(found.empty()) << told(found);
    }
    // (The one thing the check may say is that no room shows it yet.)
    for (const auto& one : check_pack(pack))
        EXPECT_TRUE(format(one).starts_with("warning: sprites/mender.json")) << format(one);
}

TEST(pack_sprite_render, what_a_person_added_to_the_json_is_kept) {
    const auto pack = copied("sprite_render_kept");
    const std::vector<std::string> asked{"--name", "mender", "--clip", "Walk=go", "--height", "40"};
    ASSERT_EQ(render(pack / "models/repair_bot.glb", asked).status, 0);
    const auto file = pack / "sprites/mender.json";
    auto json = nlohmann::ordered_json::parse(text_of(file));
    json["events"] = {{"go", {{"2", "step"}}}};
    json["points"]["hand"] = {{"at", {3, 4}}};
    write(file, json.dump(1));
    const auto done = render(pack / "models/repair_bot.glb", asked);
    ASSERT_EQ(done.status, 0) << done.err;
    const auto now = nlohmann::ordered_json::parse(text_of(file));
    EXPECT_EQ(now["events"], json["events"]) << now.dump(1);
    EXPECT_TRUE(now["points"].contains("hand") && now["points"].contains("head")) << now.dump(1);
}

TEST(pack_sprite_render, a_sprite_it_did_not_make_is_not_written_over_unless_asked) {
    const auto pack = copied("sprite_render_foreign");
    write(pack / "sprites/mine.json", "{\"mine\": true}");
    const auto before = text_of(pack / "ASSETS.toml");
    std::vector<std::string> asked{"--name", "mine", "--still", "still"};
    auto done = render(pack / "models/cargo_crate.glb", asked);
    EXPECT_EQ(done.status, 1);
    EXPECT_NE(done.err.find("--replace"), std::string::npos) << done.err;
    EXPECT_EQ(text_of(pack / "sprites/mine.json"), "{\"mine\": true}");
    EXPECT_FALSE(fs::exists(pack / "sprites/mine.png"));
    EXPECT_EQ(text_of(pack / "ASSETS.toml"), before);

    write(pack / "sprites/mine.json", "{}");
    asked.push_back("--replace");
    done = render(pack / "models/cargo_crate.glb", asked);
    EXPECT_EQ(done.status, 0) << done.err;

    write(pack / "sprites/drawn.ase", "x");
    done =
        render(pack / "models/cargo_crate.glb", {"--name", "drawn", "--still", "a", "--replace"});
    EXPECT_EQ(done.status, 1);
    EXPECT_NE(done.err.find("Aseprite"), std::string::npos) << done.err;
}

TEST(pack_sprite_render, nothing_is_written_while_the_licence_or_the_maker_is_not_known) {
    const auto pack = copied("sprite_render_licence");
    write(pack / "models/new.glb", text_of(pack / "models/cargo_crate.glb"));
    const auto before = text_of(pack / "ASSETS.toml");
    const auto refused = [&](std::vector<std::string> more, const char* words) {
        more.insert(more.end(), {"--still", "still"});
        const auto done = render(pack / "models/new.glb", more);
        EXPECT_EQ(done.status, 1) << words;
        EXPECT_NE(done.err.find(words), std::string::npos) << done.err;
        EXPECT_FALSE(fs::exists(pack / "sprites/new.json"));
        EXPECT_EQ(text_of(pack / "ASSETS.toml"), before);
    };
    refused({}, "--licence");
    refused({"--licence", "CC0-1.0"}, "--source");
    refused({"--licence", "MIT", "--source", "x"}, "allow");
    const auto done = render(pack / "models/new.glb", {"--still", "still", "--licence", "CC0-1.0",
                                                       "--source", "Jo \"J\" Maker\n[[file]]"});
    ASSERT_EQ(done.status, 0) << done.err;
    EXPECT_NE(text_of(pack / "ASSETS.toml")
                  .find("# Jo \"J\" Maker [[file]]\n[[file]]\npath = "
                        "\"sprites/new.json\""),
              std::string::npos);
}

TEST(pack_sprite_render, a_ledger_in_another_form_is_left_alone) {
    const auto pack = copied("sprite_render_inline");
    const std::string ledger =
        "file = [{path = \"models/cargo_crate.glb\", licence = \"CC0-1.0\", generator = \"x\"}]\n";
    write(pack / "ASSETS.toml", ledger);
    const auto done =
        render(pack / "models/cargo_crate.glb", {"--name", "box", "--still", "still"});
    EXPECT_EQ(done.status, 1);
    EXPECT_EQ(text_of(pack / "ASSETS.toml"), ledger);
    EXPECT_FALSE(fs::exists(pack / "sprites/box.png"));
}

TEST(pack_sprite_render,
     a_model_outside_a_pack_is_written_where_asked_and_its_path_told_to_nobody) {
    const auto folder = starspeed::test_files::temp_root() / "sprite_render_loose";
    fs::remove_all(folder);
    const auto bytes = starspeed::test::gate_maker().file();
    write(folder / "my gate.glb", std::string(bytes.begin(), bytes.end()));
    auto done = render(folder / "my gate.glb", {"--clip", "open"});
    EXPECT_EQ(done.status, 1); // (neither a folder nor a plain name)
    const auto pack = copied("sprite_render_from_outside");
    done = render(folder / "my gate.glb",
                  {"--clip", "open", "--name", "gate", "--out", (pack / "sprites").string(),
                   "--licence", "CC0-1.0", "--source", "made for a test"});
    ASSERT_EQ(done.status, 0) << done.err;
    const auto ledger = text_of(pack / "ASSETS.toml");
    EXPECT_NE(ledger.find("inputs = [\"my gate.glb\"]"), std::string::npos);
    EXPECT_EQ(ledger.find("sprite_render_loose"), std::string::npos);
}

TEST(pack_sprite_render, shared_clips_are_drawn_and_their_marks_are_events) {
    const auto pack = copied("sprite_render_shared");
    const auto model = pack / "models/astronaut.glb";
    const auto drawn = [&](const std::string& name, std::vector<std::string> more) {
        more.insert(more.end(),
                    {"--name", name, "--clip", "Walk=walk", "--ways", "s,e", "--height", "40"});
        const auto done = render(model, more);
        EXPECT_EQ(done.status, 0) << done.err;
        return nlohmann::json::parse(text_of(pack / "sprites" / (name + ".json")));
    };
    const auto marked = drawn("walker", {});
    for (const char* tag : {"walk_s", "walk_e"}) {
        ASSERT_TRUE(marked["events"].contains(tag)) << marked.dump(1);
        EXPECT_EQ(marked["events"][tag].size(), 2u); // (a step of each foot)
        for (const auto& [frame, name] : marked["events"][tag].items())
            EXPECT_EQ(name, "step");
    }
    const auto ledger = text_of(pack / "ASSETS.toml");
    EXPECT_NE(ledger.find("--name walker"), std::string::npos);
    EXPECT_GE(times(ledger, "inputs = [\"models/astronaut.glb\", \"models/crew_moves.glb\", "
                            "\"models/ships.json\"]"),
              2u);
    EXPECT_FALSE(drawn("quiet", {"--no-marks"}).contains("events"));
    EXPECT_EQ(times(text_of(pack / "ASSETS.toml"), "--no-marks"), 2u);
    drawn("named", {"--mesh", "ships:astronaut"});

    // (Another mesh of the same file may have no such clips, and one of another file is refused.)
    const auto refused = [&](const std::string& mesh, const char* words) {
        const auto done = render(model, {"--name", "none", "--clip", "Walk", "--mesh", mesh});
        EXPECT_EQ(done.status, 1) << mesh;
        EXPECT_NE(done.err.find(words), std::string::npos) << done.err;
        EXPECT_FALSE(fs::exists(pack / "sprites/none.json"));
    };
    refused("ships:marine", "models/marine.glb");
    refused("ships:nobody", "ships:nobody");
    refused("boats:astronaut", "models/boats.json");
    write(pack / "models/alone.json",
          R"({"meshes": [{"name": "statue", "file": "astronaut.glb", "radius": 9}]})");
    refused("alone:statue", "no clips");
    // (None asked for: the first list's, and the other is named.)
    const auto done = render(model, {"--name", "none", "--clip", "Walk"});
    EXPECT_EQ(done.status, 1);
    EXPECT_NE(done.err.find("--mesh ships:astronaut"), std::string::npos) << done.err;
}

TEST(pack_sprite_render, a_shared_clip_of_another_licence_needs_the_licence_told) {
    const auto pack = copied("sprite_render_clip_licence");
    auto ledger = text_of(pack / "ASSETS.toml");
    const auto entry = ledger.find("path = \"models/crew_moves.glb\"");
    const auto licence = ledger.find("licence = \"CC0-1.0\"", entry);
    ASSERT_NE(licence, std::string::npos);
    ledger.replace(licence, 19, "licence = \"Bitstream-Vera\"");
    write(pack / "ASSETS.toml", ledger);
    std::vector<std::string> asked{"--name", "walker", "--clip", "Walk", "--height", "40"};
    const auto done = render(pack / "models/astronaut.glb", asked);
    EXPECT_EQ(done.status, 1);
    EXPECT_NE(done.err.find("models/crew_moves.glb"), std::string::npos) << done.err;
    EXPECT_EQ(text_of(pack / "ASSETS.toml"), ledger);
    asked.insert(asked.end(), {"--licence", "Bitstream-Vera"});
    EXPECT_EQ(render(pack / "models/astronaut.glb", asked).status, 0);
}

TEST(pack_sprite_render, a_wrong_command_line_says_what_is_wrong) {
    const auto model = outpost / "models/astronaut.glb";
    const auto wrong = [&](const std::vector<std::string>& more, const char* words) {
        const auto done = render(model, more);
        EXPECT_EQ(done.status, 2) << words;
        EXPECT_NE(done.err.find(words), std::string::npos) << done.err;
    };
    wrong({"--clip", "Walk", "--ways", "s,,e"}, "--ways s,e,n,w");
    wrong({"--clip", "Walk", "--height", "40px"}, "40px");
    wrong({"--clip", "Walk", "--light", "30"}, "--light -45,35");
    wrong({"--clip", "Walk", "--ways", "s", "--turn", "3"}, "--turn");
    wrong({"--clip", "=walk"}, "=walk");
    wrong({"--clip"}, "sprite render");
}

} // namespace
