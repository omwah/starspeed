// The original games' models drawn by the GPU (present/original_meshes.h; lavapipe in the suite),
// from the player's own copies (STARSPEED_DATA; skipped without them unless
// STARSPEED_REQUIRE_DATA=1), against the original renderer's own pictures of them. The GPU draws
// them at k pixels a unit with its own edges, so the two are compared in shape, not pixel for
// pixel: at the middle of each unit's block, the pixels drawn by one and by the other mostly
// coincide, and where both drew, mostly in the same palette index. Where the GPU does not draw
// (the pass's own drawing on the processor) the original's picture is laid on exactly.
#include "assets/game_data.h"
#include "content/convert.h"
#include "dos16/formats/packed.h"
#include "ext/mod_discovery.h"
#include "formats/original/model.h"
#include "games/builtin_modules.h"
#include "games/common/campaign/campaign.h"
#include "games/common/hooks/screen_catalog.h"
#include "games/common/host/game_host.h"
#include "games/common/preferences.h"
#include "games/common/screens/screens.h"
#include "games/common/session.h"
#include "games/common/space3d/computed_tables.h"
#include "games/common/ui/ui.h"
#include "games/dos16/combat/dos_fight.h"
#include "games/dos16/present/original_meshes.h"
#include "games/dos16/present/original_presentation.h"
#include "games/dos16/space3d/object_renderer.h"
#include "gpu_frame_check.h"
#include "temp_root.h"
#include "vfs/vfs.h"

#include <cctype>
#include <cstring>
#include <fstream>
#include <gtest/gtest.h>
#include <string>

namespace {

using namespace starspeed;
namespace fs = std::filesystem;

/// The file `name` in `dir`, in any case (empty where there is none).
core::byte_vector read_any_case(const fs::path& dir, std::string name) {
    for (auto& c : name)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    std::error_code error;
    for (fs::directory_iterator entry(dir, error), end; !error && entry != end;
         entry.increment(error)) {
        auto found = entry->path().filename().string();
        for (auto& c : found)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (found != name)
            continue;
        std::ifstream in(entry->path(), std::ios::binary);
        return core::byte_vector(std::istreambuf_iterator<char>(in), {});
    }
    return {};
}

/// A palette in which every index has a colour of its own.
content::palette test_palette() {
    content::palette pal;
    for (std::size_t i = 0; i < 256; ++i)
        pal.colors[i] = {static_cast<std::uint8_t>(i), static_cast<std::uint8_t>(255 - i),
                         static_cast<std::uint8_t>((i * 7) & 0xFF)};
    return pal;
}

/// How a picture of the GPU's (red the index, at `k` pixels a unit) and one of the original's
/// (indices, drawn where `zeros` and `full` agree) agree, read at the middle of each unit's block.
struct agreement {
    std::size_t original = 0, gpu = 0, both = 0, same = 0;
    double overlap() const {
        const auto either = original + gpu - both;
        return either ? static_cast<double>(both) / static_cast<double>(either) : 1.0;
    }
    double same_index() const {
        return both ? static_cast<double>(same) / static_cast<double>(both) : 1.0;
    }
};

agreement compare(const content::image& gpu, int k, const std::vector<std::uint8_t>& zeros,
                  const std::vector<std::uint8_t>& full) {
    agreement a;
    for (int y = 0; y < 200; ++y)
        for (int x = 0; x < 320; ++x) {
            const auto at = static_cast<std::size_t>(y * 320 + x);
            const bool drawn = zeros[at] == full[at];
            const auto* g = &gpu.pixels[(static_cast<std::size_t>(y * k + k / 2) *
                                             static_cast<std::size_t>(gpu.width) +
                                         static_cast<std::size_t>(x * k + k / 2)) *
                                        4];
            const bool on_gpu = g[3] != 0;
            a.original += drawn;
            a.gpu += on_gpu;
            if (drawn && on_gpu) {
                ++a.both;
                a.same += g[0] == zeros[at];
            }
        }
    return a;
}

class gpu_original_models : public ::testing::Test {
protected:
    void SetUp() override {
        std::string why;
        g = test::gpu_frames::open(why);
        if (!g) {
            if (test::gpu_required())
                FAIL() << "STARSPEED_REQUIRE_GPU=1 and no GPU: " << why;
            GTEST_SKIP() << "no GPU (" << why << "); set STARSPEED_REQUIRE_GPU=1 to fail instead";
        }
    }

