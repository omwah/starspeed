// `starspeed-pack check` on the 3D models of a pack: what the game cannot use of them, and why.
#include "pack/pack_tool.h"
#include "temp_root.h"
#include "unit/moving_models.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
using namespace starspeed;
using namespace starspeed::tools::pack;

namespace {

/// A pack of nothing but the model set "props", whose one model "gate" is the file given.
class pack_of_models {
public:
    explicit pack_of_models(const std::string& name)
        : dir_(test_files::temp_root() / "models_check" / name) {
        fs::remove_all(dir_);
        write("game.toml", "id = \"p\"\nname = \"P\"\napi = 1\nformat = 12\n");
        write("models/props.json", R"({"meshes": [{"name": "gate", "file": "gate.glb", "radius": 9}]})");
    }
    void write(const std::string& file, std::string_view text) const {
        fs::create_directories((dir_ / file).parent_path());
        std::ofstream(dir_ / file, std::ios::binary) << text;
    }
    void model(const std::vector<std::uint8_t>& file) const {
        write("models/gate.glb", {reinterpret_cast<const char*>(file.data()), file.size()});
    }
    std::vector<problem> check() const { return check_pack(dir_); }

private:
    fs::path dir_;
};

std::string all(const std::vector<problem>& found) {
    std::string out;
    for (const auto& p : found)
        out += format(p) + "\n";
    return out;
}

/// The first thing found of `file` that says `what`, or null.
const problem* find(const std::vector<problem>& found, std::string_view file,
                    std::string_view what) {
    const auto at = std::ranges::find_if(found, [&](const problem& p) {
        return p.file == file && p.what.find(what) != std::string::npos;
    });
    return at == found.end() ? nullptr : &*at;
}

} // namespace

TEST(models_check, a_picture_of_a_model_that_cannot_be_used_is_named) {
    const pack_of_models pack("picture");
    auto gate = test::gate_maker();
    gate.json["images"] = {{{"uri", "gate_colours.png"}}};
    gate.json["textures"] = {{{"source", 0}}};
    gate.json["materials"][1]["pbrMetallicRoughness"]["baseColorTexture"] = {{"index", 0}};
    pack.model(gate.file());
    const auto found = pack.check();
    const auto* const told = find(found, "models/gate.glb", "gate_colours.png");
    ASSERT_TRUE(told) << all(found);
    EXPECT_TRUE(told->warning);
}
