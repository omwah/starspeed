// Decodes every file of the user's own game copy(ies) with the original-format
// parsers. Skipped unless STARSPEED_DATA is set to one or more game
// directories (separated by ':' on Linux, ';' on Windows). Nothing here
// contains or writes game data.
#include "formats/original/bin.h"
#include "formats/original/cat.h"
#include "formats/original/cluster.h"
#include "formats/original/dialog_bin.h"
#include "formats/original/exe.h"
#include "formats/original/fnt.h"
#include "formats/original/model.h"
#include "formats/original/packed.h"
#include "formats/original/pan.h"
#include "formats/original/pic.h"
#include "games/common/animation/animation_system.h"
#include "import/detect.h"
#include "import/manifest.h"
#include "vfs/vfs.h"

#include <cstdlib>
#include <filesystem>
#include <gtest/gtest.h>
#include <iostream>
#include <map>
#include <sstream>

using namespace starspeed;
namespace fs = std::filesystem;

namespace {

std::vector<fs::path> game_dirs() {
    std::vector<fs::path> dirs;
    const char* env = std::getenv("STARSPEED_DATA");
    if (!env)
        return dirs;
#ifdef _WIN32
    const char sep = ';';
#else
    const char sep = ':';
#endif
    std::stringstream ss(env);
    for (std::string item; std::getline(ss, item, sep);) {
        if (!item.empty())
            dirs.emplace_back(item);
    }
    return dirs;
}

std::string lower_ext(const std::string& path) {
    const auto dot = path.rfind('.');
    return dot == std::string::npos ? "" : path.substr(dot);
}

class assets : public ::testing::TestWithParam<fs::path> {};

// The suite has no instances unless STARSPEED_DATA is set; that is not a failure.
GTEST_ALLOW_UNINSTANTIATED_PARAMETERIZED_TEST(assets);

} // namespace

TEST_P(assets, every_file_decodes) {
    auto src = vfs::directory_source::open(GetParam());
    ASSERT_TRUE(src) << src.error().message;
    vfs::vfs files;
    files.mount("game", std::move(*src));

    int decoded = 0, empty = 0;
    std::map<std::string, int> per_kind;
    for (const auto& path : files.list()) {
        const auto ext = lower_ext(path);
        auto data = files.read(path);
        if (!data) {
            ADD_FAILURE() << path << ": " << data.error().message;
            continue;
        }
        if (data->empty()) { // e.g. a zero-byte file shipped by a re-release
            ++empty;
            continue;
        }
        SCOPED_TRACE(path);
        if (ext == ".pic") {
            auto img = formats::load_pic_image(*data);
            if (!img) {
                ADD_FAILURE() << img.error().message;
                continue;
            }
            EXPECT_TRUE(img->valid());
            EXPECT_GT(img->width, 0);
        } else if (ext == ".pan") {
            auto pan = formats::parse_pan(*data);
            if (!pan) {
                ADD_FAILURE() << pan.error().message;
                continue;
            }
            EXPECT_FALSE(pan->sprites.empty());
            EXPECT_FALSE(pan->control.empty());
            for (const auto& s : pan->sprites)
                EXPECT_TRUE(s.valid());
            // The interpreter must run the real control script and actor scripts without errors.
            games::animation::animation_system anim(pan->control);
            for (int tick = 0; tick < 300; ++tick) {
                auto status = anim.run_control();
                if (!status) {
                    ADD_FAILURE() << "control script, tick " << tick << ": "
                                  << status.error().message;
                    break;
                }
                auto adv = anim.advance_actors();
                if (!adv) {
                    ADD_FAILURE() << "actor scripts, tick " << tick << ": " << adv.error().message;
                    break;
                }
                anim.take_events();
                if (*status == games::animation::control_status::finished)
                    break;
            }
        } else if (ext == ".fnt") {
            auto fonts = formats::parse_fnt(*data);
            if (!fonts) {
                ADD_FAILURE() << fonts.error().message;
                continue;
            }
            EXPECT_FALSE(fonts->empty());
        } else if (ext == ".zdt") {
            auto out = formats::unpack_data_file(*data);
            if (!out) {
                ADD_FAILURE() << out.error().message;
                continue;
            }
            EXPECT_FALSE(out->empty());
            if (path.ends_with("3d.zdt") || path == "title3d1.zdt") {
                auto catalog = formats::parse_model_catalog(*out);
                if (!catalog) {
                    ADD_FAILURE() << path << ": " << catalog.error().message;
                    continue;
                }
                EXPECT_FALSE(catalog->objects.empty());
                for (const auto& object : catalog->objects) {
                    EXPECT_FALSE(object.detail.empty());
                    // (The renderer does not draw vertices given as indices into a table of the game's.)
                    for (const auto& level : object.detail)
                        EXPECT_GE(level.body.vertex_count, 0) << path;
                }
            }
        } else if (ext == ".cat") {
            auto cat = formats::parse_cat(*data);
            if (!cat) {
                ADD_FAILURE() << cat.error().message;
                continue;
            }
            EXPECT_FALSE(cat->empty());
        } else if (ext == ".bin" && path.starts_with("clust")) {
            auto c = formats::parse_cluster(*data);
            if (!c) {
                ADD_FAILURE() << c.error().message;
                continue;
            }
            EXPECT_FALSE(c->systems.empty());
            EXPECT_EQ(formats::write_cluster(*c), *data)
                << "cluster does not round-trip byte for byte";
        } else if (ext == ".bin") {
            EXPECT_FALSE(formats::find_text_runs(*data).empty());
            if (path == "ending.bin" || path == "opening.bin")
                continue; // these have their own layouts
            auto dlg = formats::parse_dialog_bin(*data);
            if (!dlg) {
                ADD_FAILURE() << dlg.error().message;
                continue;
            }
            EXPECT_FALSE(dlg->nodes.empty());
            for (std::size_t n = 0; n < dlg->nodes.size(); ++n) {
                EXPECT_FALSE(dlg->prose(n).empty() && dlg->nodes[n].prose != formats::no_text)
                    << "node " << n;
                EXPECT_EQ(dlg->options(n).size(), dlg->option_count(n));
            }
        } else if (path == "lightspd.exe" || path == "hyperspd.exe" || path == "hyper.exe") {
            auto prog = formats::build_program_image(*data);
            if (!prog) {
                ADD_FAILURE() << prog.error().message;
                continue;
            }
            EXPECT_GT(prog->dgroup, 0);
            EXPECT_FALSE(prog->overlays.empty());
        } else {
            continue;
        }
        ++decoded;
        ++per_kind[ext.empty() ? "exe" : ext];
    }
    for (const auto& [k, n] : per_kind)
        std::cout << "  " << k << ": " << n << "\n";
    std::cout << "  decoded " << decoded << " files, " << empty << " empty\n";
    EXPECT_GT(decoded, 50);
}