    /// Every object of the catalogs in the game with `program`, at three turns, drawn by the
    /// original renderer and by the GPU at `k` pixels a unit, compared.
    void draw_catalogs(const char* program, std::initializer_list<const char*> files) {
        const auto dir = test::find_game_dir(program);
        if (dir.empty())
            GTEST_SKIP() << "STARSPEED_DATA has no directory with " << program;
        const auto made = games::space3d::computed_trig_tables();
        const games::space3d::trig trig(made.tables, made.octants);
        const auto pal = test_palette();
        int cases = 0, drawn_on_gpu = 0;
        double worst_overlap = 1, worst_same = 1, worst_large = 1, sum_overlap = 0, sum_same = 0;
        std::string worst_case;
        for (const char* file : files) {
            const auto bytes = read_any_case(dir, file);
            ASSERT_FALSE(bytes.empty()) << program << ": no " << file;
            auto unpacked = formats::unpack_data_file(bytes);
            ASSERT_TRUE(unpacked) << file;
            auto catalog = formats::parse_model_catalog(*unpacked);
            ASSERT_TRUE(catalog) << file << ": " << catalog.error().message;
            catalog->name = file;
            for (const int k : {1, 2, 4}) {
                auto drawing = games::present::make_original_mesh_presentation(k);
                drawing->use_gpu(g->painters_gpu());
                auto painter = drawing->make_painter(trig);
                games::space3d::object_renderer original(trig);
                games::present::view3d view;
                view.camera = {{{32767, 0, 0}, {0, 32767, 0}, {0, 0, 32767}}};
                view.zoom = 0x80;
                view.window = {0, 0, 319, 199, 160, 100};
                view.colours = &games::present::own_colours;
                original.set_view(view.camera, view.zoom, view.wide_pixels);
                original.set_window(view.window);
                original.set_colours(games::present::own_colours);
                for (std::size_t n = 0; n < catalog->objects.size(); ++n) {
                    const auto& object = catalog->objects[n];
                    if (object.detail.empty())
                        continue;
                    const int radius = object.detail.front().body.radius;
                    for (const auto turn : {std::array<std::uint16_t, 3>{0x2000, 0x0800, 0},
                                            std::array<std::uint16_t, 3>{0x9000, 0x1800, 0x0400},
                                            std::array<std::uint16_t, 3>{0x4000, 0xF000, 0x2000}}) {
                        const auto orientation =
                            games::space3d::rotation_zyx(trig, turn[0], turn[1], turn[2]);
                        const auto distance = static_cast<std::int16_t>(-std::max(radius * 3, 64));
                        std::array<std::int16_t, 32> animation{};
                        animation[1] = animation[2] = 1;
                        // The original's picture, on zeros and on 255s.
                        std::vector<std::uint8_t> zeros(320 * 200, 0), full(320 * 200, 255);
                        for (auto* p : {&zeros, &full})
                            original.draw({p->data(), 320}, object, 0, 0, distance, orientation,
                                          animation);
                        // The GPU's.
                        render::mesh_layer layer;
                        layer.start(320 * k, 200 * k);
                        std::vector<std::uint8_t> indexed(320 * 200, 0);
                        games::present::paint_target target{
                            indexed.data(), 320, layer.pixels(), 320 * k, 200 * k, k, &layer};
                        painter->begin(view, target);
                        auto model = games::present::object_of(*catalog, n);
                        model.z = distance;
                        model.orientation = orientation;
                        model.animation = animation;
                        painter->draw(model);
                        painter->end();
                        ASSERT_TRUE(std::all_of(indexed.begin(), indexed.end(), [](std::uint8_t v) {
                            return v == 0;
                        })) << "with a layer, nothing is drawn on the indexed picture";
                        ASSERT_EQ(layer.passes().size(), 1u);
                        const auto& pass = layer.passes().front();
                        EXPECT_TRUE(pass.indices);
                        EXPECT_TRUE(pass.on_gpu);
                        const auto drawn_original = static_cast<std::size_t>(
                            std::count_if(zeros.begin(), zeros.end(),
                                          [&, i = std::size_t{0}](std::uint8_t) mutable {
                                              const bool d = zeros[i] == full[i];
                                              ++i;
                                              return d;
                                          }));
                        if (pass.draws.empty()) {
                            EXPECT_EQ(drawn_original, 0u) << file << " object " << n;
                        } else {
                            auto gpu =
                                g->gpu().draw_layer(320 * k, 200 * k, pass.scissor, pass.draws);
                            ASSERT_TRUE(gpu) << gpu.error().message;
                            ++drawn_on_gpu;
                            // (A model that covers a handful of pixels is all edges: compared only
                            // where it covers some.)
                            if (drawn_original >= 40) {
                                const auto a = compare(*gpu, k, zeros, full);
                                ++cases;
                                sum_overlap += a.overlap();
                                sum_same += a.same_index();
                                const std::string told = std::string(file) + " object " +
                                                         std::to_string(n) + " k " +
                                                         std::to_string(k);
                                if (a.overlap() < worst_overlap) {
                                    worst_overlap = a.overlap();
                                    worst_case = told;
                                }
                                worst_same = std::min(worst_same, a.same_index());
                                // (Edges may differ by a pixel either way: a small model is
                                // mostly edges, a large one mostly inside.)
                                EXPECT_GE(a.overlap(), drawn_original >= 400 ? 0.78 : 0.6) << told;
                                EXPECT_GE(a.same_index(), 0.8) << told;
                                if (drawn_original >= 400)
                                    worst_large = std::min(worst_large, a.overlap());
                            }
                        }
                        // Laid on with no GPU to draw it: the original's own picture, each pixel
                        // a block of k x k in the layer's palette.
                        layer.set_palette(pal);
                        drawing->use_gpu(nullptr);
                        const auto& laid = layer.picture();
                        drawing->use_gpu(g->painters_gpu());
                        std::size_t wrong = 0;
                        for (int y = 0; y < 200 * k; ++y)
                            for (int x = 0; x < 320 * k; ++x) {
                                const auto at = static_cast<std::size_t>(y / k * 320 + x / k);
                                const auto* p = &laid.pixels[(static_cast<std::size_t>(y) * 320 *
                                                                  static_cast<std::size_t>(k) +
                                                              static_cast<std::size_t>(x)) *
                                                             4];
                                if (zeros[at] != full[at]) {
                                    wrong += p[3] != 0;
                                    continue;
                                }
                                const auto c = pal.colors[zeros[at]];
                                wrong += p[0] != c.r || p[1] != c.g || p[2] != c.b || p[3] != 255;
                            }
                        EXPECT_EQ(wrong, 0u) << file << " object " << n << " k " << k;
                    }
                }
            }
        }
        ASSERT_GT(cases, 10) << "enough models compared";
        EXPECT_GT(drawn_on_gpu, cases);
        const double mean_overlap = sum_overlap / cases, mean_same = sum_same / cases;
        EXPECT_GE(mean_overlap, 0.88);
        EXPECT_GE(mean_same, 0.93);
        std::fprintf(stderr,
                     "%s: %d models compared: overlap mean %.4f worst %.4f (%s), of the large "
                     "worst %.4f; same index mean %.4f worst %.4f\n",
                     program, cases, mean_overlap, worst_overlap, worst_case.c_str(), worst_large,
                     mean_same, worst_same);
    }

    /// A practice fight of the game with `program`, its presentation drawing the models on the
    /// test's device (`per_unit` pixels a unit, turned on as the launcher does), beside one on the
    /// default path: every few ticks the frame made by the executor, by the software executor (with
    /// the models read back from the GPU, and with no GPU the original's laid on as the original
    /// draws them) and the default path's picture.
    ///
    /// With `lights`, a fight against a species whose ships fire beams (4, at level 2) in place of
    /// the practice, and the frames compared those whose world has beams or a ray (and every
    /// `every`th), until `ticks` or 30 of them: what the cockpit draws after the models (the
    /// beams, a ray, the glare) must be over them as the original draws it: every pixel the
    /// default path shows in a beam's or a ray's colour where a model of another colour lies under
    /// it is that colour in the GPU's picture too.
    void fight(const char* program, int per_unit, int ticks = 240, int every = 6,
               bool lights = false) {
        const auto dir = test::find_game_dir(program);
        if (dir.empty())
            GTEST_SKIP() << "STARSPEED_DATA has no directory with " << program;
        struct run {
            vfs::vfs files;
            std::unique_ptr<games::host::game_host> host;
            games::common::campaign* game = nullptr;
            std::unique_ptr<games::session> session;
            games::screens::combat_screen* fight = nullptr;
        };
        const auto start = [&](run& r, bool models) {
            auto src = vfs::directory_source::open(dir);
            ASSERT_TRUE(src);
            r.files.mount("game", std::move(*src));
            auto host = games::host::game_host::open(r.files);
            ASSERT_TRUE(host) << host.error().message;
            r.host = std::move(*host);
            ASSERT_TRUE(r.host->load_modules(games::builtin_modules(), ext::player_mods{}));
            const auto saves = test_files::temp_root() / "starspeed_gpu_original_models";
            auto loaded = games::common::campaign::load(r.files, saves, r.host->random());
            ASSERT_TRUE(loaded) << loaded.error().message;
            r.game = r.host->keep(std::move(*loaded));
            r.game->use_services(r.host->services());
            auto& drawing = r.game->presentation_service();
            auto* const original = games::present::as_original(drawing);
            ASSERT_NE(original, nullptr);
            r.session = std::make_unique<games::session>(
                r.game->font(), games::ui::default_bindings(), r.game->cockpit_font(), &drawing);
            auto screen = lights ? r.game->make_combat(4, 2) : r.game->make_practice(2);
            ASSERT_NE(screen, nullptr);
            r.fight = dynamic_cast<games::screens::combat_screen*>(screen.get());
            if (lights) {
                ASSERT_NE(r.fight, nullptr);
            }
            r.session->screens().push(std::move(screen));
            // (Turned on with the screen up, as from the settings.)
            if (models) {
                drawing.use_gpu(g->painters_gpu());
                original->use_original_meshes(per_unit);
                r.session->renew_renderer();
                r.session->describe_frames(true);
            }
        };
        run gpu_run, plain_run;
        start(gpu_run, true);
        if (HasFatalFailure())
            return;
        start(plain_run, false);
        if (HasFatalFailure())
            return;
        ASSERT_TRUE(gpu_run.game->presentation_service().draws_meshes());
        ASSERT_FALSE(plain_run.game->presentation_service().draws_meshes());
        g->executor().forget();
        int pictures = 0, drawn_here = 0, with_models = 0, with_layer = 0, as_default = 0,
            whole = 0;
        std::size_t most_apart = 0, outside = 0;
        double worst_share = 0;
        std::size_t over_models = 0, under_models = 0;
        int lit_frames = 0;
        for (int t = 1; t <= ticks && lit_frames < 30; ++t) {
            for (auto* r : {&gpu_run, &plain_run}) {
                auto& session = *r->session;
                if (t == 20)
                    session.feed({input::input_event::kind::button, "key:a", true, 0, 0});
                if (t == 120)
                    session.feed({input::input_event::kind::button, "key:a", false, 0, 0});
                if (t == 30)
                    session.feed({input::input_event::kind::button, "key:left", true, 0, 0});
                if (t == 90)
                    session.feed({input::input_event::kind::button, "key:left", false, 0, 0});
                ASSERT_TRUE(session.tick());
            }
            bool lit = false;
            if (lights) {
                if (gpu_run.session->screens().top() != gpu_run.fight)
                    break;
                const auto& w = gpu_run.fight->sim().dos()->world_ref();
                lit = !w.beams.empty() || w.ray.has_value();
            }
            if (t % every != 0 && !lit)
                continue;
            lit_frames += lit;
            const auto f = gpu_run.session->draw_frame();
            ASSERT_EQ(f.picture, nullptr) << "a frame told in its planes";
            ASSERT_EQ(f.width, 320 * per_unit);
            ASSERT_EQ(f.height, 200 * per_unit);
            const auto made = g->make(f);
            ASSERT_FALSE(made.pixels.empty()) << g->error;
            const bool layer_drawn = g->executor().sent().layer_drawn;
            // (The same frame made on the processor, the models read back: as when a blow's shake
            // moves the picture.)
            content::image soft;
            render::execute_software(f, soft);
            EXPECT_EQ(soft.pixels, made.pixels) << program << " tick " << t;
            // (With no GPU to draw them, the original's own.)
            auto& drawing = gpu_run.game->presentation_service();
            drawing.use_gpu(nullptr);
            render::execute_software(f, soft);
            // (The pixels the original's own models cover, as laid on by the processor.)
            std::size_t model_pixels = 0;
            content::image laid;
            if (f.meshes) {
                f.meshes->paint_into(laid);
                for (std::size_t i = 3; i < laid.pixels.size(); i += 4)
                    model_pixels += laid.pixels[i] != 0;
            }
            drawing.use_gpu(g->painters_gpu());
            // The scissors of the passes of models, where the GPU's picture may differ.
            std::vector<std::uint8_t> may_differ(static_cast<std::size_t>(f.width) * f.height, 0);
            bool models = false;
            if (f.meshes)
                for (const auto& pass : f.meshes->passes()) {
                    EXPECT_TRUE(pass.indices);
                    models = models || !pass.draws.empty();
                    for (int y = std::max(0, pass.scissor.y);
                         y < std::min(f.height, pass.scissor.y + pass.scissor.h); ++y)
                        for (int x = std::max(0, pass.scissor.x);
                             x < std::min(f.width, pass.scissor.x + pass.scissor.w); ++x)
                            may_differ[static_cast<std::size_t>(y) * f.width + x] = 1;
                }
            ++pictures;
            with_models += models;
            with_layer += f.meshes != nullptr;
            drawn_here += layer_drawn;
            std::size_t apart = 0;
            for (std::size_t i = 0; i < may_differ.size(); ++i) {
                const bool differs = std::memcmp(&made.pixels[i * 4], &soft.pixels[i * 4], 4) != 0;
                apart += differs;
                outside += differs && !may_differ[i];
            }
            most_apart = std::max(most_apart, apart);
            worst_share = std::max(worst_share, model_pixels ? static_cast<double>(apart) /
                                                                   static_cast<double>(model_pixels)
                                                             : 0.0);
            EXPECT_LT(apart, may_differ.size() / 25) << program << " tick " << t;
            // (The GPU's models differ from the original's at their edges, not all over.)
            EXPECT_LT(apart, model_pixels / 2 + 50) << program << " tick " << t;
            // The software executor's picture is the default path's, each pixel k by k.
            const auto plain = plain_run.session->draw_frame();
            ASSERT_NE(plain.picture, nullptr);
            const auto truth = content::to_rgba(*plain.picture);
            ASSERT_TRUE(truth);
            std::size_t unlike = 0;
            for (int y = 0; y < f.height; ++y)
                for (int x = 0; x < f.width; ++x) {
                    const auto* a = &soft.pixels[(static_cast<std::size_t>(y) * f.width + x) * 4];
                    const auto* b = &truth->pixels[(static_cast<std::size_t>(y / per_unit) * 320 +
                                                    static_cast<std::size_t>(x / per_unit)) *
                                                   4];
                    unlike += a[0] != b[0] || a[1] != b[1] || a[2] != b[2];
                }
            // (A frame a blow's shake moved was made whole as it was drawn, the models read back.)
            if (f.meshes) {
                as_default += unlike == 0;
            } else {
                ++whole;
                EXPECT_LT(unlike, truth->pixels.size() / 4 * per_unit * per_unit / 25)
                    << program << " tick " << t;
            }
            // What the default path shows in a beam's colour (0x0D) or a ray's and the glare's
            // (0x10) where a model of another colour is under it: over the model in the GPU's
            // picture too.
            if (f.meshes && !laid.pixels.empty() && laid.width == f.width) {
                const auto& pal = f.meshes->palette();
                for (int y = 0; y < f.height; ++y)
                    for (int x = 0; x < f.width; ++x) {
                        const auto i = static_cast<std::size_t>(y) * f.width + x;
                        const auto index =
                            plain.picture->pixels[static_cast<std::size_t>(y / per_unit) * 320 +
                                                  static_cast<std::size_t>(x / per_unit)];
                        if ((index != 0x0D && index != 0x10) || laid.pixels[i * 4 + 3] == 0)
                            continue;
                        const auto c = pal.colors[index];
                        if (laid.pixels[i * 4] == c.r && laid.pixels[i * 4 + 1] == c.g &&
                            laid.pixels[i * 4 + 2] == c.b)
                            continue;
                        ++over_models;
                        // (Shown as the default path shows it: not the model's colour.)
                        const auto* shown =
                            &truth->pixels[(static_cast<std::size_t>(y / per_unit) * 320 +
                                            static_cast<std::size_t>(x / per_unit)) *
                                           4];
                        if (std::memcmp(&made.pixels[i * 4], shown, 3) != 0)
                            ++under_models;
                    }
            }
        }
        EXPECT_GT(pictures, 0);
        EXPECT_GT(with_models, 0) << "the fight shows models";
        EXPECT_EQ(drawn_here, with_layer) << "every frame's models drawn by the GPU in the frame";
        EXPECT_GE(with_layer, with_models);
        EXPECT_EQ(outside, 0u) << "the GPU's picture differs only where models may be";
        EXPECT_EQ(as_default + whole, pictures)
            << "with the original's own models laid on, the default path's picture";
        EXPECT_EQ(under_models, 0u)
            << "of " << over_models << " pixels drawn over models after them, some are under";
        if (lights) {
            EXPECT_GT(lit_frames, 0) << "frames with beams or a ray";
            EXPECT_GT(over_models, 100u) << "beams drawn over the models";
        }
        std::fprintf(stderr,
                     "%s at %d a unit: %d pictures, %d with models, at most %zu pixels apart (at "
                     "most %.3f of the models' pixels), %zu pixels drawn over models after "
                     "them, %d frames with beams or a ray\n",
                     program, per_unit, pictures, with_models, most_apart, worst_share, over_models,
                     lit_frames);
    }