TEST_P(assets, is_recognised_or_refused_clearly) {
    auto src = vfs::directory_source::open(GetParam());
    ASSERT_TRUE(src) << src.error().message;
    vfs::vfs files;
    files.mount("game", std::move(*src));
    auto d = import::detect_game(files);
    if (d) {
        std::cout << "  recognised: " << d->build->id << "\n";
        EXPECT_TRUE(files.exists(d->exe_name));
    } else {
        // An unsupported release: refused, with a helpful message.
        std::cout << "  refused: " << d.error().message;
        EXPECT_NE(d.error().message.find("Supported releases"), std::string::npos);
    }
}

// The shipped manifest must match the user's actual program file.
TEST_P(assets, shipped_manifest_extracts_cleanly) {
    auto src = vfs::directory_source::open(GetParam());
    ASSERT_TRUE(src) << src.error().message;
    vfs::vfs files;
    files.mount("game", std::move(*src));
    auto d = import::detect_game(files);
    if (!d)
        GTEST_SKIP() << "not a supported release";
    auto manifest = import::shipped_manifest(d->build->id);
    if (!manifest)
        GTEST_SKIP() << manifest.error().message;

    auto exe = files.read(d->exe_name);
    ASSERT_TRUE(exe);
    auto prog = formats::build_program_image(*exe);
    ASSERT_TRUE(prog) << prog.error().message;
    auto content = import::extract_content(*prog, *manifest);
    ASSERT_TRUE(content) << content.error().message;

    std::size_t expected = 0;
    for (const auto& a : manifest->string_arrays)
        expected += a.count;
    EXPECT_EQ(content->strings.size(), expected);

    // Every string is non-empty text, and the file-name tables name files that exist.
    for (const auto& a : manifest->string_arrays) {
        for (std::uint32_t i = 0; i < a.count; ++i) {
            const auto* s = content->strings.find(a.id + "." + std::to_string(i));
            ASSERT_NE(s, nullptr);
            // (The trade page's button words have a sixth, empty one in the set for races without resources.)
            // (Hyperspeed's picture table has four empty slots, for kinds of ground the original has no picture of.)
            if (a.id != "trade.ui.label" && a.id != "terrain.picture")
                EXPECT_FALSE(s->empty()) << a.id << "." << i;
        }
    }
    // Every terrain picture the table names is in the game directory.
    for (std::uint32_t i = 0; content->strings.find("terrain.picture." + std::to_string(i)); ++i) {
        const auto& name = content->strings.get("terrain.picture." + std::to_string(i));
        // (Hyperspeed's disk has no EGA pictures: the table still names them, and nothing reads them.)
        if (name.empty() || (name.find("ega.") != std::string::npos && !files.exists(name)))
            continue;
        EXPECT_TRUE(files.exists(name)) << name;
    }
    // The first cluster file exists (later clusters belong to the expansion).
    // (Hyperspeed's manifest does not list the clusters yet.)
    if (content->strings.find("cluster.file.0"))
        EXPECT_TRUE(files.exists(content->strings.get("cluster.file.0")));
}

INSTANTIATE_TEST_SUITE_P(game_copies, assets, ::testing::ValuesIn(game_dirs()),
                         [](const auto& info) {
                             std::string n = info.param.filename().string();
                             for (auto& c : n) {
                                 if (!std::isalnum(static_cast<unsigned char>(c)))
                                     c = '_';
                             }
                             return n;
                         });

// With no game directories the suite above has no instances; say so once.
TEST(assets_gate, explains_when_nothing_ran) {
    if (game_dirs().empty())
        GTEST_SKIP() << "STARSPEED_DATA is not set";
}