    std::unique_ptr<test::gpu_frames> g;
};

TEST_F(gpu_original_models, lightspeeds_models_drawn_by_the_gpu_are_the_originals_in_shape) {
    draw_catalogs("lightspd.exe", {"us3d.zdt", "brood13d.zdt", "venge3d.zdt", "first3d.zdt"});
}

TEST_F(gpu_original_models, hyperspeeds_models_drawn_by_the_gpu_are_the_originals_in_shape) {
    draw_catalogs("HYPER.EXE", {"US3D.ZDT", "HUMAN3D.ZDT", "ZOR3D.ZDT", "MOON3D.ZDT"});
}

} // namespace

namespace {

TEST_F(gpu_original_models, lightspeeds_practice_fight_draws_its_models_on_the_gpu) {
    fight("lightspd.exe", 3);
}

TEST_F(gpu_original_models, hyperspeeds_practice_fight_draws_its_models_on_the_gpu) {
    fight("HYPER.EXE", 2);
}

TEST_F(gpu_original_models, lightspeeds_beams_go_over_the_models_the_gpu_draws) {
    fight("lightspd.exe", 3, 6000, 60, true);
}

TEST_F(gpu_original_models, hyperspeeds_beams_go_over_the_models_the_gpu_draws) {
    fight("HYPER.EXE", 2, 6000, 60, true);
}

/// A game with `program` as the launcher runs it, whose screens are asked for by name.
struct named_run {
    vfs::vfs files;
    std::unique_ptr<games::host::game_host> host;
    games::common::campaign* game = nullptr;
    std::shared_ptr<games::preferences> kept =
        std::make_shared<games::preferences>(settings::settings{});
    std::unique_ptr<games::session> session;

    void open(const fs::path& dir) {
        auto src = vfs::directory_source::open(dir);
        ASSERT_TRUE(src);
        files.mount("game", std::move(*src));
        auto opened = games::host::game_host::open(files);
        ASSERT_TRUE(opened) << opened.error().message;
        host = std::move(*opened);
        ASSERT_TRUE(host->load_modules(games::builtin_modules(), ext::player_mods{}));
        const auto saves = test_files::temp_root() / "starspeed_gpu_original_models";
        auto loaded = games::common::campaign::load(files, saves, host->random());
        ASSERT_TRUE(loaded) << loaded.error().message;
        game = host->keep(std::move(*loaded));
        game->use_services(host->services());
        game->use_events(host->events());
        game->use_game_data(host->data());
        game->set_actions(host->actions());
        game->set_preferences(kept);
        host->random().seed(7);
        session =
            std::make_unique<games::session>(game->font(), games::ui::default_bindings(),
                                             game->cockpit_font(), &game->presentation_service());
        session->set_preferences(kept);
    }
    std::unique_ptr<games::ui::screen> screen(const char* name) {
        return ext::service_ref<games::hooks::screen_catalog>(host->services())
            ->make(*host, name, {});
    }
};

/// The screen `name` of the game with `program`, played for `ticks` with its models drawn by the
/// GPU at `per_unit` pixels a unit, beside one as the original draws it: some of its frames have
/// models, every frame is drawn by the GPU, and at the middles of the units the two are the same
/// but for the edges of the models.
void models_of_a_screen(test::gpu_frames& g, const char* program, const char* name, int per_unit,
                        int ticks) {
    const auto dir = test::find_game_dir(program);
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with " << program;
    named_run with, plain;
    for (auto* r : {&with, &plain}) {
        r->open(dir);
        if (::testing::Test::HasFatalFailure())
            return;
        auto screen = r->screen(name);
        ASSERT_NE(screen, nullptr) << name;
        r->session->screens().push(std::move(screen));
    }
    auto& drawing = with.game->presentation_service();
    drawing.use_gpu(g.painters_gpu());
    games::present::as_original(drawing)->use_original_meshes(per_unit);
    with.session->renew_renderer();
    with.session->describe_frames(true);
    g.executor().forget();
    int models = 0, pictures = 0;
    std::size_t worst = 0;
    for (int t = 1; t <= ticks; ++t) {
        ASSERT_TRUE(with.session->tick());
        ASSERT_TRUE(plain.session->tick());
        if (with.session->screens().empty() || plain.session->screens().empty())
            break;
        if (t % 40 != 0)
            continue;
        const auto f = with.session->draw_frame();
        if (f.meshes)
            for (const auto& pass : f.meshes->passes())
                models += !pass.draws.empty();
        const auto made = g.make(f);
        ASSERT_FALSE(made.pixels.empty()) << g.error;
        const auto truth = content::to_rgba(*plain.session->draw_frame().picture);
        ASSERT_TRUE(truth);
        std::size_t unlike = 0;
        for (int y = 0; y < 200; ++y)
            for (int x = 0; x < 320; ++x) {
                const auto at = static_cast<std::size_t>(y * per_unit + per_unit / 2) *
                                    static_cast<std::size_t>(made.width) +
                                static_cast<std::size_t>(x * per_unit + per_unit / 2);
                unlike +=
                    std::memcmp(&made.pixels[at * 4],
                                &truth->pixels[static_cast<std::size_t>(y * 320 + x) * 4], 3) != 0;
            }
        ++pictures;
        worst = std::max(worst, unlike);
        EXPECT_LT(unlike, 320u * 200u / 50u) << name << " tick " << t;
    }
    EXPECT_GT(models, 0) << name << " shows models drawn by the GPU";
    std::fprintf(stderr, "%s %s: %d pictures, %d views of models, at most %zu units unlike\n",
                 program, name, pictures, models, worst);
}

/// The Settings, Display page of the game with `program`: the line of the models drawn by the GPU
/// is there where it is offered, the last, and turns the setting over.
void the_display_page(const char* program) {
    const auto dir = test::find_game_dir(program);
    if (dir.empty())
        GTEST_SKIP() << "STARSPEED_DATA has no directory with " << program;
    named_run run;
    run.open(dir);
    if (::testing::Test::HasFatalFailure())
        return;
    auto& session = *run.session;
    const auto& kept = run.kept;
    auto first = run.screen("main_menu");
    ASSERT_NE(first, nullptr);
    session.screens().push(std::move(first));
    const auto menu = [&session] {
        return dynamic_cast<games::screens::cockpit_menu_screen*>(session.screens().top());
    };
    const auto line_of = [&menu](const std::string& label) {
        if (menu())
            for (std::size_t i = 0; i < menu()->items().size(); ++i)
                if (menu()->items()[i].label == label)
                    return static_cast<int>(i);
        return -1;
    };
    const auto press = [&session](const char* key) {
        session.feed({input::input_event::kind::button, key, true, 0, 0});
        ASSERT_TRUE(session.tick());
        session.feed({input::input_event::kind::button, key, false, 0, 0});
        for (int i = 0; i < 6; ++i)
            ASSERT_TRUE(session.tick());
    };
    const auto choose = [&](const std::string& label) {
        const int want = line_of(label);
        ASSERT_GE(want, 0) << label;
        for (int n = 0; n < 20 && static_cast<int>(menu()->selected()) != want; ++n)
            press("key:down");
        ASSERT_EQ(static_cast<int>(menu()->selected()), want) << label;
        press("key:return");
    };
    for (int i = 0; i < 6; ++i)
        ASSERT_TRUE(session.tick());
    choose("Settings");
    choose("Display");
    ASSERT_NE(menu(), nullptr);
    EXPECT_LT(line_of("GPU-drawn models: Off"), 0) << "not offered";
    std::vector<std::string> without;
    for (const auto& item : menu()->items())
        without.push_back(item.label);
    press("key:escape");
    int asked = 0;
    kept->set_gpu_models_offered([&asked] { return ++asked > 0; });
    EXPECT_EQ(asked, 0) << "looked for only as the page is opened";
    choose("Display");
    for (std::size_t i = 0; i < without.size(); ++i)
        EXPECT_EQ(line_of(without[i]), static_cast<int>(i)) << without[i];
    EXPECT_EQ(line_of("GPU-drawn models: Off"), static_cast<int>(without.size()));
    choose("GPU-drawn models: Off");
    EXPECT_TRUE(kept->values().video.gpu_models);
    EXPECT_GE(line_of("GPU-drawn models: On"), 0);
    kept->set_gpu_models_failed(true);
    press("key:up");
    choose("GPU-drawn models: On (not available)");
    EXPECT_FALSE(kept->values().video.gpu_models);
    EXPECT_GE(line_of("GPU-drawn models: Off"), 0);
    EXPECT_EQ(asked, 1);
}

TEST_F(gpu_original_models, lightspeeds_opening_draws_its_models_on_the_gpu) {
    models_of_a_screen(*g, "lightspd.exe", "opening", 3, 6000);
}

TEST_F(gpu_original_models, hyperspeeds_briefing_draws_its_models_on_the_gpu) {
    models_of_a_screen(*g, "HYPER.EXE", "briefing", 3, 16000);
}

TEST(original_models_menu, lightspeeds_display_page_offers_the_models_on_the_gpu) {
    the_display_page("lightspd.exe");
}

TEST(original_models_menu, hyperspeeds_display_page_offers_the_models_on_the_gpu) {
    the_display_page("HYPER.EXE");
}

} // namespace
