// starspeed-studio's window: the playlist's tracks are what the game's log says; its preview shows
// the pictures the game itself draws, after going back in time too, and shows a change before it
// is saved; and the window can be drawn with no display.
#include "engine/platform/gpu.h"
#include "formats/modern/png.h"
#include "games/common/campaign/campaign.h"
#include "games/common/screens/chart_screen.h"
#include "games/common/supply/model_moves.h"
#include "run_program.h"
#include "studio/core/commands.h"
#include "studio/core/preview.h"
#include "studio/core/resources.h"
#include "studio/core/run_program.h"
#include "studio/core/strings.h"
#include "studio/core/timeline_script.h"
#include "studio/window/app.h"
#include "studio/window/body_panel.h"
#include "studio/window/encounter_picture.h"
#include "studio/window/encounter_view.h"
#include "studio/window/fight_feel.h"
#include "studio/window/item_view.h"
#include "studio/window/layout_view.h"
#include "studio/window/map_scene.h"
#include "studio/window/part_view.h"
#include "studio/window/particle_picture.h"
#include "studio/window/particle_view.h"
#include "studio/window/resource_panel.h"
#include "studio/window/resource_picture.h"
#include "studio/window/room_view.h"
#include "studio/window/ship_view.h"
#include "studio/window/sound_view.h"
#include "studio/window/stage.h"
#include "studio/window/system_map.h"
#include "studio/window/system_view.h"
#include "studio/window/talk_view.h"
#include "studio/window/theme.h"
#include "studio/window/timeline.h"
#include "studio/window/word_view.h"
#include "temp_root.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <imgui.h>
#include <imgui_impl_sdlrenderer3.h>
#include <imgui_internal.h>
#include <iterator>
#include <nlohmann/json.hpp>
#include <regex>
#include <set>
#include <span>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

namespace {

namespace fs = std::filesystem;
namespace studio = starspeed::studio;
using json = nlohmann::ordered_json;

const fs::path source = STARSPEED_SOURCE_DIR;

fs::path fresh(const std::string& name) {
    const fs::path dir = starspeed::test_files::temp_root() / name;
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}

studio::studio_session opened(const fs::path& work) {
    const fs::path pack = work / "pack";
    fs::copy(source / "packs/examples/small-flight", pack, fs::copy_options::recursive);
    auto made = studio::project::open(pack, work / "state");
    EXPECT_TRUE(made) << made.error().message;
    return {std::move(*made), STARSPEED_LAUNCHER, "test"};
}

/// A video driver with which a GPU can be had and no display is needed, as the GPU's own tests
/// choose it: the check runs the tests with one that has none. On Linux the software Vulkan is
/// taken where it is installed.
void choose_drivers() {
#ifndef _WIN32
    setenv("SDL_VIDEODRIVER", "offscreen", 1);
    const char* lavapipe = "/usr/share/vulkan/icd.d/lvp_icd.json";
    if (!std::getenv("VK_ICD_FILENAMES") && fs::exists(lavapipe))
        setenv("VK_ICD_FILENAMES", lavapipe, 1);
#endif
}

std::vector<std::uint8_t> pixels_at(studio::stage& on, std::int64_t tick) {
    const auto ran = on.seek(tick);
    EXPECT_TRUE(ran) << ran.error().message;
    const auto* const picture = on.picture();
    EXPECT_NE(picture, nullptr);
    return picture ? picture->pixels : std::vector<std::uint8_t>();
}

std::unique_ptr<studio::stage> staged(const studio::project& pack) {
    auto made = studio::stage::open(pack, nullptr);
    EXPECT_TRUE(made) << made.error().message;
    if (!made)
        return nullptr;
    const auto played = (*made)->play("ashgate_hail", R"({"system": 2})");
    EXPECT_TRUE(played) << played.error().message;
    return std::move(*made);
}

std::string bytes_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

/// The window's panels with no window: drawn into nothing, the pointer fed by the test.
class panels_alone {
public:
    explicit panels_alone(studio::studio_session& on, int width = 1280, int height = 800,
                          std::shared_ptr<starspeed::render::gpu_surface> gpu = nullptr) {
        surface_ = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBA32);
        renderer_ = SDL_CreateSoftwareRenderer(surface_);
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures; // (nothing is drawn)
        io.DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));
        const auto fonts = studio::set_theme(source / "app/studio/fonts");
        panels = std::make_unique<studio::app>(on, nullptr, renderer_, std::move(gpu));
        panels->font = fonts;
    }
    ~panels_alone() {
        panels.reset();
        if (painting_)
            ImGui_ImplSDLRenderer3_Shutdown();
        ImGui::DestroyContext();
        SDL_DestroyRenderer(renderer_);
        SDL_DestroySurface(surface_);
    }
    void frame() {
        ImGui::GetIO().DeltaTime = 1.0f / 60;
        ImGui::NewFrame();
        panels->frame();
        ImGui::Render();
        if (painting_)
            ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer_);
    }
    void click(float x, float y) {
        ImGuiIO& io = ImGui::GetIO();
        io.AddMousePosEvent(x, y);
        frame();
        io.AddMouseButtonEvent(0, true);
        frame();
        io.AddMouseButtonEvent(0, false);
        frame();
        frame();
    }
    /// Presses at `from`, moves to `to` by steps and lets go.
    void drag(ImVec2 from, ImVec2 to, int button = 0) {
        ImGuiIO& io = ImGui::GetIO();
        rest();
        io.AddMousePosEvent(from.x, from.y);
        frame();
        io.AddMouseButtonEvent(button, true);
        frame();
        for (int i = 1; i <= 8; ++i) {
            const float t = static_cast<float>(i) / 8;
            io.AddMousePosEvent(from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t);
            frame();
        }
        io.AddMouseButtonEvent(button, false);
        frame();
        frame();
    }
    /// Long enough that the next press is no double click.
    void rest() {
        for (int i = 0; i < 24; ++i)
            frame();
    }
    /// Draws the panels for real from here on, so that a picture of them can be saved.
    void paint() {
        ImGui::GetIO().BackendFlags &= ~ImGuiBackendFlags_RendererHasTextures;
        ImGui_ImplSDLRenderer3_Init(renderer_);
        painting_ = true;
    }
    void save(const fs::path& file) {
        for (int i = 0; i < 4; ++i)
            frame();
        SDL_SetRenderDrawColor(renderer_, 0x15, 0x13, 0x1a, 255);
        SDL_RenderClear(renderer_);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer_);
        SDL_RenderPresent(renderer_);
        starspeed::content::image shot;
        shot.width = surface_->w;
        shot.height = surface_->h;
        shot.format = starspeed::content::pixel_format::rgba8;
        for (int y = 0; y < surface_->h; ++y) {
            const auto* row = static_cast<const std::uint8_t*>(surface_->pixels) +
                              static_cast<std::ptrdiff_t>(y) * surface_->pitch;
            shot.pixels.insert(shot.pixels.end(), row, row + surface_->w * 4);
        }
        const auto png = starspeed::formats::encode_png(shot);
        ASSERT_TRUE(png);
        std::ofstream out(file, std::ios::binary);
        out.write(reinterpret_cast<const char*>(png->data()),
                  static_cast<std::streamsize>(png->size()));
    }
    std::unique_ptr<studio::app> panels;

private:
    SDL_Surface* surface_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    bool painting_ = false;
};

TEST(StudioTimeline, TheCallsOfALogBecomeTracks) {
    const auto read = studio::read_timeline({
        "scene3d s: tick 0: fade in in 70 ticks",
        "scene3d s: tick 0: view wide",
        "scene3d s: tick 0: body:move tug in 100 ticks",
        "scene3d s: tick 1: say low (Warden): Come.",
        "scene3d s: tick 50: unsay low",
        "scene3d s: tick 60: view close",
        "scene3d s: tick 60: sound effect.hum (1)",
        "scene3d s: tick 60: wait 40",
        "scene3d s: ended at tick 100",
        "something else the game said",
    });
    EXPECT_EQ(read.length, 100);
    EXPECT_TRUE(read.ends);
    ASSERT_EQ(read.tracks.size(), 5u);
    const auto& camera = read.tracks[0];
    ASSERT_EQ(camera.items.size(), 2u);
    EXPECT_EQ(camera.items[0].label, "wide");
    EXPECT_EQ(camera.items[0].end, 60);
    EXPECT_EQ(camera.items[1].end, 100);
    EXPECT_EQ(read.tracks[1].name, "tug");
    EXPECT_EQ(read.tracks[1].items[0].end, 100);
    EXPECT_EQ(read.tracks[2].items[0].label, "effect.hum");
    EXPECT_EQ(read.tracks[3].items[0].end, 50); // the words, until they are taken away
    EXPECT_EQ(read.tracks[4].items[0].end, 70); // the fade
}

/// A session on a fresh copy of a pack of the repository, which starts `game`.
studio::studio_session on_pack(const fs::path& work, const std::string& pack,
                               const fs::path& game) {
    fs::copy(source / pack, work / "pack", fs::copy_options::recursive);
    auto made = studio::project::open(work / "pack", work / "state");
    EXPECT_TRUE(made) << made.error().message;
    return {std::move(*made), game, "test"};
}

TEST(StudioWords, EveryKeyTheWindowAsksForHasEnglish) {
    const std::regex key(
        "\"(?!clip\\.(?:add|move_cut)\")((app|menu|workspace|button|transport|check|browser|"
        "preview|inspector|"
        "playlist|track|"
        "hint|close|error|edit|row|add|clip|new|label|rooms|step|op|facing|lights|assets|"
        "particles|systems|goods|ships|parts|all_words|play|sounds|items|moves|phases)\\.[a-z_]+"
        "(?:\\.[a-z_]+)*)\"");
    int found = 0;
    for (const auto& entry : fs::directory_iterator(source / "app/studio/window")) {
        std::ifstream in(entry.path(), std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in),
                               std::istreambuf_iterator<char>()};
        for (std::sregex_iterator at(text.begin(), text.end(), key), end; at != end; ++at, ++found)
            EXPECT_TRUE(studio::has_words((*at)[1].str()))
                << (*at)[1] << " in " << entry.path().filename();
    }
    EXPECT_GT(found, 80);
    // (The panels' keys are put together from these.)
    for (const auto kind : studio::resource_kinds)
        for (const char* key : {"assets.one.", "assets.many."})
            EXPECT_TRUE(studio::has_words(key + std::string(kind))) << key << kind;
    for (const char* panel : {"browser",
                              "encounters",
                              "composed",
                              "edit",
                              "happens",
                              "encounter_inspector",
                              "contents",
                              "preview",
                              "inspector",
                              "playlist",
                              "talks",
                              "graph",
                              "words",
                              "call",
                              "line",
                              "things",
                              "room",
                              "room_inspector",
                              "systems",
                              "chart",
                              "goods",
                              "star_map",
                              "system_bodies",
                              "system_changes",
                              "system_mentions",
                              "system_inspector",
                              "ships",
                              "ship_model",
                              "ship_compare",
                              "fleets",
                              "ship_changes",
                              "try_fight",
                              "ship_inspector",
                              "parts",
                              "part_does",
                              "part_sockets",
                              "part_changes",
                              "part_mentions",
                              "part_inspector",
                              "all_words",
                              "word_files",
                              "word_changes",
                              "word_inspector",
                              "sounds",
                              "sound_heard",
                              "sound_files",
                              "sound_changes",
                              "sound_inspector",
                              "items",
                              "item",
                              "item_changes",
                              "item_mentions",
                              "item_inspector",
                              "ship_phases",
                              "fight_feel",
                              "kept_sets"})
        EXPECT_TRUE(studio::has_words(std::string("panel.") + panel)) << panel;
    for (const char* strength :
         {"sun", "shade", "flight_shade", "lamps", "shine", "particles", "shadow_edge"})
        EXPECT_TRUE(studio::has_words(std::string("lights.") + strength)) << strength;
    for (const char* kind : {"clip.particles", "clip.animate", "clip.hold"})
        EXPECT_TRUE(studio::has_words(kind)) << kind;
    namespace supply = starspeed::games::supply;
    for (std::size_t k = 0; k < supply::flight_cue_names.size(); ++k) {
        const std::string cue(supply::flight_cue_names[k]);
        EXPECT_TRUE(studio::has_words("moves.on." + cue)) << cue;
        if (supply::lasts(static_cast<supply::flight_cue>(k))) {
            EXPECT_TRUE(studio::has_words("moves.while." + cue)) << cue;
        }
    }
    for (const char* choice : {"when.always", "when.while", "when.on", "does.spin", "does.go",
                               "ease.linear", "ease.in", "ease.out", "ease.in_out"})
        EXPECT_TRUE(studio::has_words(std::string("moves.") + choice)) << choice;
    for (const char* fact : {"surveyed", "visited", "taken"})
        EXPECT_TRUE(studio::has_words(std::string("systems.begins.") + fact)) << fact;
    for (const char* column :
         {"ship", "whose", "takes", "radius", "mass", "speed", "seconds", "turns", "weapons"})
        EXPECT_TRUE(studio::has_words(std::string("ships.column.") + column)) << column;
    for (const char* group : {"weapon", "flight", "turning", "weight", "looks", "launch"})
        EXPECT_TRUE(studio::has_words(std::string("ships.group.") + group)) << group;
    for (const char* pack : {"games/long_ebb", "packs/examples/small-flight"}) {
        auto on = on_pack(fresh("studio_words_ship"), pack, STARSPEED_LAUNCHER);
        const auto ship = studio::run_command(on, "ship.show", json::object());
        ASSERT_TRUE(ship) << ship.error().message;
        for (const auto& [group, values] : (*ship)["values"].items()) {
            auto key = "ships.group." + group;
            std::ranges::replace(key, ' ', '_');
            EXPECT_TRUE(studio::has_words(key)) << key;
        }
    }
    for (const char* sum : {"power", "shield_front", "shield_back", "radar_percent",
                            "drive_parts_working", "fuel_for_a_whole_leg"})
        EXPECT_TRUE(studio::has_words(std::string("ships.comes_to.") + sum)) << sum;
    // (Jobs that no pack here has a part for.)
    for (const char* job : {"could_fire_the_turret", "could_fly_the_craft"})
        EXPECT_TRUE(studio::has_words(std::string("parts.job.") + job)) << job;
    for (const char* unit :
         {"units", "speed", "speed_a_frame", "fine", "frames", "four_frames", "ticks", "percent",
          "thousandths", "mass_thousandths", "angle", "angle_a_frame", "turn_rate", "points"})
        EXPECT_TRUE(studio::has_words(std::string("ships.unit.") + unit)) << unit;
    // (Those of the parts are put together from what part.show answers.)
    for (const char* pack : {"games/long_ebb", "packs/examples/small-flight"}) {
        auto on = on_pack(fresh("studio_words_part"), pack, STARSPEED_LAUNCHER);
        const auto all = studio::run_command(on, "part.list", json::object());
        ASSERT_TRUE(all) << all.error().message;
        for (const auto& one : (*all)["parts"]) {
            const auto part = studio::run_command(on, "part.show", {{"part", one["part"]}});
            ASSERT_TRUE(part) << part.error().message;
            for (const auto& job : (*part)["jobs"])
                EXPECT_TRUE(studio::has_words("parts.job." + job.get<std::string>())) << job;
            for (const auto& row : (*part)["with_so_many_fitted"])
                for (const auto& [name, value] : row["gives"].items())
                    EXPECT_TRUE(studio::has_words("parts.result." + name)) << name;
            for (const auto& [group, values] : (*part)["values"].items()) {
                auto key = "ships.group." + group;
                std::ranges::replace(key, ' ', '_');
                EXPECT_TRUE(group == "stores" || studio::has_words(key)) << key;
            }
        }
    }
    for (const char* state : {"plays", "missing", "missing.optional", "broken", "unasked"})
        EXPECT_TRUE(studio::has_words(std::string("sounds.state.") + state)) << state;
    for (const char* value :
         {"recording", "mt32", "midi", "volume", "priority", "loop", "loop_start_ms"})
        for (const char* key : {"sounds.value.", "sounds.about."})
            EXPECT_TRUE(studio::has_words(std::string(key) + value)) << key << value;
    for (const char* kind : {"fitted", "carried", "tank"})
        for (const char* where : {"items.kind.", "items.kind_words.", "items.new_kind."})
            EXPECT_TRUE(studio::has_words(std::string(where) + kind)) << where << kind;
    for (const char* extra : {"gun_rate", "drive", "turn", "shield_front", "shield_back"})
        EXPECT_TRUE(studio::has_words(std::string("parts.extra.") + extra)) << extra;
    for (const char* unit : {"seconds", "metres", "metres_a_second", "metres_a_second_each_second",
                             "degrees", "degrees_a_second"})
        for (const char* few : {"", ".one"})
            EXPECT_TRUE(studio::has_words(std::string("ships.known.") + unit + few)) << unit;
}

TEST(StudioWords, AKeyALanguageHasNotIsShownInEnglish) {
    const auto dir = fresh("studio_words");
    const auto lang = dir / "studio-data/lang";
    fs::create_directories(lang / "commands");
    std::ofstream(lang / "xx.json") << R"({"menu.file": "Fichier", "check.one": "{0} chose"})";
    std::ofstream(lang / "commands/xx.json") << R"({"studio.command_failed": "{1}: {0}"})";
    EXPECT_TRUE(studio::load_language(dir, "xx").empty());
    EXPECT_EQ(studio::tr("menu.file"), "Fichier");
    EXPECT_EQ(studio::tr("menu.edit"), "Edit");
    EXPECT_EQ(studio::tr("check.one", {"1"}), "1 chose");
    EXPECT_EQ(studio::tr("studio.command_failed", {"save", "no"}), "no: save");
    EXPECT_EQ(studio::tr("no.such_key"), "no.such_key");
    // (A file that cannot be used is left out, and the others are not.)
    std::ofstream(lang / "xx.json") << "[1]";
    EXPECT_EQ(studio::load_language(dir, "xx").size(), 1u);
    EXPECT_EQ(studio::tr("menu.file"), "File");
    EXPECT_EQ(studio::tr("studio.command_failed", {"save", "no"}), "no: save");
    EXPECT_EQ(studio::load_language(dir, "../x").size(), 1u);
    EXPECT_TRUE(studio::load_language(dir, "en").empty());
    EXPECT_EQ(studio::tr("menu.file"), "File");
}

TEST(StudioStage, GoingBackGivesTheSamePicture) {
    auto on = opened(fresh("studio_stage_back"));
    auto first = staged(on.pack), second = staged(on.pack);
    ASSERT_TRUE(first && second);
    const auto early = pixels_at(*first, 40);
    const auto late = pixels_at(*first, 200);
    EXPECT_NE(early, late);
    EXPECT_EQ(pixels_at(*first, 40), early); // the scene started again on the same session
    EXPECT_EQ(pixels_at(*second, 200), late);
}

TEST(StudioStage, GoingBackOnTheGpuGivesTheSamePicture) {
    choose_drivers();
    auto gpu = starspeed::platform::open_gpu();
    if (!gpu) {
        const char* const required = std::getenv("STARSPEED_REQUIRE_GPU");
        if (required && std::string(required) == "1")
            FAIL() << "STARSPEED_REQUIRE_GPU=1 and no GPU: " << gpu.error().message;
        GTEST_SKIP() << "no GPU (" << gpu.error().message << ")";
    }
    auto on = opened(fresh("studio_stage_gpu"));
    auto kept = studio::stage::open(on.pack, *gpu);
    ASSERT_TRUE(kept) << kept.error().message;
    ASSERT_TRUE((*kept)->play("ashgate_hail", R"({"system": 2})"));
    const auto early = pixels_at(**kept, 40);
    const auto late = pixels_at(**kept, 200);
    EXPECT_EQ(pixels_at(**kept, 40), early);
    // (And the scene put on again, which keeps the session and what it has made ready.)
    ASSERT_TRUE((*kept)->play("ashgate_hail", R"({"system": 2})"));
    EXPECT_EQ(pixels_at(**kept, 200), late);
}

TEST(StudioStage, ThePictureIsTheOneTheGameDraws) {
    const auto work = fresh("studio_stage_game");
    auto on = opened(work);
    auto stage = staged(on.pack);
    ASSERT_TRUE(stage);
    const auto file = work / "game.png";
    const auto drawn = studio::render(
        on.pack, on.game, {false, "ashgate_hail", R"({"system": 2})", {}}, {{120, file}});
    ASSERT_TRUE(drawn) << drawn.error().message;
    std::ifstream in(file, std::ios::binary);
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(in),
                                          std::istreambuf_iterator<char>()};
    const auto read = starspeed::formats::decode_png(bytes);
    ASSERT_TRUE(read) << read.error().message;
    EXPECT_EQ(pixels_at(*stage, 120), read->pixels);
}

/// Ten beats of a tug flying by, with a tune and a sound, on a copy of a pack that has both.
studio::studio_session flying(const fs::path& work) {
    const fs::path pack = work / "pack";
    fs::copy(source / "games/long_ebb", pack, fs::copy_options::recursive);
    auto made = studio::project::open(pack, work / "state");
    EXPECT_TRUE(made) << made.error().message;
    studio::studio_session on{std::move(*made), STARSPEED_LAUNCHER, "test"};
    const auto run = [&](const std::string& command, const json& args) {
        const auto done = studio::run_command(on, command, args);
        EXPECT_TRUE(done) << command << ": " << done.error().message;
    };
    run("timeline.new", {{"scene", "fly_by"}, {"beats", 10}});
    run("scene.set_body", {{"scene", "fly_by"},
                           {"id", "tug"},
                           {"values", {{"model", "ships:tug"}, {"at", {0, -4800, 0}}}}});
    for (const json& clip : {json{{"at", 0},
                                  {"beats", 8},
                                  {"kind", "move"},
                                  {"body", "tug"},
                                  {"movement", "starspeed.fly_to"},
                                  {"params", {{"to", {600, -1000, 100}}, {"speed", 600}}}},
                             json{{"at", 2},
                                  {"beats", 4},
                                  {"kind", "sound"},
                                  {"cue", "effect.cockpit.ship_hum"},
                                  {"fade_in", 1},
                                  {"fade_out", 1}}})
        run("clip.add", {{"scene", "fly_by"}, {"clip", clip}});
    run("save", json::object());
    return on;
}

TEST(StudioStage, ATimelineIsDrawnAsTheGameDrawsItAndIsHeard) {
    const auto work = fresh("studio_stage_timeline");
    auto on = flying(work);
    auto made = studio::stage::open(on.pack, nullptr);
    ASSERT_TRUE(made) << made.error().message;
    auto& stage = **made;
    ASSERT_TRUE(stage.play("fly_by", ""));

    std::vector<std::pair<std::int64_t, fs::path>> drawn_at;
    for (const std::int64_t tick : {0, 1, 137, 280, 349})
        drawn_at.emplace_back(tick, work / ("game_" + std::to_string(tick) + ".png"));
    const auto drawn = studio::render(on.pack, on.game, {false, "fly_by", "", {}}, drawn_at);
    ASSERT_TRUE(drawn) << drawn.error().message;
    for (const auto& [tick, file] : drawn_at) {
        const std::string bytes = bytes_of(file);
        const auto read =
            starspeed::formats::decode_png(std::vector<std::uint8_t>(bytes.begin(), bytes.end()));
        ASSERT_TRUE(read) << read.error().message;
        EXPECT_EQ(pixels_at(stage, tick), read->pixels) << "tick " << tick;
    }

    // The sound begins at beat 2 (tick 70) and has ended by beat 6 (tick 210).
    ASSERT_TRUE(stage.play("fly_by", ""));
    std::vector<int> loudest; // of each tick
    stage.listen([&](std::span<const std::int16_t> samples) {
        int peak = 0;
        for (const std::int16_t sample : samples)
            peak = std::max(peak, std::abs(int{sample}));
        loudest.push_back(peak);
    });
    ASSERT_TRUE(stage.seek(280));
    ASSERT_GE(loudest.size(), 280u);
    EXPECT_EQ(*std::max_element(loudest.begin(), loudest.begin() + 69), 0);
    EXPECT_GT(*std::max_element(loudest.begin() + 100, loudest.begin() + 180), 0);
    EXPECT_EQ(*std::max_element(loudest.begin() + 215, loudest.end()), 0);

    // A tune on the timeline is heard too.
    ASSERT_TRUE(studio::run_command(
        on, "clip.add",
        {{"scene", "fly_by"}, {"clip", {{"at", 0}, {"kind", "music"}, {"cue", "music.title"}}}}));
    ASSERT_TRUE(studio::run_command(on, "save", json::object()));
    auto with_music = studio::stage::open(on.pack, nullptr);
    ASSERT_TRUE(with_music) << with_music.error().message;
    ASSERT_TRUE((*with_music)->play("fly_by", ""));
    int tune = 0;
    (*with_music)->listen([&](std::span<const std::int16_t> samples) {
        for (const std::int16_t sample : samples)
            tune = std::max(tune, std::abs(int{sample}));
    });
    ASSERT_TRUE((*with_music)->seek(60));
    EXPECT_GT(tune, 0);
}

TEST(StudioStage, AClipNotYetSavedIsPlayed) {
    auto on = opened(fresh("studio_stage_held_clip"));
    const auto run = [&](const std::string& command, const json& args) {
        const auto done = studio::run_command(on, command, args);
        EXPECT_TRUE(done) << command << ": " << done.error().message;
    };
    const auto drawn = [&] {
        auto stage = studio::stage::open(on.pack, nullptr);
        EXPECT_TRUE(stage) << stage.error().message;
        const auto played = (*stage)->play("fly_by", R"({"system": 0})");
        EXPECT_TRUE(played) << played.error().message;
        return pixels_at(**stage, 20);
    };
    // A scene that is not saved yet is played, and so is a change of one that is.
    run("timeline.new", {{"scene", "fly_by"}, {"from", "ashgate_hail"}});
    ASSERT_TRUE(on.pack.unsaved());
    const auto behind = drawn();
    run("save", json::object());
    EXPECT_EQ(drawn(), behind);
    run("clip.set", {{"scene", "fly_by"}, {"id", 1}, {"values", {{"camera", "both"}}}});
    ASSERT_TRUE(on.pack.unsaved());
    const auto both = drawn();
    EXPECT_NE(both, behind);
    run("save", json::object());
    EXPECT_EQ(drawn(), both);
}

#ifndef _WIN32
TEST(StudioStage, ScriptsThatAreLinksInsideThePackAreRun) {
    auto on = opened(fresh("studio_stage_linked"));
    const auto scripts = on.pack.dir() / "scripts";
    fs::create_directories(on.pack.dir() / "shared");
    fs::rename(scripts / "raiders.lua", on.pack.dir() / "shared/raiders.lua");
    fs::create_symlink("../shared/raiders.lua", scripts / "raiders.lua");
    fs::rename(scripts / "ashgate.lua", on.pack.dir() / "shared/ashgate.lua");
    fs::create_symlink("../shared/ashgate.lua", scripts / "ashgate.lua");
    fs::create_symlink("..", scripts / "round"); // (a way round and round)
    const auto plays = [&](const char* scene) {
        auto stage = studio::stage::open(on.pack, nullptr);
        ASSERT_TRUE(stage) << stage.error().message;
        const auto played = (*stage)->play(scene, R"({"system": 0})");
        EXPECT_TRUE(played) << played.error().message;
    };
    plays("ashgate_hail");
    const auto made =
        studio::run_command(on, "timeline.new", {{"scene", "fly_by"}, {"from", "ashgate_hail"}});
    ASSERT_TRUE(made) << made.error().message;
    ASSERT_TRUE(on.pack.unsaved());
    plays("ashgate_hail");
    plays("fly_by");
}
#endif

TEST(StudioPanels, AClipIsShownChosenAndDeletedByItsKey) {
    auto on = flying(fresh("studio_panels_clip"));
    panels_alone window(on);
    window.panels->open_scene("fly_by");
    window.frame();
    ASSERT_FALSE(window.panels->timeline_model().is_null());
    window.panels->select_member("clip:2");
    window.frame();
    window.frame();
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Delete, true);
    window.frame();
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Delete, false);
    window.frame();
    EXPECT_EQ(window.panels->timeline_model()["clips"].size(), 2u);
    EXPECT_TRUE(on.pack.unsaved());
}

TEST(StudioPanels, TheDeleteKeyInATalkLeavesTheScenesClipAlone) {
    auto on = flying(fresh("studio_panels_talk_delete"));
    panels_alone window(on);
    window.panels->open_scene("fly_by");
    window.frame();
    ASSERT_FALSE(window.panels->timeline_model().is_null());
    const auto clips = window.panels->timeline_model()["clips"].size();
    window.panels->select_member("clip:2");
    window.panels->show_talk();
    window.frame();
    window.frame();
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Delete, true);
    window.frame();
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Delete, false);
    window.frame();
    EXPECT_EQ(window.panels->timeline_model()["clips"].size(), clips);
    EXPECT_FALSE(on.pack.unsaved());
}

TEST(StudioPanels, TheThreeWorkspacesShareOneWindow) {
    auto on = flying(fresh("studio_panels_three"));
    panels_alone window(on);
    window.panels->open_scene("fly_by");
    const auto clips = window.panels->timeline_model()["clips"].size();
    window.panels->select_member("clip:2");
    const auto shown = [](const char* name) {
        const ImGuiWindow* const found = ImGui::FindWindowByName(name);
        return found && found->Active && found->DockNode;
    };
    const auto settle = [&] {
        for (int i = 0; i < 3; ++i)
            window.frame();
    };
    settle();
    const std::string preview = studio::panel("preview"), graph = studio::panel("graph");
    const std::string room = studio::panel("room");
    EXPECT_TRUE(shown(preview.c_str()));
    window.panels->open_room("bridge");
    settle();
    EXPECT_TRUE(shown(room.c_str()));
    EXPECT_FALSE(shown(preview.c_str()));
    EXPECT_FALSE(shown(graph.c_str()));
    // (A room has no clip to take out.)
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Delete, true);
    window.frame();
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Delete, false);
    window.frame();
    EXPECT_FALSE(on.pack.unsaved());
    // A change to the room is held, and taken back from the room.
    ASSERT_TRUE(window.panels->run(
        "room.set_thing",
        {{"room", "bridge"},
         {"id", "brass_lamp"},
         {"values", {{"name", "A brass lamp"}, {"area", {{"box", {1, 1, 9, 9}}}}}}}))
        << window.panels->hint();
    window.panels->room_changed();
    EXPECT_TRUE(on.pack.unsaved());
    window.panels->show_talk();
    settle();
    EXPECT_TRUE(shown(graph.c_str()));
    EXPECT_FALSE(shown(room.c_str()));
    window.panels->undo();
    EXPECT_FALSE(on.pack.unsaved());
    window.panels->open_room("bridge");
    settle();
    EXPECT_TRUE(shown(room.c_str()));
    EXPECT_FALSE(shown(graph.c_str()));
    EXPECT_EQ(window.panels->timeline_model()["clips"].size(), clips);
}

TEST(StudioPanels, EveryKindOfClipIsShownInTheInspectorAndChangesNothingByItself) {
    auto on = flying(fresh("studio_panels_kinds"));
    for (const json& clip :
         {json{{"at", 0}, {"kind", "words"}, {"text", "Cast off."}},
          json{{"at", 1}, {"kind", "choice"}, {"answers", {"Yes", "No"}}, {"default", 1}},
          json{{"at", 2}, {"beats", 1}, {"kind", "fade"}, {"fade", "in"}},
          json{{"at", 3}, {"kind", "values"}, {"body", "tug"}, {"values", {{"lights", 1}}}},
          json{{"at", 4}, {"kind", "glow"}, {"body", "tug"}, {"level", 50}},
          json{{"at", 5}, {"kind", "drive"}, {"level", 50}},
          json{{"at", 6}, {"kind", "blow"}, {"body", "tug"}},
          json{{"at", 7}, {"kind", "blast"}, {"body", "tug"}},
          json{{"at", 8}, {"beats", 1}, {"kind", "shake"}, {"amount", 10}}}) {
        const auto done =
            studio::run_command(on, "clip.add", {{"scene", "fly_by"}, {"clip", clip}});
        ASSERT_TRUE(done) << done.error().message;
    }
    ASSERT_TRUE(studio::run_command(on, "save", json::object()));
    panels_alone window(on);
    window.panels->open_scene("fly_by");
    window.frame();
    for (int id = 1; id <= 12; ++id) {
        window.panels->select_member("clip:" + std::to_string(id));
        window.frame();
        window.frame();
    }
    EXPECT_FALSE(on.pack.unsaved());
}

namespace {

/// A copy of the example pack that asks for lighting.
studio::studio_session lit(const fs::path& work) {
    fs::copy(source / "packs/examples/small-flight", work / "pack", fs::copy_options::recursive);
    auto made = studio::project::open(work / "pack", work / "state");
    EXPECT_TRUE(made) << made.error().message;
    return {std::move(*made), STARSPEED_LAUNCHER, "test"};
}

/// The file of the models' looks as it is now, changes held included.
nlohmann::json looks_now(studio::studio_session& on) {
    return nlohmann::json::parse(on.pack.read("content/model_looks.json").value().value());
}

} // namespace

TEST(StudioLights, ALightIsPutOnTheHullMovedAndTurnedByThePointer) {
    auto on = lit(fresh("studio_lights_pointer"));
    panels_alone window(on, 1280, 1000);
    window.panels->open_scene("ashgate_hail");
    window.panels->seek(20);
    window.panels->look_around(true);
    window.panels->select_member("body:courier");
    for (int i = 0; i < 3; ++i)
        window.frame();
    const auto deck = window.panels->preview_handle("light:deck");
    ASSERT_TRUE(deck) << window.panels->hint();
    EXPECT_FALSE(window.panels->preview_handle("way:deck")) << "only the light chosen is turned";

    // A click beside the hull puts none there.
    window.panels->choose_light("deck");
    window.frame();
    window.frame();
    const auto down = window.panels->preview_handle("way:deck");
    ASSERT_TRUE(down);
    window.panels->add_light();
    window.frame();
    window.click(deck->x - 150, deck->y);
    EXPECT_EQ(looks_now(on)["lamps"]["courier"]["lights"].size(), 1u);
    // Put on the hull, facing away from it. (The deck lamp points down at the hull.)
    ImVec2 place = *deck;
    for (float far = 1; looks_now(on)["lamps"]["courier"]["lights"].size() == 1 && far < 3;
         far += .2f) {
        place = ImVec2(deck->x + (down->x - deck->x) * far, deck->y + (down->y - deck->y) * far);
        window.click(place.x, place.y);
    }
    window.rest();
    auto lights = looks_now(on)["lamps"]["courier"]["lights"];
    ASSERT_EQ(lights.size(), 2u) << window.panels->hint();
    const auto id = lights[1]["id"].get<std::string>();
    EXPECT_EQ(window.panels->light_chosen(), id);
    double length = 0;
    for (const auto& part : lights[1]["facing"])
        length += part.get<double>() * part.get<double>();
    EXPECT_NEAR(length, 1, .03);
    // Its circle is where it was clicked, but for the little it stands off the hull.
    const auto put = window.panels->preview_handle("light:" + id);
    ASSERT_TRUE(put);
    EXPECT_LT(std::hypot(put->x - place.x, put->y - place.y), 20);

    // Moved along the hull: the place alone changes.
    window.drag(*put, ImVec2(put->x - 25, put->y + 12));
    const auto moved = looks_now(on)["lamps"]["courier"]["lights"][1];
    EXPECT_NE(moved["at"], lights[1]["at"]);
    EXPECT_EQ(moved["facing"], lights[1]["facing"]);
    EXPECT_EQ(looks_now(on)["lamps"]["courier"]["lights"][0], lights[0]);

    // Turned by the end of its line, and one undo turns it back.
    const auto tip = window.panels->preview_handle("way:" + id);
    ASSERT_TRUE(tip);
    window.drag(*tip, ImVec2(tip->x + 40, tip->y - 30));
    const auto turned = looks_now(on)["lamps"]["courier"]["lights"][1];
    EXPECT_NE(turned["facing"], moved["facing"]);
    EXPECT_EQ(turned["at"], moved["at"]);
    window.panels->undo();
    window.frame();
    EXPECT_EQ(looks_now(on)["lamps"]["courier"]["lights"][1], moved);
}

TEST(StudioLights, LookingAtThemChangesNothingAndClipsAreShown) {
    auto on = lit(fresh("studio_lights_clips"));
    ASSERT_TRUE(studio::run_command(on, "timeline.new",
                                    {{"scene", "lamps"}, {"from", "ashgate_hail"}, {"beats", 8}}));
    for (const nlohmann::ordered_json& clip :
         {nlohmann::ordered_json{
              {"at", 0}, {"kind", "light"}, {"body", "courier"}, {"light", "deck"}, {"level", 40}},
          nlohmann::ordered_json{{"at", 2},
                                 {"beats", 2},
                                 {"kind", "light"},
                                 {"body", "courier"},
                                 {"light", "deck"},
                                 {"level", 0},
                                 {"fade_out", 1}}}) {
        const auto done = studio::run_command(on, "clip.add", {{"scene", "lamps"}, {"clip", clip}});
        ASSERT_TRUE(done) << done.error().message;
    }
    ASSERT_TRUE(studio::run_command(on, "save", nlohmann::ordered_json::object()));
    {
        // (Opened at a light's clip, before anything else of the lighting is looked at.)
        panels_alone first(on);
        first.panels->open_scene("lamps");
        first.panels->select_member("clip:2");
        first.frame();
        first.frame();
    }
    panels_alone window(on);
    window.panels->open_scene("lamps");
    for (const char* what :
         {"clip:1", "clip:2", "clip:3", "body:courier", "body:buoy", "camera:both"}) {
        window.panels->select_member(what);
        window.frame();
        window.frame();
    }
    window.panels->select_member("body:courier");
    window.frame();
    window.panels->choose_light("deck");
    window.frame();
    window.frame();
    EXPECT_FALSE(on.pack.unsaved()) << window.panels->hint();
    // (With no graphics card given, the preview is what a machine without one draws.)
    EXPECT_EQ(window.panels->lights_drawn(), "no-card");
}

TEST(StudioLights, AStrengthTheGameWouldRefuseIsToldAndTheChangesHeldAreKept) {
    auto on = lit(fresh("studio_lights_wrong"));
    panels_alone window(on);
    window.panels->open_scene("ashgate_hail");
    window.frame();
    const auto file = on.pack.dir() / "content/lighting.json";
    const auto shade = [&](int strength) {
        const auto done = studio::run_command(
            on, "lighting.set", {{"scene", "ashgate_hail"}, {"values", {{"shade", strength}}}});
        ASSERT_TRUE(done) << done.error().message;
    };
    shade(50);
    shade(60);
    std::ofstream(file) << R"({"shade": "80"})";
    window.panels->undo(); // (which has the lighting read again)
    for (int i = 0; i < 3; ++i)
        window.frame();
    EXPECT_NE(window.panels->lighting_trouble().find("'shade': The value \"80\""),
              std::string::npos)
        << window.panels->lighting_trouble();
    EXPECT_TRUE(on.pack.unsaved());
    std::ofstream(file) << "{}";
    window.panels->reload();
    window.frame();
    EXPECT_EQ(window.panels->lighting_trouble(), "");
}

TEST(StudioLights, LookingAroundABodyIsFittedToItsModel) {
    auto on = lit(fresh("studio_lights_fitted"));
    const auto lamp = studio::run_command(
        on, "light.add",
        {{"model", "bodies:depot"}, {"light", {{"at", {0, 90, 40}}, {"id", "deck"}}}});
    ASSERT_TRUE(lamp) << lamp.error().message;
    // Where the light is in the view around the body, given the models one after another.
    const auto deck = [&](const std::vector<std::string>& models) {
        panels_alone window(on, 1280, 1000);
        window.panels->look_around(true);
        window.panels->open_scene("ashgate_hail");
        for (const auto& model : models) {
            const auto done = studio::run_command(
                on, "scene.set_body",
                {{"scene", "ashgate_hail"}, {"id", "courier"}, {"values", {{"model", model}}}});
            EXPECT_TRUE(done) << done.error().message;
            window.panels->reload();
            window.panels->seek(20);
            window.panels->select_member("body:courier");
            for (int i = 0; i < 4; ++i)
                window.frame();
        }
        return window.panels->preview_handle("light:deck");
    };
    const auto alone = deck({"bodies:depot"}), after = deck({"ships:courier", "bodies:depot"});
    ASSERT_TRUE(alone && after);
    EXPECT_NEAR(after->x, alone->x, .5f);
    EXPECT_NEAR(after->y, alone->y, .5f);
}

TEST(StudioLights, ALightHeldAndNotSavedIsInThePreview) {
    choose_drivers();
    auto gpu = starspeed::platform::open_gpu();
    if (!gpu)
        GTEST_SKIP() << gpu.error().message;
    auto on = lit(fresh("studio_lights_preview"));
    const auto drawn = [&](const std::string& way) {
        auto made = studio::stage::open(on.pack, *gpu, way);
        EXPECT_TRUE(made) << made.error().message;
        EXPECT_TRUE((*made)->play("ashgate_hail", R"({"system": 2})"));
        EXPECT_TRUE((*made)->seek(20));
        return (*made)->picture()->pixels;
    };
    const auto off = drawn("off"), high = drawn("high");
    EXPECT_NE(off, high) << "the lighting is drawn";
    ASSERT_TRUE(studio::run_command(
        on, "light.set",
        {{"model", "courier"}, {"id", "deck"}, {"values", {{"strength", 200}, {"halo", 40}}}}));
    EXPECT_TRUE(on.pack.unsaved());
    EXPECT_NE(drawn("high"), high);
    EXPECT_EQ(drawn("off"), off);
}

TEST(StudioTimeline, AClipsWaysArePlayedAsTheGameJudgesAndItsArgumentsAreKnown) {
    using ordered = nlohmann::ordered_json;
    const ordered is = {{"when", {{"arg", "replaced"}, {"is", true}}}};
    const ordered is_not = {{"when", {{"arg", "replaced"}, {"is_not", true}}}};
    EXPECT_TRUE(studio::played_with(ordered::object(), {}));
    EXPECT_TRUE(studio::played_with(is, {{"replaced", true}}));
    EXPECT_FALSE(studio::played_with(is, ordered::object()));
    EXPECT_FALSE(studio::played_with(is_not, {{"replaced", true}}));
    EXPECT_TRUE(studio::played_with(is_not, {}));

    const ordered timeline = {{"walk_args", {{{"outcome", "fair_wind"}}}},
                              {"clips", {is, {{"when", {{"arg", "outcome"}, {"is_not", "off"}}}}}},
                              {"patterns", ordered::object()}};
    const ordered set = {{"system", {{"at", "trigger"}}}};
    const ordered known = studio::scene_arguments(timeline, set, {{"system", 2}});
    EXPECT_EQ(
        known,
        (ordered{{"outcome", {"fair_wind", "off"}}, {"replaced", {true, false}}, {"system", {2}}}));
}

TEST(StudioPanels, AMovementIsCutShortByItsBoxAndOneUndoPutsItBack) {
    auto on = flying(fresh("studio_panels_cut_short"));
    panels_alone window(on);
    window.panels->open_scene("fly_by");
    window.frame();
    const auto movement = [&] {
        const auto& clips = window.panels->timeline_model()["clips"];
        for (const auto& clip : clips)
            if (clip["kind"] == "move")
                return clip;
        return clips[0];
    };
    const auto before = movement();
    ASSERT_EQ(before["kind"], "move");
    window.panels->select_member("clip:" + before["id"].dump());
    for (int i = 0; i < 4; ++i)
        window.frame();
    const ImGuiWindow* const inspector =
        ImGui::FindWindowByName(studio::panel("inspector").c_str());
    ASSERT_NE(inspector, nullptr);
    // (Down the left edge, where the boxes are, until a click changes the clip.)
    const float x = inspector->Pos.x + 18;
    for (float y = inspector->Pos.y + 40;
         y < inspector->Pos.y + inspector->Size.y && movement() == before; y += 6)
        window.click(x, y);
    const auto cut = movement();
    ASSERT_TRUE(cut.contains("over")) << cut.dump();
    EXPECT_EQ(cut["over"], before["beats"]);
    EXPECT_LT(cut["beats"].get<double>(), before["beats"].get<double>());
    window.panels->undo();
    window.frame();
    EXPECT_EQ(movement(), before);
}

TEST(StudioPanels, ACameraMovementsCircleIsDraggedAndChangesOneValue) {
    auto on = flying(fresh("studio_panels_camera_path"));
    const auto done = studio::run_command(on, "clip.add",
                                          {{"scene", "fly_by"},
                                           {"clip",
                                            {{"at", 0},
                                             {"beats", 4},
                                             {"kind", "camera_move"},
                                             {"movement", "starspeed.camera_push_in"},
                                             {"params", {{"target", "tug"}}}}}});
    ASSERT_TRUE(done) << done.error().message;
    ASSERT_TRUE(studio::run_command(on, "save", json::object()));
    // (Tall enough that the inspector shows its path under the clip's fields.)
    panels_alone window(on, 1280, 1000);
    window.panels->open_scene("fly_by");
    window.frame();
    window.panels->select_member("clip:" + std::to_string((*done)["id"].get<int>()));
    for (int i = 0; i < 4; ++i)
        window.frame();
    // (Looking at it changes nothing.)
    EXPECT_FALSE(on.pack.unsaved());
    const auto from = window.panels->path_handle("from", false);
    ASSERT_TRUE(from);
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(from->x, from->y);
    window.frame();
    io.AddMouseButtonEvent(0, true);
    window.frame();
    io.AddMousePosEvent(from->x - 30, from->y);
    window.frame();
    io.AddMouseButtonEvent(0, false);
    window.frame();
    window.frame();
    const json& clip = window.panels->timeline_model()["clips"].back();
    ASSERT_TRUE(clip["params"].contains("from")) << clip.dump();
    EXPECT_LT(clip["params"]["from"][0].get<int>(), 2400) << clip.dump();
    EXPECT_EQ(clip["params"]["from"][2], 1200) << clip.dump();
    EXPECT_FALSE(clip["params"].contains("to"));

    // The same over the preview, where the scene is seen from outside.
    for (int i = 0; i < 3; ++i)
        window.frame();
    const auto to = window.panels->preview_handle("to");
    ASSERT_TRUE(to) << window.panels->hint();
    const json height = window.panels->timeline_model()["clips"].back()["params"]["from"];
    io.AddMousePosEvent(to->x, to->y);
    window.frame();
    io.AddMouseButtonEvent(0, true);
    window.frame();
    io.AddMousePosEvent(to->x + 40, to->y);
    window.frame();
    window.frame();
    const auto held = window.panels->preview_handle("to");
    ASSERT_TRUE(held);
    EXPECT_NEAR(held->x, to->x + 40, 4);
    EXPECT_NEAR(held->y, to->y, 4);
    io.AddMouseButtonEvent(0, false);
    window.frame();
    window.frame();
    const json& after = window.panels->timeline_model()["clips"].back()["params"];
    ASSERT_TRUE(after.contains("to")) << after.dump();
    EXPECT_NE(after["to"], (json{700, -1400, 350}));
    EXPECT_EQ(after["to"][2], 350) << after.dump();
    EXPECT_EQ(after["from"], height);
}

TEST(StudioPanels, ThePathOverThePreviewIsLookedAboutWithTheSameButtons) {
    auto on = flying(fresh("studio_panels_path_about"));
    panels_alone window(on);
    window.panels->open_scene("fly_by");
    const auto shown = studio::run_command(on, "timeline.show", {{"scene", "fly_by"}});
    ASSERT_TRUE(shown) << shown.error().message;
    for (const auto& clip : (*shown)["timeline"]["clips"])
        if (clip["kind"] == "move") {
            window.panels->select_member("clip:" + clip["id"].dump());
            for (int i = 0; i < 4; ++i)
                window.frame();
            if (window.panels->preview_handle("to"))
                break;
        }
    const auto at = [&] {
        window.frame();
        window.frame();
        return window.panels->preview_handle("to").value_or(ImVec2(-1, -1));
    };
    const ImVec2 was = at();
    ASSERT_GT(was.x, 0) << "no movement has a place to drag";
    const json before = window.panels->timeline_model();
    // The right button slides it as far as the pointer goes, the middle one turns it.
    window.drag(ImVec2(was.x - 30, was.y + 40), ImVec2(was.x + 10, was.y + 50), 1);
    const ImVec2 slid = at();
    EXPECT_NEAR(slid.x - was.x, 40, 16);
    EXPECT_NEAR(slid.y - was.y, 10, 6);
    window.drag(ImVec2(slid.x - 30, slid.y + 40), ImVec2(slid.x + 30, slid.y + 40), 2);
    const ImVec2 turned = at();
    EXPECT_GT(std::hypot(turned.x - slid.x, turned.y - slid.y), 3);
    // F looks at all there is.
    ImGui::GetIO().AddMousePosEvent(turned.x + 5, turned.y + 40);
    window.frame();
    ImGui::GetIO().AddKeyEvent(ImGuiKey_F, true);
    window.frame();
    ImGui::GetIO().AddKeyEvent(ImGuiKey_F, false);
    EXPECT_GT(std::hypot(at().x - turned.x, at().y - turned.y), 1);
    EXPECT_EQ(window.panels->timeline_model(), before);
}

TEST(StudioPanels, AShipsMovementIsDrawnAndItsPlacesAreDragged) {
    auto on = flying(fresh("studio_panels_ship_path"));
    // (Tall enough that the inspector shows its path under the clip's fields.)
    panels_alone window(on, 1280, 1000);
    window.panels->open_scene("fly_by");
    window.frame();
    // (The tug flies to a point: clip 2.)
    window.panels->select_member("clip:2");
    for (int i = 0; i < 4; ++i)
        window.frame();
    EXPECT_FALSE(on.pack.unsaved());
    const auto moved = [&] {
        for (const auto& clip : window.panels->timeline_model()["clips"])
            if (clip.value("id", 0) == 2)
                return clip["params"]["to"];
        return json();
    };
    const auto to = window.panels->path_handle("to", false);
    ASSERT_TRUE(to) << window.panels->hint();
    window.drag(*to, {to->x - 30, to->y});
    const json after = moved();
    EXPECT_LT(after[0].get<int>(), 600) << after.dump();
    EXPECT_EQ(after[1], -1000) << after.dump();
    EXPECT_EQ(after[2], 100) << after.dump();
    for (int i = 0; i < 3; ++i)
        window.frame();
    // (Over the preview too.)
    const auto over = window.panels->preview_handle("to");
    ASSERT_TRUE(over) << window.panels->hint();
    window.drag(*over, {over->x + 40, over->y});
    EXPECT_NE(moved(), after);
    // Where it sets out from is the set file's.
    for (int i = 0; i < 3; ++i)
        window.frame();
    const auto start = window.panels->path_handle("start", false);
    ASSERT_TRUE(start);
    const auto placed = [&] {
        const auto set = studio::run_command(on, "scene.show", {{"scene", "fly_by"}});
        EXPECT_TRUE(set);
        return set ? (*set)["set"]["bodies"][0]["at"] : json();
    };
    const json before = placed(), flown = moved();
    window.drag(*start, {start->x + 25, start->y});
    EXPECT_NE(placed(), before);
    EXPECT_EQ(moved(), flown);
    window.panels->undo();
    EXPECT_EQ(placed(), before);
}

/// A scene of the small example pack, where a courier flies from `at` to `to` (its clip 2; clip 1
/// is the cut the scene starts with) while a second one, set down before it, goes to the right.
studio::studio_session crossing(const fs::path& work, const json& at, const json& to) {
    auto on = opened(work);
    const auto run = [&](const std::string& command, const json& args) {
        const auto done = studio::run_command(on, command, args);
        EXPECT_TRUE(done) << command << ": " << done.error().message;
    };
    run("timeline.new", {{"scene", "fly_by"}, {"beats", 10}});
    for (const auto& [id, place] : {std::pair{"mark", json{0, 0, 0}}, std::pair{"tug", at}})
        run("scene.set_body", {{"scene", "fly_by"},
                               {"id", id},
                               {"values", {{"model", "ships:courier"}, {"at", place}}}});
    for (const auto& [id, place] : {std::pair{"tug", to}, std::pair{"mark", json{3000, 0, 0}}})
        run("clip.add", {{"scene", "fly_by"},
                         {"clip",
                          {{"at", 0},
                           {"beats", 8},
                           {"kind", "move"},
                           {"body", id},
                           {"movement", "starspeed.move_to"},
                           {"params", {{"to", place}}}}}});
    run("save", json::object());
    return on;
}

// A place found from a body that itself moves is that body's as the place is taken: the set file's
// as the scene begins, the movement's as its clip starts.
TEST(StudioPanels, AShipsPlacesAreFoundFromWhereTheOtherBodyIsAsTheyAreTaken) {
    auto on = crossing(fresh("studio_panels_ship_beside"), {{"of", "mark"}, {"at", {0, -4800, 0}}},
                       {{"of", "mark"}, {"at", {0, -500, 0}}});
    // (Tall enough that the inspector shows its path under the clip's fields.)
    panels_alone window(on, 1280, 1000);
    window.panels->open_scene("fly_by");
    window.frame();
    window.panels->select_member("clip:2");
    for (int i = 0; i < 4; ++i)
        window.frame();
    const auto start = window.panels->path_handle("start", false);
    const auto to = window.panels->path_handle("to", false);
    ASSERT_TRUE(start && to) << window.panels->hint();
    EXPECT_NEAR(start->x, to->x, 1);
    window.drag(*start, {start->x, start->y + 20});
    const auto set = studio::run_command(on, "scene.show", {{"scene", "fly_by"}});
    ASSERT_TRUE(set);
    for (const auto& body : (*set)["set"]["bodies"])
        if (body["id"] == "tug") {
            EXPECT_EQ(body["at"]["of"], "mark") << body.dump();
            EXPECT_NEAR(body["at"]["at"][0].get<int>(), 0, 60) << body.dump();
            EXPECT_LT(body["at"]["at"][1].get<int>(), -4800) << body.dump();
        }
}

// A pack may name a movement's place as the program's own movements name other things.
TEST(StudioPanels, APacksPlaceNamedAtIsDraggedAsAPlace) {
    const auto work = fresh("studio_panels_ship_names");
    auto on = crossing(work, {0, -4800, 0}, {600, -1000, 100});
    fs::create_directories(work / "pack/scripts/movements");
    std::ofstream(work / "pack/scripts/movements/hop.lua", std::ios::binary)
        << "require(\"starspeed.movements\")\n"
           "starspeed.register_movement{ name = \"my_pack.hop\", version = 1, title = \"Hop\",\n"
           "  params = { { name = \"at\", type = \"place\" }, { name = \"end\", type = \"place\" } "
           "},\n"
           "  run = function(s, body, p, ticks) body:move{ to = p.at, ticks = ticks } end }\n";
    const auto set =
        studio::run_command(on, "clip.set",
                            {{"scene", "fly_by"},
                             {"id", 2},
                             {"values",
                              {{"movement", "my_pack.hop"},
                               {"version", 1},
                               {"params", {{"at", {600, -1000, 100}}, {"end", {900, 0, 100}}}}}}});
    ASSERT_TRUE(set) << set.error().message;
    ASSERT_TRUE(studio::run_command(on, "save", json::object()));
    panels_alone window(on);
    window.panels->open_scene("fly_by");
    window.frame();
    window.panels->select_member("clip:2");
    for (const char* const name : {"at", "end"}) {
        for (int i = 0; i < 4; ++i)
            window.frame();
        const auto params = [&] {
            for (const auto& clip : window.panels->timeline_model()["clips"])
                if (clip.value("id", 0) == 2)
                    return clip["params"];
            return json();
        };
        const json before = params();
        const auto handle = window.panels->path_handle(name, false);
        ASSERT_TRUE(handle) << window.panels->hint();
        window.drag(*handle, {handle->x - 30, handle->y});
        json after = params();
        EXPECT_LT(after[name][0].get<int>(), before[name][0].get<int>()) << after.dump();
        after[name] = before[name];
        EXPECT_EQ(after, before);
    }
}

TEST(StudioPanels, ACircleRaisedWithShiftKeepsWhatItWasMovedByBefore) {
    auto on = crossing(fresh("studio_panels_ship_shift"), {0, -4800, 0}, {600, -1000, 100});
    panels_alone window(on);
    window.panels->open_scene("fly_by");
    window.frame();
    window.panels->select_member("clip:2");
    for (int i = 0; i < 4; ++i)
        window.frame();
    window.rest();
    const auto over = window.panels->preview_handle("to");
    ASSERT_TRUE(over) << window.panels->hint();
    ImGuiIO& io = ImGui::GetIO();
    const auto go = [&](float x, float y) {
        io.AddMousePosEvent(x, y);
        for (int i = 0; i < 4; ++i)
            window.frame();
    };
    go(over->x, over->y);
    io.AddMouseButtonEvent(0, true);
    go(over->x + 60, over->y);
    io.AddKeyEvent(ImGuiMod_Shift, true);
    go(over->x + 60, over->y - 40);
    io.AddMouseButtonEvent(0, false);
    window.frame();
    io.AddKeyEvent(ImGuiMod_Shift, false);
    window.frame();
    for (const auto& clip : window.panels->timeline_model()["clips"])
        if (clip.value("id", 0) == 2) {
            const json to = clip["params"]["to"];
            EXPECT_GT(std::abs(to[0].get<int>() - 600), 20) << to.dump();
            EXPECT_GT(to[2].get<int>(), 100) << to.dump();
        }
}

TEST(StudioPanels, TheCutBetweenTwoShotsIsDragged) {
    auto on = flying(fresh("studio_panels_cut"));
    for (const double at : {0.0, 8.0}) {
        const auto done = studio::run_command(on, "clip.add",
                                              {{"scene", "fly_by"},
                                               {"clip",
                                                {{"at", at},
                                                 {"beats", 8},
                                                 {"kind", "camera_move"},
                                                 {"movement", "starspeed.camera_hold"},
                                                 {"params", {{"target", "tug"}}},
                                                 {"title", at == 0 ? "First" : "Second"}}}});
        ASSERT_TRUE(done) << done.error().message;
    }
    ASSERT_TRUE(studio::run_command(on, "save", json::object()));
    panels_alone window(on);
    window.panels->open_scene("fly_by");
    for (int i = 0; i < 3; ++i)
        window.frame();
    const json before = window.panels->timeline_model()["clips"];
    const auto second = before.back()["id"].get<std::int64_t>();
    const auto line = window.panels->cut_line(second);
    ASSERT_TRUE(line);
    window.drag(*line, {line->x - 60, line->y});
    const json& after = window.panels->timeline_model()["clips"];
    const double at = after.back()["at"].get<double>();
    EXPECT_LT(at, 8) << after.dump();
    EXPECT_EQ(after.back()["beats"].get<double>(), 16 - at) << after.dump();
    EXPECT_EQ(after[after.size() - 2]["beats"].get<double>(), at) << after.dump();
    window.panels->undo();
    EXPECT_EQ(window.panels->timeline_model()["clips"], before);
}

TEST(StudioStage, AViewFromOutsideShowsWhereAPlaceFallsAndLeavesTheSceneAsItWas) {
    auto on = opened(fresh("studio_stage_outside"));
    auto stage = staged(on.pack);
    ASSERT_TRUE(stage);
    const auto own = pixels_at(*stage, 30);
    const auto courier = stage->body("courier");
    ASSERT_TRUE(courier);
    const studio::stage_point aim = courier->origin;
    const studio::stage_point eye{aim[0] + 1500, aim[1] - 3000, aim[2] + 1200};
    stage->look_from(studio::stage_viewpoint{eye, aim, 50});
    ASSERT_NE(stage->picture(), nullptr);
    EXPECT_NE(pixels_at(*stage, 30), own);
    // What is aimed at is in the middle, what is above it higher up, what is behind the eye
    // nowhere.
    const auto middle = stage->on_picture(aim);
    ASSERT_TRUE(middle);
    EXPECT_NEAR((*middle)[0], .5, .01);
    EXPECT_NEAR((*middle)[1], .5, .01);
    const auto above = stage->on_picture({aim[0], aim[1], aim[2] + 500});
    ASSERT_TRUE(above);
    EXPECT_LT((*above)[1], (*middle)[1] - .05);
    EXPECT_FALSE(stage->on_picture({eye[0] + 1500, eye[1] - 3000, eye[2] + 1200}));
    stage->look_from(std::nullopt);
    EXPECT_EQ(pixels_at(*stage, 30), own);
}

TEST(StudioStage, AChangeNotYetSavedIsShown) {
    auto on = opened(fresh("studio_stage_change"));
    auto before = staged(on.pack);
    ASSERT_TRUE(before);
    const auto was = pixels_at(*before, 30);
    before.reset();
    const auto shown = studio::run_command(on, "scene.show", {{"scene", "ashgate_hail"}});
    ASSERT_TRUE(shown);
    const auto cameras = (*shown)["set"]["cameras"];
    ASSERT_FALSE(cameras.empty());
    for (const auto& [name, camera] : cameras.items()) {
        const auto done = studio::run_command(
            on, "scene.set_camera",
            {{"scene", "ashgate_hail"}, {"id", name}, {"values", {{"fov", 90}}}});
        ASSERT_TRUE(done) << done.error().message;
    }
    ASSERT_TRUE(on.pack.unsaved());
    auto after = staged(on.pack);
    ASSERT_TRUE(after);
    EXPECT_NE(pixels_at(*after, 30), was);
}

TEST(StudioWindow, IsDrawnIntoAPictureWithNoDisplay) {
    const auto work = fresh("studio_window_shot");
    auto on = opened(work);
    const auto shot = work / "window.png";
    const auto quoted = [](const fs::path& path) { return "\"" + path.string() + "\""; };
    const auto ran = starspeed::test_files::run_program(
        quoted(STARSPEED_STUDIO) + " --history " + quoted(work / "state") + " " +
            quoted(work / "pack") + " window tick=30 width=1280 height=800 " +
            quoted("shot=" + shot.string()),
        work / "printed.txt");
    EXPECT_EQ(ran, 0) << starspeed::test_files::printed_text(work / "printed.txt");
    ASSERT_TRUE(fs::is_regular_file(shot));
    EXPECT_GT(fs::file_size(shot), 10000u);
}

TEST(StudioWords, ALanguageWithNoFileIsSaidToBeShownInEnglish) {
    const auto dir = fresh("studio_words_missing");
    EXPECT_EQ(studio::load_language(dir, "fr").size(), 1u);
    EXPECT_EQ(studio::tr("menu.file"), "File");
    EXPECT_TRUE(studio::load_language(dir, "en").empty());
    EXPECT_TRUE(studio::load_language(dir, "").empty());
}

TEST(StudioPanels, ACheckboxWritesItsNewValueOnce) {
    auto on = opened(fresh("studio_panels_checkbox"));
    const auto stars = [&] {
        const auto shown = studio::run_command(on, "scene.show", {{"scene", "ashgate_hail"}});
        return shown && (*shown)["set"]["sky"]["stars"].get<bool>();
    };
    ASSERT_TRUE(stars());
    panels_alone window(on);
    window.panels->open_scene("ashgate_hail");
    for (int i = 0; i < 4; ++i)
        window.frame();
    const ImGuiWindow* const inspector =
        ImGui::FindWindowByName(studio::panel("inspector").c_str());
    ASSERT_NE(inspector, nullptr);
    // (Down the column of the fields until a click changes the pack: the first box is the stars'.)
    const float x = inspector->Pos.x + 122;
    for (float y = inspector->Pos.y + 40; y < inspector->Pos.y + inspector->Size.y && stars();
         y += 6)
        window.click(x, y);
    EXPECT_FALSE(stars());
}

TEST(StudioPanels, ASetTheGameDoesNotReadIsNotTakenIn) {
    const auto work = fresh("studio_panels_bad_set");
    auto on = opened(work);
    const auto file = work / "pack/scenes/3d/ashgate_hail.json";
    auto set = json::parse(bytes_of(file));
    set["bodies"][0]["id"] = 5;
    std::ofstream(file, std::ios::binary) << set.dump(2);
    panels_alone window(on);
    window.panels->open_scene("ashgate_hail");
    for (int i = 0; i < 4; ++i)
        window.frame();
    EXPECT_NE(window.panels->hint().find("the game does not read its set file"), std::string::npos)
        << window.panels->hint();
}

TEST(StudioWindow, ItsPictureIsNotWrittenOverAFileOfThePackOrAnotherFile) {
    const auto work = fresh("studio_window_keeps");
    auto on = opened(work);
    const auto quoted = [](const fs::path& path) { return "\"" + path.string() + "\""; };
    std::ofstream(work / "notes.png") << "not a picture";
    for (const auto& target :
         {work / "pack/game.toml", work / "pack/window.png", work / "notes.png"}) {
        const bool there = fs::exists(target);
        const auto before = there ? bytes_of(target) : std::string();
        const auto ran = starspeed::test_files::run_program(
            quoted(STARSPEED_STUDIO) + " --history " + quoted(work / "state") + " " +
                quoted(work / "pack") + " window " + quoted("shot=" + target.string()),
            work / "printed.txt");
        EXPECT_NE(ran, 0) << target;
        EXPECT_EQ(fs::exists(target), there) << target;
        if (there) {
            EXPECT_EQ(bytes_of(target), before) << target;
        }
    }
}

} // namespace

// ---- the Encounter view's layout, driven by the pointer -----------------------------------------

using grip = studio::layout_view::grip;
using box = studio::layout_view::box;
using look_from = studio::layout_view::from;

/// A session on a copy of The Long Ebb with an encounter `layout` of three ships at Margin; or
/// (`small`) on a copy of a small pack that has one people, for what takes many changes.
studio::studio_session laid_out(const std::string& name, bool small = false) {
    const auto work = fresh(name);
    fs::copy(source / (small ? "packs/examples/small-flight" : "games/long_ebb"), work / "pack",
             fs::copy_options::recursive);
    auto made = studio::project::open(work / "pack", work / "state");
    EXPECT_TRUE(made) << made.error().message;
    studio::studio_session on{std::move(*made), STARSPEED_LAUNCHER, "test"};
    const auto run = [&on](const char* command, const nlohmann::ordered_json& args) {
        const auto done = studio::run_command(on, command, args);
        EXPECT_TRUE(done) << command << ": " << done.error().message;
    };
    run("encounter.new", {{"name", "layout"}, {"at", small ? "Haven" : "Margin"}});
    const auto ship = [&](const char* species, const char* kind, int x, int y, int z) {
        run("encounter.add_ship", {{"name", "layout"},
                                   {"species", small ? "raiders" : species},
                                   {"kind", small ? "raider" : kind},
                                   {"place", {x, y, z}},
                                   {"heading", 32768}});
    };
    ship("orrow", "hammer", -3000, 9000, 1200);
    ship("orrow", "spark", 2000, 5000, -600);
    ship("vellid", "kite", 3500, 8500, 400);
    return on;
}

nlohmann::ordered_json laid(studio::studio_session& on) {
    const auto done = studio::run_command(on, "encounter.show", {{"name", "layout"}});
    EXPECT_TRUE(done) << done.error().message;
    return done ? (*done)["encounter"] : nlohmann::ordered_json();
}

std::array<int, 3> place(const nlohmann::ordered_json& encounter, std::size_t ship) {
    const auto& at = encounter["ships"][ship - 1]["place"];
    return {at[0].get<int>(), at[1].get<int>(), at[2].get<int>()};
}

/// Where the layout takes hold of `what` of `who` in its top box (0), its bottom one (1) or the
/// composed view (2), which it must.
ImVec2 held(panels_alone& window, grip what, int who, int number = 0) {
    window.frame();
    const auto at = window.panels->encounters()->layout().handle(what, who, number);
    EXPECT_TRUE(at) << "no handle of kind " << static_cast<int>(what) << " for " << who;
    return at.value_or(ImVec2(0, 0));
}

/// What of the window's panels is cut off: a panel that cannot be scrolled the way its things go
/// past its edge.
std::string cut_off() {
    std::string out;
    for (const ImGuiWindow* one : GImGui->Windows) {
        if (!one->WasActive || one->Hidden || (one->Flags & ImGuiWindowFlags_ChildWindow))
            continue;
        const float wide = one->ContentSize.x + 2 * one->WindowPadding.x;
        const float tall = one->ContentSize.y + 2 * one->WindowPadding.y + one->TitleBarHeight;
        if (!(one->Flags & ImGuiWindowFlags_HorizontalScrollbar) && wide > one->Size.x + 1)
            out += std::string(one->Name) + " is " + std::to_string(wide - one->Size.x) +
                   " too wide; ";
        if ((one->Flags & ImGuiWindowFlags_NoScrollbar) && tall > one->Size.y + 1)
            out += std::string(one->Name) + " is " + std::to_string(tall - one->Size.y) +
                   " too tall; ";
    }
    return out;
}

void settle(panels_alone& window) {
    for (int i = 0; i < 6; ++i)
        window.frame();
}

void press(panels_alone& window, ImGuiKey key) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddKeyEvent(ImGuiMod_Ctrl, true);
    io.AddKeyEvent(key, true);
    window.frame();
    io.AddKeyEvent(key, false);
    io.AddKeyEvent(ImGuiMod_Ctrl, false);
    window.frame();
    window.frame();
}

TEST(StudioSize, TheStepsAndTheDisplaysSize) {
    EXPECT_EQ(studio::next_interface_size(100, 1), 125);
    EXPECT_EQ(studio::next_interface_size(100, -1), 75);
    EXPECT_EQ(studio::next_interface_size(75, -1), 75);
    EXPECT_EQ(studio::next_interface_size(200, 1), 200);
    EXPECT_EQ(studio::size_for_display(0), 100);
    EXPECT_EQ(studio::size_for_display(1), 100);
    EXPECT_EQ(studio::size_for_display(1.5f), 150);
    EXPECT_EQ(studio::size_for_display(3), 200);
}

TEST(StudioSize, TheChoiceIsKeptAndABadFileSaysWhatItMustBe) {
    const auto dir = fresh("studio_size_kept");
    auto read = studio::read_interface_size(dir);
    ASSERT_TRUE(read);
    EXPECT_FALSE(*read);
    ASSERT_TRUE(studio::write_interface_size(dir, 75));
    read = studio::read_interface_size(dir);
    ASSERT_TRUE(read);
    EXPECT_EQ(*read, 75);
    ASSERT_TRUE(studio::write_interface_size(dir, std::nullopt));
    read = studio::read_interface_size(dir);
    ASSERT_TRUE(read);
    EXPECT_FALSE(*read);
    std::ofstream(dir / "interface.json") << R"({"interface_size": 110})";
    const auto bad = studio::read_interface_size(dir);
    ASSERT_FALSE(bad);
    EXPECT_NE(bad.error().message.find("with 75, 100, 125, 150, 175 or 200."), std::string::npos)
        << bad.error().message;
}

TEST(StudioSize, TheKeysChangeItAndThePanelsAndTheChoiceIsKept) {
    const auto work = fresh("studio_size_keys");
    auto on = flying(work);
    panels_alone window(on, 1600, 900);
    window.panels->start_size(100, 100, work / "kept");
    window.panels->open_scene("fly_by");
    settle(window);
    const auto width = [] {
        return ImGui::FindWindowByName(studio::panel("inspector").c_str())->Size.x;
    };
    const float usual = width();
    press(window, ImGuiKey_Equal);
    press(window, ImGuiKey_Equal);
    EXPECT_EQ(window.panels->size_shown(), 150);
    EXPECT_EQ(ImGui::GetStyle().FontScaleMain, 1.5f);
    settle(window);
    EXPECT_GT(width(), usual * 1.4f);
    auto kept = studio::read_interface_size(work / "kept");
    ASSERT_TRUE(kept);
    EXPECT_EQ(*kept, 150);
    press(window, ImGuiKey_Minus);
    EXPECT_EQ(window.panels->size_shown(), 125);
    press(window, ImGuiKey_0);
    EXPECT_EQ(window.panels->size_shown(), 100);
    settle(window);
    EXPECT_NEAR(width(), usual, 3);
    kept = studio::read_interface_size(work / "kept");
    ASSERT_TRUE(kept);
    EXPECT_FALSE(*kept);
}

TEST(StudioSize, NothingIsCutOffInASmallWindowAtAnySize) {
    auto on = flying(fresh("studio_size_clip"));
    // (A movement of one of the scene's ways, cut short: every field of a clip is shown.)
    std::string movement;
    const auto shown = studio::run_command(on, "timeline.show", {{"scene", "fly_by"}});
    ASSERT_TRUE(shown) << shown.error().message;
    for (const auto& clip : (*shown)["timeline"]["clips"])
        if (clip["kind"] == "move" && movement.empty()) {
            movement = "clip:" + clip["id"].dump();
            const auto set =
                studio::run_command(on, "clip.set",
                                    {{"scene", "fly_by"},
                                     {"id", clip["id"]},
                                     {"values",
                                      {{"over", clip["beats"].get<double>() + 1},
                                       {"when", {{"arg", "replaced"}, {"is", true}}}}}});
            ASSERT_TRUE(set) << set.error().message;
        }
    ASSERT_FALSE(movement.empty());
    const auto ways = studio::run_command(
        on, "timeline.set",
        {{"scene", "fly_by"}, {"walk_args", {{{"replaced", false}}, {{"replaced", true}}}}});
    ASSERT_TRUE(ways) << ways.error().message;
    for (const auto& [width, height] : {std::pair{1280, 720}, std::pair{1600, 900}}) {
        panels_alone window(on, width, height);
        window.panels->open_scene("fly_by");
        for (const int size : {75, 100, 150, 200}) {
            SCOPED_TRACE(std::to_string(width) + " at " + std::to_string(size));
            window.panels->choose_size(size);
            window.panels->show_scene();
            window.panels->select_member(movement);
            settle(window);
            EXPECT_EQ(cut_off(), "") << "scene";
            window.panels->show_talk();
            settle(window);
            EXPECT_EQ(cut_off(), "") << "talk";
            window.panels->open_room({});
            settle(window);
            EXPECT_EQ(cut_off(), "") << "room";
            window.panels->open_encounter({});
            settle(window);
            EXPECT_EQ(cut_off(), "") << "encounter";
            window.panels->open_system({});
            for (const auto tab : {studio::system_view::tab::chart, studio::system_view::tab::goods,
                                   studio::system_view::tab::bodies}) {
                window.panels->systems()->show(tab);
                settle(window);
                EXPECT_EQ(cut_off(), "") << "systems, tab " << static_cast<int>(tab);
            }
            for (const char* const ship : {"player", "gnat", "orrow/hammer"}) {
                window.panels->open_ships(ship);
                for (const auto tab :
                     {studio::ship_view::tab::model, studio::ship_view::tab::compare,
                      studio::ship_view::tab::fleets, studio::ship_view::tab::feel,
                      studio::ship_view::tab::kept}) {
                    window.panels->ships()->show(tab);
                    settle(window);
                    EXPECT_EQ(cut_off(), "") << ship << ", tab " << static_cast<int>(tab);
                }
            }
            for (const char* const part : {"cell_stack", "wing_mind"}) {
                window.panels->open_parts(part);
                for (const auto tab :
                     {studio::part_view::tab::does, studio::part_view::tab::sockets}) {
                    window.panels->parts()->show(tab);
                    settle(window);
                    EXPECT_EQ(cut_off(), "") << part << ", tab " << static_cast<int>(tab);
                }
            }
            window.panels->open_words("content/fight_words.json#fleet_gone");
            settle(window);
            EXPECT_EQ(cut_off(), "") << "words";
            for (const char* const item : {"cell_stack", "ballast_ice", "fuel"}) {
                window.panels->open_items(item);
                settle(window);
                EXPECT_EQ(cut_off(), "") << item;
            }
        }
    }
}

std::vector<std::string> talks_of(studio::studio_session& on) {
    std::vector<std::string> out;
    const auto found = studio::run_command(on, "talk.list", json::object());
    EXPECT_TRUE(found) << found.error().message;
    if (found)
        for (const auto& one : (*found)["talks"])
            out.push_back(one["talk"].get<std::string>());
    return out;
}

TEST(StudioTalkPlay, TheButtonIsThereForEveryShippedConversationAtEverySize) {
    int number = 0;
    for (const char* pack : {"games/long_ebb", "packs/examples/small-trade",
                             "packs/examples/small-rooms", "packs/examples/small-flight"}) {
        SCOPED_TRACE(pack);
        auto on =
            on_pack(fresh("studio_talk_play" + std::to_string(number++)), pack, STARSPEED_LAUNCHER);
        const auto talks = talks_of(on);
        EXPECT_FALSE(talks.empty());
        for (const auto& [width, height] : {std::pair{1280, 720}, std::pair{1920, 1080}}) {
            panels_alone window(on, width, height);
            for (const auto& talk : talks) {
                window.panels->show_talk(talk);
                settle(window);
                EXPECT_EQ(window.panels->why_not_played(), "") << talk;
            }
            for (const int size : {75, 100, 150, 200}) {
                window.panels->choose_size(size);
                settle(window);
                const auto& [from, to] = window.panels->play_button();
                EXPECT_GE(from.x, 0) << width << " at " << size;
                EXPECT_LE(to.x, static_cast<float>(width)) << width << " at " << size;
                EXPECT_LE(to.y, static_cast<float>(height) / 2) << width << " at " << size;
                EXPECT_GT(to.x - from.x, 40) << width << " at " << size;
            }
        }
    }
}

#ifndef _WIN32
TEST(StudioTalkPlay, APressStartsTheGameInTheConversationAndAReasonIsShownWhereItCannot) {
    // (In the game's place, a script that writes down what it is started with.)
    const auto work = fresh("studio_talk_press");
    const auto told = work / "told";
    const auto game = work / "game";
    std::ofstream(game) << "#!/bin/sh\nprintf '%s\\n' \"$@\" > '" << told.string() << ".part'\nmv '"
                        << told.string() << ".part' '" << told.string() << "'\n";
    fs::permissions(game, fs::perms::owner_all);
    auto on = on_pack(work, "packs/examples/small-trade", game);
    panels_alone window(on);
    window.panels->show_talk("wickers");
    settle(window);
    const auto press_it = [&] {
        const auto& [from, to] = window.panels->play_button();
        window.click((from.x + to.x) / 2, (from.y + to.y) / 2);
    };
    press_it();
    for (int i = 0; i < 500 && !fs::exists(told); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    EXPECT_EQ(bytes_of(told), "--data\n" + on.pack.dir().string() + "\n--talk\nwickers\n");
    fs::remove(told);

    // Changes held are saved first, and the button says so.
    ASSERT_TRUE(window.panels->run("talk.set_words",
                                   {{"talk", "wickers"}, {"state", "hub"}, {"text", "Well met."}}))
        << window.panels->hint();
    settle(window);
    EXPECT_NE(window.panels->why_not_played().find("Save first"), std::string::npos);
    press_it();
    EXPECT_FALSE(fs::exists(told));
    window.panels->undo();
    settle(window);
    EXPECT_EQ(window.panels->why_not_played(), "");

    // A conversation another takes the place of is not in the game, which its button says.
    const auto index = work / "pack/dialog/conversations.json";
    auto lines = json::parse(bytes_of(index));
    auto second = lines[0];
    second["graph"] = lines[1]["graph"];
    second["species"] = lines[0]["species"];
    const auto hidden = lines[0]["graph"].get<std::string>();
    lines[1] = second;
    std::ofstream(index) << lines.dump(1);
    window.panels->reload();
    window.panels->show_talk(hidden);
    settle(window);
    EXPECT_NE(window.panels->why_not_played().find("no conversation named '" + hidden + "'"),
              std::string::npos)
        << window.panels->why_not_played();
}
#endif

TEST(StudioTalkPlay, AConversationThatEndsAtOnceIsNotOfferedUntilAValueOpensIt) {
    const auto work = fresh("studio_talk_ends");
    auto on = on_pack(work, "packs/examples/small-trade", STARSPEED_LAUNCHER);
    // (Its one start rule holds in no new game.)
    const auto file = work / "pack/dialog/wickers.json";
    auto graph = json::parse(bytes_of(file));
    graph["start"] = json::parse(
        R"([{"when": [{"var": "species.3.met", "op": "==", "value": 1}], "state": "hub"}])");
    std::ofstream(file) << graph.dump(1);
    panels_alone window(on);
    window.panels->show_talk("wickers");
    settle(window);
    EXPECT_NE(window.panels->why_not_played().find("ends before anything is said"),
              std::string::npos)
        << window.panels->why_not_played();
    // The value that opens it, typed in its field; taken away again, it is not offered.
    const auto type = [&](const char* text) {
        ImGuiWindow* const panel = ImGui::FindWindowByName(studio::panel("talks").c_str());
        ASSERT_NE(panel, nullptr);
        const ImGuiID row = ImHashStr("species.3.met", 0, panel->ID);
        ImGui::ActivateItemByID(ImHashStr("##v", 0, row));
        settle(window);
        press(window, ImGuiKey_A);
        if (*text)
            ImGui::GetIO().AddInputCharactersUTF8(text);
        else
            ImGui::GetIO().AddKeyEvent(ImGuiKey_Delete, true);
        window.frame();
        ImGui::GetIO().AddKeyEvent(ImGuiKey_Delete, false);
        ImGui::GetIO().AddKeyEvent(ImGuiKey_Enter, true);
        window.frame();
        ImGui::GetIO().AddKeyEvent(ImGuiKey_Enter, false);
        settle(window);
    };
    type("1");
    EXPECT_EQ(window.panels->why_not_played(), "");
    type("");
    EXPECT_NE(window.panels->why_not_played(), "");
}

TEST(StudioTalkPlay, TheGameHoldsAConversationByItsOption) {
    const auto work = fresh("studio_talk_option");
    const auto shot = work / "talk.png";
    const auto pack = source / "packs/examples/small-trade";
    const auto run = [&](std::vector<std::string> more) {
        std::vector<std::string> args{"--data", pack.string(), "--save-dir", work.string(),
                                      "--talk"};
        args.insert(args.end(), more.begin(), more.end());
        return studio::run_program(STARSPEED_LAUNCHER, args, work / "printed.txt",
                                   std::chrono::seconds(120));
    };
    const auto good =
        run({"wickers", "--args", R"({"species.3.met": 1})", "--shot", shot.string()});
    ASSERT_TRUE(good) << good.error().message;
    EXPECT_EQ(good->status, 0) << good->printed;
    EXPECT_TRUE(fs::exists(shot));
    const auto bad = run({"nobody", "--shot", shot.string()});
    ASSERT_TRUE(bad) << bad.error().message;
    // (No name is no conversation and no encounter, and does not start the ordinary game.)
    for (const char* option : {"--talk", "--encounter"}) {
        const auto nameless =
            studio::run_program(STARSPEED_LAUNCHER,
                                {"--data", pack.string(), "--save-dir", work.string(), option, "",
                                 "--shot", (work / "none.png").string()},
                                work / "printed.txt", std::chrono::seconds(120));
        ASSERT_TRUE(nameless) << nameless.error().message;
        EXPECT_NE(nameless->status, 0) << option;
        EXPECT_NE(nameless->printed.find(std::string(option) + " was given an empty name"),
                  std::string::npos)
            << nameless->printed;
        EXPECT_FALSE(fs::exists(work / "none.png")) << option;
    }
    EXPECT_NE(bad->status, 0);
    EXPECT_NE(bad->printed.find("Its conversations are: "), std::string::npos) << bad->printed;
}

TEST(StudioTalkPlay, IsPicturedForApproval) {
    const char* const folder = std::getenv("STARSPEED_STUDIO_STILLS");
    if (!folder)
        GTEST_SKIP() << "STARSPEED_STUDIO_STILLS names no folder to save pictures into.";
    auto on = on_pack(fresh("studio_talk_stills"), "games/long_ebb", STARSPEED_LAUNCHER);
    for (const auto& [width, height] : {std::pair{1600, 900}, std::pair{1280, 720}}) {
        panels_alone window(on, width, height);
        window.paint();
        window.panels->show_talk("orrow");
        settle(window);
        const std::string name = std::to_string(width);
        window.save(fs::path(folder) / ("talk_" + name + ".png"));
        ASSERT_TRUE(window.panels->run(
            "talk.set_words", {{"talk", "orrow"}, {"state", "hall"}, {"text", "Well met."}}))
            << window.panels->hint();
        const auto& [from, to] = window.panels->play_button();
        ImGui::GetIO().AddMousePosEvent((from.x + to.x) / 2, (from.y + to.y) / 2);
        settle(window);
        window.save(fs::path(folder) / ("talk_unsaved_" + name + ".png"));
        window.panels->undo();
    }
}

/// Clicks the browser's field, after its tab where it is behind another panel (the Encounter
/// workspace has it beside the Inspector).
void enter_browser(panels_alone& window) {
    const std::string name = studio::resource_panel::window_name(window.panels->shown_workspace(),
                                                                 window.panels->narrow());
    const auto* const browser = ImGui::FindWindowByName(name.c_str());
    ASSERT_NE(browser, nullptr);
    window.rest();
    const auto* const bar = browser->DockNode ? browser->DockNode->TabBar : nullptr;
    if (bar && bar->SelectedTabId != browser->TabId) {
        const auto tab = std::ranges::find(bar->Tabs, browser->TabId, &ImGuiTabItem::ID);
        ASSERT_NE(tab, bar->Tabs.end());
        window.click(bar->BarRect.Min.x + tab->Offset + tab->Width / 2, bar->BarRect.GetCenter().y);
        window.rest();
        ASSERT_EQ(bar->SelectedTabId, browser->TabId) << "its tab does not come forward";
    }
    window.click(browser->Pos.x + 60, browser->Pos.y + browser->TitleBarHeight + 20);
}

/// Empties the browser's field.
void look_for_all(panels_alone& window) {
    ASSERT_NO_FATAL_FAILURE(enter_browser(window));
    press(window, ImGuiKey_A);
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Delete, true);
    window.frame();
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Delete, false);
    settle(window);
}

/// Puts `text` in the browser's field, so that what has it in its name is listed.
void look_for(panels_alone& window, const std::string& text) {
    ASSERT_NO_FATAL_FAILURE(enter_browser(window));
    ImGui::GetIO().AddInputCharactersUTF8(text.c_str());
    settle(window);
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, false);
}

ImVec2 row_of(panels_alone& window, const std::string& id) {
    const auto at = window.panels->resources().place_of(id);
    EXPECT_TRUE(at) << id << " is not in sight";
    return at.value_or(ImVec2(0, 0));
}

TEST(StudioBrowser, OneClickShowsAResourceAndTwoOpenItInItsWorkspace) {
    const auto work = fresh("studio_browser_open");
    auto pack = studio::project::open(source / "games/long_ebb", work / "state");
    ASSERT_TRUE(pack);
    studio::studio_session on{std::move(*pack), STARSPEED_LAUNCHER, "test"};
    panels_alone window(on);
    window.panels->open_scene("first_sight");
    settle(window);
    const std::pair<const char*, studio::workspace> opened_in[] = {
        {"conversation:warden", studio::workspace::talk},
        {"room:bridge", studio::workspace::room},
        {"encounter:last_copies", studio::workspace::encounter},
        {"system:Margin", studio::workspace::system},
        {"scene:home_with_loan", studio::workspace::scene}};
    for (const auto& [id, where] : opened_in) {
        SCOPED_TRACE(id);
        const auto before = window.panels->shown_workspace();
        ASSERT_NO_FATAL_FAILURE(look_for(window, id));
        ASSERT_TRUE(window.panels->resources().place_of(id)) << "it is not in sight";
        const ImVec2 at = row_of(window, id);
        window.rest();
        window.click(at.x, at.y);
        EXPECT_EQ(window.panels->resources().chosen(), id);
        EXPECT_EQ(window.panels->shown_workspace(), before);
        window.rest();
        window.click(at.x, at.y);
        window.click(at.x, at.y);
        settle(window);
        ASSERT_EQ(window.panels->shown_workspace(), where);
        EXPECT_FALSE(window.panels->resources().inspecting());
        ASSERT_NO_FATAL_FAILURE(look_for_all(window));
    }
    EXPECT_EQ(window.panels->scene_shown(), "home_with_loan");
    ASSERT_NE(window.panels->systems(), nullptr);
    EXPECT_EQ(window.panels->systems()->system(), "Margin");
    EXPECT_FALSE(on.pack.unsaved());
}

TEST(StudioBrowser, ASoundDraggedToThePlaylistIsPutAtTheTimeAndOneUndoTakesItAway) {
    auto on = flying(fresh("studio_browser_drag"));
    panels_alone window(on, 1600, 1000);
    window.panels->open_scene("fly_by");
    settle(window);
    const auto clips = window.panels->timeline_model()["clips"].size();
    const auto sounds = studio::run_command(on, "sound.list", json::object());
    ASSERT_TRUE(sounds);
    const std::string cue = (*sounds)["sounds"][0];
    look_for(window, cue);
    const auto from = row_of(window, "sound:" + cue);
    const auto to = window.panels->playlist_place("sound:2", 4);
    ASSERT_TRUE(to);
    window.drag(from, ImVec2(to->x + 2, to->y));
    settle(window);
    const json now = window.panels->timeline_model()["clips"];
    ASSERT_EQ(now.size(), clips + 1);
    EXPECT_EQ(now.back()["cue"], cue);
    EXPECT_EQ(now.back()["at"], 4);
    EXPECT_EQ(now.back()["row"], 2);
    window.panels->undo();
    settle(window);
    EXPECT_EQ(window.panels->timeline_model()["clips"].size(), clips);
}

/// Presses the button `label` of the window `name`, within what is told apart by `inside`.
void press_button(panels_alone& window, const std::string& name, const char* label,
                  const char* inside = nullptr) {
    auto* const at = ImGui::FindWindowByName(name.c_str());
    ASSERT_NE(at, nullptr);
    const ImGuiID seed = inside ? at->GetID(inside) : at->ID;
    ImGui::ActivateItemByID(ImHashStr(label, 0, seed));
    window.frame();
    window.frame();
}

/// A copy of the example pack, with a timeline scene `fly_by` and two more with sounds.
studio::studio_session small_flying(const std::string& name) {
    const auto work = fresh(name);
    fs::copy(source / "packs/examples/small-flight", work / "pack", fs::copy_options::recursive);
    fs::create_directories(work / "pack/audio");
    fs::copy_file(source / "games/long_ebb/audio/bay_doors.wav", work / "pack/audio/door.wav");
    std::ofstream(work / "pack/audio/broken.wav") << "no sound";
    std::ofstream(work / "pack/cues.json") << R"({"cues": {
        "effect.door": {"sources": [{"recording": "audio/door.wav"}]},
        "effect.other": {"sources": [{"recording": "audio/door.wav"}]},
        "effect.broken": {"sources": [{"recording": "audio/broken.wav"}]}}})";
    auto pack = studio::project::open(work / "pack", work / "state");
    EXPECT_TRUE(pack) << pack.error().message;
    studio::studio_session on{std::move(*pack), STARSPEED_LAUNCHER, "test"};
    for (const char* scene : {"fly_by", "fly_on"}) {
        for (const auto& [command, args] :
             {std::pair<const char*, json>{"timeline.new",
                                           {{"scene", scene}, {"from", "ashgate_hail"}}},
              {"clip.add",
               {{"scene", scene},
                {"clip", {{"kind", "sound"}, {"at", 1}, {"cue", "effect.door"}}}}},
              {"save", json::object()}}) {
            const auto done = studio::run_command(on, command, args);
            EXPECT_TRUE(done) << command << ": " << done.error().message;
        }
    }
    return on;
}

/// The emitters of the courier as they are now, changes held included.
nlohmann::json courier_emitters(studio::studio_session& on) {
    return looks_now(on)["emitters"]["courier"];
}

TEST(StudioParticleWindow, AnEmitterIsPutOnTheHullMovedTurnedAndBroughtFromTheBrowser) {
    auto on = lit(fresh("studio_emitters_pointer"));
    panels_alone window(on, 1280, 1000);
    window.panels->open_scene("ashgate_hail");
    window.panels->seek(20);
    window.panels->look_around(true);
    window.panels->select_member("body:courier");
    settle(window);
    const auto valve = window.panels->preview_handle("emitter:valve");
    ASSERT_TRUE(valve) << window.panels->hint();
    EXPECT_FALSE(window.panels->preview_handle("emitter_way:valve"));
    const auto light = looks_now(on)["lamps"];

    // The valve is on the hull: a new one goes a little toward the hull's middle from it.
    const auto deck = window.panels->preview_handle("light:deck");
    ASSERT_TRUE(deck);
    ImVec2 place = *valve;
    for (float far = .3f; courier_emitters(on).size() == 3 && far < 1.4f; far += .1f) {
        window.panels->add_emitter();
        place =
            ImVec2(valve->x + (deck->x - valve->x) * far, valve->y + (deck->y - valve->y) * far);
        window.click(place.x, place.y);
    }
    window.rest();
    const auto put = courier_emitters(on);
    ASSERT_EQ(put.size(), 4u) << window.panels->hint();
    const auto id = put[3]["id"].get<std::string>();
    EXPECT_EQ(window.panels->emitter_chosen(), id);
    EXPECT_EQ(window.panels->light_chosen(), "");
    const auto handle = window.panels->preview_handle("emitter:" + id);
    ASSERT_TRUE(handle);
    EXPECT_LT(std::hypot(handle->x - place.x, handle->y - place.y), 20);

    // Turned by the end of its line: the way alone changes, and one undo turns it back.
    const auto tip = window.panels->preview_handle("emitter_way:" + id);
    ASSERT_TRUE(tip);
    window.drag(*tip, ImVec2(tip->x + 40, tip->y - 30));
    EXPECT_NE(courier_emitters(on)[3]["facing"], put[3]["facing"]);
    EXPECT_EQ(courier_emitters(on)[3]["at"], put[3]["at"]);
    window.panels->undo();
    settle(window);
    EXPECT_EQ(courier_emitters(on), put);

    // Particles let go on the hull are given off there; a kind of bursts alone is refused.
    look_for(window, "vapour");
    window.drag(row_of(window, "particle:vapour"), place);
    const auto brought = courier_emitters(on);
    ASSERT_EQ(brought.size(), 5u) << window.panels->hint();
    EXPECT_EQ(brought[4]["effect"], "vapour");
    EXPECT_EQ(looks_now(on)["lamps"], light);
}

TEST(StudioParticleWindow, WhatWasToBePutIsForgottenWithItsScene) {
    auto on = small_flying("studio_particles_scenes");
    panels_alone window(on, 1280, 1000);
    const auto before = looks_now(on);
    for (const bool lamp : {false, true}) {
        window.panels->open_scene("fly_by");
        window.panels->look_around(true);
        window.panels->select_member("body:courier");
        settle(window);
        window.panels->choose_emitter("valve");
        if (lamp)
            window.panels->add_light();
        else
            window.panels->add_emitter();
        window.panels->open_scene("fly_on");
        window.panels->select_member("body:courier");
        settle(window);
        EXPECT_EQ(window.panels->emitter_chosen(), "");
        const auto valve = window.panels->preview_handle("emitter:valve");
        const auto deck = window.panels->preview_handle("light:deck");
        ASSERT_TRUE(valve && deck);
        for (float far = .3f; far < 1.4f; far += .1f) {
            window.click(valve->x + (deck->x - valve->x) * far,
                         valve->y + (deck->y - valve->y) * far);
            window.rest();
        }
        EXPECT_EQ(looks_now(on), before) << (lamp ? "a lamp" : "an emitter");
    }
}

TEST(StudioParticleWindow, ParticlesLetGoOnABodysRowMakeAClipAndOthersSayWhereTheyGo) {
    auto on = small_flying("studio_particles_drop");
    panels_alone window(on, 1600, 1000);
    window.panels->open_scene("fly_by");
    settle(window);
    const auto clips = window.panels->timeline_model()["clips"].size();
    look_for(window, "vapour");
    const auto from = row_of(window, "particle:vapour");
    auto to = window.panels->playlist_place("camera", 3);
    ASSERT_TRUE(to);
    window.drag(from, ImVec2(to->x + 2, to->y));
    EXPECT_EQ(window.panels->timeline_model()["clips"].size(), clips);
    EXPECT_EQ(window.panels->hint(), studio::tr("assets.drop.on_emitter"));
    to = window.panels->playlist_place("body:courier", 3);
    ASSERT_TRUE(to);
    window.drag(from, ImVec2(to->x + 2, to->y));
    settle(window);
    const json now = window.panels->timeline_model()["clips"];
    ASSERT_EQ(now.size(), clips + 1) << window.panels->hint();
    EXPECT_EQ(now.back()["kind"], "particles");
    EXPECT_EQ(now.back()["emitter"], "valve");
    EXPECT_EQ(now.back()["at"], 3);
    // (Shown in the Inspector, it changes nothing by itself.)
    settle(window);
    EXPECT_EQ(window.panels->timeline_model()["clips"], now);
}

TEST(StudioPictures, APaletteAndAFullColourPictureAreBothBroughtToFullColour) {
    namespace content = starspeed::content;
    content::image entries{2, 1, content::pixel_format::indexed8, {0, 3}, {}};
    entries.pal.emplace();
    entries.pal->colors[0] = {1, 2, 3};
    entries.pal->colors[3] = {10, 20, 30};
    EXPECT_EQ(studio::in_full_colour(entries).pixels,
              (std::vector<std::uint8_t>{1, 2, 3, 0, 10, 20, 30, 255}));
    const content::image full{1, 1, content::pixel_format::rgba8, {9, 8, 7, 100}, {}};
    EXPECT_EQ(studio::in_full_colour(full).pixels, full.pixels);
}

TEST(StudioParticleWindow, AnEmitterOfARoomIsMovedTurnedAndPutThere) {
    auto on = lit(fresh("studio_emitters_room"));
    panels_alone window(on, 1400, 900);
    window.panels->open_room("berth", "seal");
    settle(window);
    auto* const room = window.panels->rooms();
    ASSERT_NE(room, nullptr);
    EXPECT_EQ(room->emitter_chosen(), "seal");
    const auto emitters = [&] {
        return nlohmann::json::parse(on.pack.read("rooms/berth.json").value().value())["emitters"];
    };
    const auto before = emitters();
    EXPECT_FALSE(on.pack.unsaved()) << "looking changes nothing";
    const auto at = room->emitter_place("seal"), way = room->emitter_place("seal", true);
    ASSERT_TRUE(at && way);
    window.drag(*at, ImVec2(at->x + 40, at->y - 30));
    EXPECT_NE(emitters()[0]["at"], before[0]["at"]);
    EXPECT_EQ(emitters()[0]["facing"], before[0]["facing"]);
    window.panels->undo();
    settle(window);
    EXPECT_EQ(emitters(), before);
    window.drag(*way, ImVec2(way->x + 60, way->y + 60));
    EXPECT_NE(emitters()[0]["facing"], before[0]["facing"]);
    EXPECT_EQ(emitters()[0]["at"], before[0]["at"]);

    // One put by a click, and one brought from the Browser.
    room->add_emitter();
    window.click(at->x + 120, at->y - 60);
    settle(window);
    ASSERT_EQ(emitters().size(), 3u) << window.panels->hint();
    EXPECT_EQ(room->emitter_chosen(), emitters()[2]["id"].get<std::string>());
    look_for(window, "drip");
    window.drag(row_of(window, "particle:drip"), ImVec2(at->x + 60, at->y - 90));
    ASSERT_EQ(emitters().size(), 4u) << window.panels->hint();
    EXPECT_EQ(emitters()[3]["effect"], "drip");
}

TEST(StudioParticleWindow, AKindIsShownWithItsSlidersAndACopyIsMadeOfIt) {
    auto on = lit(fresh("studio_particles_kind"));
    panels_alone window(on, 1280, 1000);
    window.panels->open_scene("ashgate_hail");
    settle(window);
    for (const char* kind : {"wake", "vapour", "sparks", "wisp", "drip"}) {
        window.panels->resources().choose("particle:" + std::string(kind));
        settle(window);
        EXPECT_EQ(window.panels->resources().chosen(), "particle:" + std::string(kind));
        EXPECT_FALSE(on.pack.unsaved()) << kind << ": " << window.panels->hint();
        EXPECT_EQ(cut_off(), "") << kind;
        EXPECT_EQ(ImGui::FindWindowByName(studio::panel("inspector").c_str())->ScrollMax.x, 0)
            << kind << " needs scrolling sideways";
    }
    press_button(window, studio::panel("inspector"), studio::tr("particles.copy").c_str(), "drip");
    settle(window);
    EXPECT_EQ(window.panels->resources().chosen(), "particle:drip_2") << window.panels->hint();
    EXPECT_TRUE(window.panels->particles().kinds().contains("drip_2"));
    window.panels->undo();
    settle(window);
    EXPECT_FALSE(window.panels->particles().kinds().contains("drip_2"));
    EXPECT_FALSE(window.panels->resources().inspecting());
}

TEST(StudioParticleWindow, IsPicturedForApproval) {
    const char* const into = std::getenv("STARSPEED_STUDIO_STILLS");
    if (!into)
        GTEST_SKIP() << "STARSPEED_STUDIO_STILLS names no folder to save pictures into.";
    const fs::path out = into;
    // (With the machine's own card: the software one is not sure to draw every particle.)
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
    auto gpu = starspeed::platform::open_gpu();
    if (!gpu)
        GTEST_SKIP() << gpu.error().message;
    auto on = small_flying("studio_particles_stills");
    ASSERT_TRUE(studio::run_command(on, "clip.add",
                                    {{"scene", "fly_by"},
                                     {"clip",
                                      {{"at", 0},
                                       {"kind", "particles"},
                                       {"body", "courier"},
                                       {"emitter", "valve"},
                                       {"level", 100}}}}));
    panels_alone window(on, 1600, 950, *gpu);
    window.paint();
    window.panels->resources().draw_at_once();
    window.panels->open_scene("fly_by");
    window.panels->seek(140);
    window.panels->look_around(true);
    window.panels->select_member("body:courier");
    settle(window);
    window.panels->choose_emitter("valve");
    // (Its emitters are farther down the Inspector than is in sight.)
    settle(window);
    ImGui::SetScrollY(ImGui::FindWindowByName(studio::panel("inspector").c_str()), 1e6f);
    window.save(out / "1_emitter_on_a_hull.png");
    window.panels->select_member("clip:" +
                                 window.panels->timeline_model()["clips"].back()["id"].dump());
    window.save(out / "2_clip_on_the_playlist.png");
    look_for(window, "particle:");
    window.panels->resources().choose("particle:vapour");
    window.save(out / "3_a_kind_and_its_sliders.png");
    window.panels->resources().choose("particle:sparks");
    window.rest(); // (a burst comes and goes: a moment with one in sight)
    window.save(out / "4_a_kind_that_bursts.png");
    window.panels->open_room("berth", "seal");
    window.save(out / "5_emitter_in_a_room.png");
}

TEST(StudioParticleWindow, EveryKindIsDrawnMoving) {
    auto on = lit(fresh("studio_particles_moving"));
    const auto kinds = studio::particles_of(on.pack);
    ASSERT_TRUE(kinds);
    for (const auto& [name, kind] : *kinds) {
        SCOPED_TRACE(name);
        const studio::particle_show show(kind);
        const auto lit_pixels = [](const starspeed::content::image& image) {
            int count = 0;
            for (std::size_t i = 0; i < image.pixels.size(); i += 4)
                count += image.pixels[i] > 40 || image.pixels[i + 2] > 60;
            return count;
        };
        const auto still = show.picture(-1, 128, 72);
        EXPECT_GT(lit_pixels(still), 3);
        EXPECT_EQ(still.width, 128);
        EXPECT_EQ(still.height, 72);
        EXPECT_EQ(still.pixels, show.picture(-1, 128, 72).pixels);
        int most = 0;
        std::set<std::vector<std::uint8_t>> pictures;
        for (int tick = 1000; tick < 1800; tick += 10) {
            const auto now = show.picture(tick, 128, 72);
            most = std::max(most, lit_pixels(now));
            pictures.insert(now.pixels);
        }
        EXPECT_GT(most, 3);
        EXPECT_GT(pictures.size(), 5u);
    }
}

TEST(StudioBrowser, WhatIsShownIsLeftByAClickInAnotherPanelAndDeleteTakesNothingUnseen) {
    auto on = flying(fresh("studio_browser_leave"));
    panels_alone window(on);
    window.panels->open_scene("fly_by");
    settle(window);
    const auto clips = window.panels->timeline_model()["clips"].size();
    window.panels->select_member("clip:1");
    window.panels->resources().choose("scene:fly_by");
    settle(window);
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Delete, true);
    window.frame();
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Delete, false);
    settle(window);
    EXPECT_EQ(window.panels->timeline_model()["clips"].size(), clips);
    EXPECT_TRUE(window.panels->resources().inspecting());
    const auto* const preview = ImGui::FindWindowByName(studio::panel("preview").c_str());
    ASSERT_NE(preview, nullptr);
    window.click(preview->Pos.x + preview->Size.x / 2, preview->Pos.y + preview->Size.y - 20);
    EXPECT_FALSE(window.panels->resources().inspecting());
}

TEST(StudioBrowser, TheInspectorShowsEveryKindWithNothingCutOff) {
    const auto work = fresh("studio_browser_kinds");
    auto pack = studio::project::open(source / "games/long_ebb", work / "state");
    ASSERT_TRUE(pack);
    studio::studio_session on{std::move(*pack), STARSPEED_LAUNCHER, "test"};
    panels_alone window(on, 1600, 900);
    window.panels->open_scene("first_sight");
    settle(window);
    const auto list = studio::resources_of(on);
    for (const auto kind : studio::resource_kinds) {
        // (The tug among the models: many scenes name it, so that the Inspector has to scroll.)
        const auto one = kind == "model"
                             ? std::ranges::find(list.all, "ships:tug", &studio::resource::name)
                             : std::ranges::find(list.all, kind, &studio::resource::kind);
        if (one == list.all.end()) {
            EXPECT_EQ(kind, "particle") << "(this pack has none; see StudioParticleWindow)";
            continue;
        }
        window.panels->resources().choose(one->id());
        settle(window);
        EXPECT_EQ(window.panels->resources().chosen(), one->id());
        EXPECT_EQ(cut_off(), "") << kind;
        const auto* const inspector = ImGui::FindWindowByName(studio::panel("inspector").c_str());
        ASSERT_NE(inspector, nullptr);
        EXPECT_EQ(inspector->ScrollMax.x, 0) << kind << " needs scrolling sideways";
    }
    EXPECT_FALSE(on.pack.unsaved());
}

/// Frames until `done`, for no longer than a minute.
template <typename Done> bool wait_for(panels_alone& window, Done&& done) {
    const auto until = std::chrono::steady_clock::now() + std::chrono::minutes(1);
    while (!done() && std::chrono::steady_clock::now() < until)
        window.frame();
    return done();
}

std::int64_t sound_clip(const json& timeline) {
    for (const auto& clip : timeline["clips"])
        if (clip["kind"] == "sound")
            return clip["id"].get<std::int64_t>();
    ADD_FAILURE() << "no sound";
    return 0;
}

TEST(StudioBrowser, AFileNameThatIsNoTextIsShownAndTheWindowGoesOn) {
#ifdef _WIN32
    GTEST_SKIP() << "A file name here is always text: a stray byte is read as a letter of it.";
#endif
    auto on = small_flying("studio_browser_not_utf8");
    std::error_code error;
    fs::copy_file(on.pack.dir() / "pictures/title.png", on.pack.dir() / "pictures/caf\xe9.png",
                  error);
    if (error)
        GTEST_SKIP() << "This system takes no such file name: " << error.message();
    panels_alone window(on);
    window.panels->open_scene("fly_by");
    window.panels->resources().choose("picture:pictures/caf\xe9.png");
    settle(window);
    EXPECT_EQ(window.panels->resources().chosen(), "picture:pictures/caf\xe9.png");
    EXPECT_EQ(window.panels->resources().trouble(), "");
    window.panels->resources().choose("scene:fly_by");
    settle(window);
    EXPECT_EQ(window.panels->resources().chosen(), "scene:fly_by");
}

TEST(StudioBrowser, AChoiceForAFieldIsDroppedWhenWhatItIsForIsNotShown) {
    auto on = small_flying("studio_browser_pick");
    panels_alone window(on);
    auto& panels = *window.panels;
    auto& browser = panels.resources();
    const std::string inspector = studio::panel("inspector");
    const auto ask_for_a_cue = [&] {
        panels.open_scene("fly_by");
        panels.select_member("clip:" + std::to_string(sound_clip(panels.timeline_model())));
        settle(window);
        press_button(window, inspector, studio::tr("assets.pick_cue").c_str());
        ASSERT_TRUE(browser.picking());
    };
    const auto cue_in = [&](const char* scene) {
        const auto shown = studio::run_command(on, "timeline.show", {{"scene", scene}});
        for (const auto& clip : (*shown)["timeline"]["clips"])
            if (clip["kind"] == "sound")
                return clip["cue"].get<std::string>();
        return std::string();
    };

    // (Chosen, it is the clip's.)
    ask_for_a_cue();
    look_for(window, "effect.other");
    ImVec2 at = row_of(window, "sound:effect.other");
    window.rest();
    window.click(at.x, at.y);
    settle(window);
    EXPECT_FALSE(browser.picking());
    EXPECT_EQ(cue_in("fly_by"), "effect.other");
    EXPECT_EQ(cue_in("fly_on"), "effect.door");
    panels.undo();

    ask_for_a_cue();
    panels.open_scene("fly_on");
    window.frame();
    EXPECT_FALSE(browser.picking()) << "another scene";
    ask_for_a_cue();
    panels.show_talk();
    window.frame();
    EXPECT_FALSE(browser.picking()) << "another workspace";
    panels.show_scene();
    settle(window);
    ask_for_a_cue();
    panels.select_member("body:courier");
    window.frame();
    EXPECT_FALSE(browser.picking()) << "another thing chosen";
    ask_for_a_cue();
    ASSERT_TRUE(panels.edit("clip.set", {{"id", sound_clip(panels.timeline_model())},
                                         {"values", {{"cue", "effect.other"}}}}));
    window.frame();
    EXPECT_FALSE(browser.picking()) << "another cue";
    panels.undo();
    ask_for_a_cue();
    ASSERT_TRUE(panels.edit("clip.remove", {{"id", sound_clip(panels.timeline_model())}}));
    window.frame();
    EXPECT_FALSE(browser.picking()) << "the clip taken away";
    panels.undo();

    // (Likewise for the model of a body.)
    panels.select_member("body:courier");
    settle(window);
    press_button(window, inspector, "...", "bodies/courier/model");
    ASSERT_TRUE(browser.picking());
    window.frame();
    EXPECT_TRUE(browser.picking());
    panels.select_member("body:warden");
    window.frame();
    EXPECT_FALSE(browser.picking()) << "another body";
    EXPECT_EQ(cue_in("fly_on"), "effect.door");
    EXPECT_FALSE(on.pack.unsaved());
}

TEST(StudioBrowser, AStarGivenByAnAgentIsKeptWhenAnotherThingIsLookedAt) {
    auto on = small_flying("studio_browser_stars");
    panels_alone window(on);
    window.panels->open_scene("fly_by");
    settle(window);
    auto other = studio::project::open(on.pack.dir(), on.pack.dir().parent_path() / "state");
    ASSERT_TRUE(other);
    studio::studio_session agent{std::move(*other), STARSPEED_LAUNCHER, "agent"};
    ASSERT_TRUE(studio::run_command(agent, "resource.star", {{"name", "model:ships:courier"}}));
    window.panels->resources().choose("scene:fly_by");
    settle(window);
    const auto marks = studio::read_marks(on.pack);
    ASSERT_TRUE(marks);
    EXPECT_EQ(marks->starred, std::vector<std::string>{"model:ships:courier"});
    EXPECT_EQ(marks->recent, std::vector<std::string>{"scene:fly_by"});
}

TEST(StudioBrowser, ASoundThatCannotBeReadSaysSoEachTimeAndIsHeardOnceRepaired) {
    auto on = small_flying("studio_browser_broken_sound");
    panels_alone window(on);
    window.panels->open_scene("fly_by");
    auto& browser = window.panels->resources();
    for (int time = 0; time < 2; ++time) {
        browser.choose("sound:effect.broken");
        EXPECT_TRUE(wait_for(window, [&] { return !browser.trouble().empty(); })) << time;
        EXPECT_NE(browser.trouble().find("broken.wav"), std::string::npos) << browser.trouble();
        browser.choose("scene:fly_by");
        window.frame();
        EXPECT_EQ(browser.trouble(), "");
    }
    fs::copy_file(on.pack.dir() / "audio/door.wav", on.pack.dir() / "audio/broken.wav",
                  fs::copy_options::overwrite_existing);
    browser.choose("sound:effect.broken");
    EXPECT_TRUE(wait_for(window, [&] { return browser.sound_seconds() > 1; }));
}

TEST(StudioBrowser, AnErrorGoesWhenTheFileIsRepaired) {
    auto on = small_flying("studio_browser_repaired");
    const auto picture = on.pack.dir() / "pictures/title.png",
               sheet = on.pack.dir() / "sprites/warden.json";
    const std::string whole = bytes_of(sheet);
    std::ofstream(on.pack.dir() / "pictures/broken.png") << "no picture";
    std::ofstream(sheet, std::ios::trunc) << R"({"sheet": "warden.png", "frames": []})";
    panels_alone window(on);
    window.panels->open_scene("fly_by");
    auto& browser = window.panels->resources();
    browser.choose("picture:pictures/broken.png");
    settle(window);
    EXPECT_NE(browser.trouble().find("broken.png"), std::string::npos);
    // (By another program, seen by itself.)
    fs::copy_file(picture, on.pack.dir() / "pictures/broken.png",
                  fs::copy_options::overwrite_existing);
    EXPECT_TRUE(wait_for(window, [&] { return browser.trouble().empty(); }));
    // (A sprite's frames are read again with the pack.)
    browser.choose("sprite:warden");
    settle(window);
    EXPECT_NE(browser.trouble(), "");
    std::ofstream(sheet, std::ios::trunc) << whole;
    window.panels->reload();
    settle(window);
    EXPECT_EQ(browser.trouble(), "");
}

TEST(StudioBrowser, AnotherSoundIsChosenWithoutWaitingForTheLast) {
    const auto work = fresh("studio_browser_sounds");
    auto pack = studio::project::open(source / "games/long_ebb", work / "state");
    ASSERT_TRUE(pack);
    studio::studio_session on{std::move(*pack), STARSPEED_LAUNCHER, "test"};
    const auto list = studio::resources_of(on);
    // (The tune that takes longest to make ready.)
    using clock = std::chrono::steady_clock;
    std::string slowest;
    clock::duration takes{};
    for (const auto& one : list.all)
        if (one.kind == "music") {
            const auto from = clock::now();
            static_cast<void>(studio::resource_sound(on.pack, one));
            if (const auto took = clock::now() - from; took > takes)
                takes = took, slowest = one.id();
        }
    ASSERT_GT(takes, std::chrono::milliseconds(50)) << slowest;
    panels_alone window(on);
    window.panels->open_scene("first_sight");
    auto& browser = window.panels->resources();
    settle(window);
    browser.choose(slowest);
    const auto from = clock::now();
    browser.choose("sound:effect.bay.doors");
    EXPECT_LT(clock::now() - from, takes / 2) << slowest;
    EXPECT_TRUE(wait_for(window, [&] { return browser.sound_seconds() > 0; }));
    EXPECT_LT(browser.sound_seconds(), 10);
}

TEST(StudioBrowser, TheMovementsKeepTheirCopyOfThePackAndTellTheTrueError) {
    auto on = small_flying("studio_browser_movements");
    // (Where the copies are: a folder of this test's own.)
    const auto list = studio::resources_of(on);
    const auto* const movement = list.find("movement:starspeed.fly_to");
    ASSERT_NE(movement, nullptr);
    const auto copies = [] {
        std::set<fs::path> out;
        for (const auto& one : fs::directory_iterator(fs::temp_directory_path()))
            if (one.path().filename().string().starts_with("starspeed-studio-movements-"))
                out.insert(one.path());
        return out;
    };
    const auto before = copies();
    studio::resource_viewer viewer(on.pack, nullptr);
    const auto script = on.pack.dir() / "scripts/ashgate.lua";
    const std::string whole = bytes_of(script);
    std::ofstream(script, std::ios::trunc) << "this is no script";
    const auto first = viewer.picture(*movement, {}), second = viewer.picture(*movement, {});
    ASSERT_FALSE(first);
    ASSERT_FALSE(second);
    EXPECT_EQ(first.error().message, second.error().message);
    EXPECT_EQ(first.error().message.find("temporary"), std::string::npos) << first.error().message;
    std::ofstream(script, std::ios::trunc) << whole;
    viewer.renew();
    const auto drawn = viewer.picture(*movement, {});
    ASSERT_TRUE(drawn) << drawn.error().message;
    std::vector<fs::path> made;
    std::ranges::set_difference(copies(), before, std::back_inserter(made));
    // (Another program's test may make one meanwhile: this one's has this pack's sound cues.)
    std::erase_if(made, [&](const fs::path& at) {
        return bytes_of(at / "pack/cues.json") != bytes_of(on.pack.dir() / "cues.json");
    });
    ASSERT_EQ(made.size(), 1u);
    const auto model = made[0] / "pack/models/courier.glb",
               changed = made[0] / "pack/models/ships.json";
    const auto time = fs::last_write_time(model), was = fs::last_write_time(changed);
    std::ofstream(on.pack.dir() / "models/ships.json", std::ios::app) << "\n";
    viewer.renew();
    ASSERT_TRUE(viewer.picture(*movement, {}));
    EXPECT_EQ(fs::last_write_time(model), time) << "copied again";
    EXPECT_NE(fs::last_write_time(changed), was);
}

TEST(StudioBrowser, ASmallPictureOfASceneIsMadeAgainWhenAModelInItChanges) {
    auto on = small_flying("studio_browser_small");
    panels_alone window(on);
    window.panels->open_scene("fly_by");
    settle(window);
    window.panels->resources().draw_at_once();
    look_for(window, "scene:fly_by");
    const auto kept = [&] {
        std::set<fs::path> out;
        std::error_code error;
        for (const auto& one : fs::directory_iterator(on.pack.state_dir() / "pictures", error))
            out.insert(one.path());
        return out;
    };
    const auto before = kept();
    ASSERT_FALSE(before.empty());
    window.panels->reload();
    settle(window);
    EXPECT_EQ(kept(), before);
    std::ofstream(on.pack.dir() / "models/ships.json", std::ios::app) << "\n";
    window.panels->reload();
    settle(window);
    EXPECT_EQ(kept().size(), before.size() + 1);
    studio::keep_newest(on.pack.state_dir() / "pictures", 1);
    EXPECT_EQ(kept().size(), 1u);
}

/// A picture of the form that makes sprites, saved where STARSPEED_STUDIO_STILLS names a folder.
TEST(StudioBrowser, TheMakerOfSpritesIsPicturedForApproval) {
    const char* const into = std::getenv("STARSPEED_STUDIO_STILLS");
    if (!into)
        GTEST_SKIP() << "STARSPEED_STUDIO_STILLS names no folder to save pictures into.";
    const auto work = fresh("studio_browser_sprite_stills");
    fs::copy(source / "packs/examples/small-outpost", work / "pack", fs::copy_options::recursive);
    auto pack = studio::project::open(work / "pack", work / "state");
    ASSERT_TRUE(pack);
    studio::studio_session on{std::move(*pack), STARSPEED_LAUNCHER, "test"};
    panels_alone window(on, 1600, 1900);
    window.paint();
    window.panels->resources().draw_at_once();
    window.panels->resources().choose("model:ships:astronaut");
    settle(window);
    press_button(window, studio::panel("inspector"), studio::tr("sprite_maker.title").c_str());
    settle(window);
    window.save(fs::path(into) / "studio_sprite_maker.png");
}

/// Pictures of the Browser, saved where STARSPEED_STUDIO_STILLS names a folder.
TEST(StudioBrowser, IsPicturedForApproval) {
    const char* const into = std::getenv("STARSPEED_STUDIO_STILLS");
    if (!into)
        GTEST_SKIP() << "STARSPEED_STUDIO_STILLS names no folder to save pictures into.";
    const fs::path out = into;
    auto on = flying(fresh("studio_browser_stills"));
    panels_alone window(on, 1600, 900);
    window.paint();
    window.panels->open_scene("fly_by");
    settle(window);
    look_for(window, "movement:");
    const auto from = row_of(window, "movement:starspeed.fly_past");
    const auto to = window.panels->playlist_place("body:tug", 8);
    ASSERT_TRUE(to);
    window.rest();
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(from.x, from.y);
    window.frame();
    io.AddMouseButtonEvent(0, true);
    window.frame();
    for (int i = 1; i <= 8; ++i) {
        const float t = static_cast<float>(i) / 8;
        io.AddMousePosEvent(from.x + (to->x - from.x) * t, from.y + (to->y - from.y) * t);
        window.frame();
    }
    window.save(out / "browser_drag.png");
    io.AddMouseButtonEvent(0, false);
    settle(window);
    window.save(out / "browser_dropped.png");
    window.panels->undo();
    settle(window);
    ASSERT_NO_FATAL_FAILURE(look_for_all(window));
    look_for(window, "model:ships");
    window.panels->resources().draw_at_once();
    const auto* const browser = ImGui::FindWindowByName(
        studio::resource_panel::window_name(window.panels->shown_workspace()).c_str());
    ASSERT_NE(browser, nullptr);
    // (The box stands beside the kinds, or below them where a scroll bar leaves no room.)
    for (const ImVec2 box : {ImVec2(153, 99), ImVec2(20, 127)})
        if (!window.panels->resources().large_pictures())
            window.click(browser->Pos.x + box.x, browser->Pos.y + box.y);
    window.panels->resources().choose("model:ships:tug");
    settle(window);
    window.save(out / "browser_large_pictures.png");
    EXPECT_EQ(ImGui::FindWindowByName(studio::panel("inspector").c_str())->ScrollMax.x, 0);
}

TEST(StudioBrowser, EveryKindOfPictureIsDrawnAndASoundIsHeard) {
    const auto work = fresh("studio_browser_pictures");
    auto pack = studio::project::open(source / "games/long_ebb", work / "state");
    ASSERT_TRUE(pack);
    studio::studio_session on{std::move(*pack), STARSPEED_LAUNCHER, "test"};
    const auto list = studio::resources_of(on);
    studio::resource_viewer viewer(on.pack, nullptr);
    for (const char* id : {"model:ships:tug", "system:Harbour", "scene:first_sight", "room:bridge",
                           "conversation:warden", "encounter:last_copies",
                           "sprite:automaton_porter", "movement:starspeed.fly_to"}) {
        const auto* const one = list.find(id);
        ASSERT_NE(one, nullptr) << id;
        studio::resource_look look;
        const auto drawn = viewer.picture(*one, look);
        ASSERT_TRUE(drawn) << id << ": " << drawn.error().message;
        EXPECT_LE(std::max(drawn->width, drawn->height), look.size);
        const auto lit =
            std::ranges::count_if(drawn->pixels, [](auto v) { return v > 60 && v < 255; });
        EXPECT_GT(lit, 200) << id;
    }
    // (A model turned is another picture.)
    studio::resource_look front, back;
    back.yaw = 20;
    const auto& tug = *list.find("model:ships:tug");
    EXPECT_NE(viewer.picture(tug, front)->pixels, viewer.picture(tug, back)->pixels);
    for (const char* kind : {"sound", "music"}) {
        const auto one = std::ranges::find(list.all, kind, &studio::resource::kind);
        const auto sound = studio::resource_sound(on.pack, *one);
        ASSERT_TRUE(sound) << one->name << ": " << sound.error().message;
        EXPECT_GT(std::ranges::max(studio::loudness(*sound, 50)), .01f) << one->name;
    }
}

TEST(StudioBrowser, AModelIsDrawnInTheClipItPlays) {
    const auto work = fresh("studio_browser_clips");
    auto pack = studio::project::open(source / "packs/examples/small-outpost", work / "state");
    ASSERT_TRUE(pack);
    studio::studio_session on{std::move(*pack), STARSPEED_LAUNCHER, "test"};
    const auto list = studio::resources_of(on);
    const auto drawn = [&](const char* model, const char* clip, std::int64_t tick) {
        studio::resource_viewer viewer(on.pack, nullptr);
        studio::resource_look look;
        look.clip = clip, look.tick = tick;
        return viewer.picture(*list.find(model), look);
    };
    const auto rest = drawn("model:ships:astronaut", "", -1);
    const auto early = drawn("model:ships:astronaut", "Walk", 10);
    const auto later = drawn("model:ships:astronaut", "Walk", 25);
    ASSERT_TRUE(rest && early && later);
    EXPECT_NE(early->pixels, rest->pixels);
    EXPECT_NE(early->pixels, later->pixels);

    const auto none = drawn("model:ships:astronaut", "Swim", 0);
    ASSERT_FALSE(none);
    EXPECT_NE(none.error().message.find("has no clip 'Swim'. Its clips are"), std::string::npos)
        << none.error().message;
    const auto crate = drawn("model:ships:crate", "Walk", 0);
    ASSERT_FALSE(crate);
    EXPECT_NE(crate.error().message.find("has no clips"), std::string::npos)
        << crate.error().message;
}

TEST(StudioBrowser, AModelIsDrawnInAMovementOfItsFlight) {
    const auto work = fresh("studio_browser_flight");
    auto pack = studio::project::open(source / "packs/examples/small-flight", work / "state");
    ASSERT_TRUE(pack);
    studio::studio_session on{std::move(*pack), STARSPEED_LAUNCHER, "test"};
    const auto depot = *studio::resources_of(on).find("model:bodies:depot");
    const auto drawn = [&](int move, std::int64_t tick) {
        studio::resource_viewer viewer(on.pack, nullptr);
        studio::resource_look look;
        look.move = move, look.tick = tick;
        look.yaw = 20; // (from ahead, where the shutters are)
        return viewer.picture(depot, look);
    };
    const auto rest = drawn(-1, -1);
    ASSERT_TRUE(rest);
    const auto count = studio::run_command(on, "resource.show", {{"name", depot.id()}});
    ASSERT_TRUE(count);
    for (int move = 0; move < static_cast<int>((*count)["moves"].size()); ++move) {
        const auto moved = drawn(move, 60);
        ASSERT_TRUE(moved) << moved.error().message;
        EXPECT_NE(moved->pixels, rest->pixels) << move;
    }
}

TEST(StudioPanels, WhatAModelDoesInFlightIsShownAndChangesNothingByItself) {
    const auto work = fresh("studio_panels_flight");
    fs::copy(source / "packs/examples/small-flight", work / "pack", fs::copy_options::recursive);
    auto pack = studio::project::open(work / "pack", work / "state");
    ASSERT_TRUE(pack);
    studio::studio_session on{std::move(*pack), STARSPEED_LAUNCHER, "test"};
    panels_alone window(on);
    for (const char* const model : {"model:bodies:depot", "model:fleet.raiders:raider"}) {
        window.panels->resources().choose(model);
        window.frame();
        window.frame();
        EXPECT_EQ(window.panels->resources().trouble(), "");
    }
    EXPECT_FALSE(on.pack.unsaved());
}

TEST(StudioPanels, AClipOfAModelAndWhatHoldsABodyAreShownAndChangeNothingByThemselves) {
    const auto work = fresh("studio_panels_models");
    fs::copy(source / "packs/examples/small-outpost", work / "pack", fs::copy_options::recursive);
    auto pack = studio::project::open(work / "pack", work / "state");
    ASSERT_TRUE(pack);
    studio::studio_session on{std::move(*pack), STARSPEED_LAUNCHER, "test"};
    const auto run = [&on](const char* command, const json& arguments) {
        const auto done = studio::run_command(on, command, arguments);
        ASSERT_TRUE(done) << command << ": " << done.error().message;
    };
    run("timeline.new", {{"scene", "yard"}, {"from", "outpost"}, {"beats", 16}});
    run("clip.add", {{"scene", "yard"},
                     {"clip",
                      {{"at", 0},
                       {"beats", 4},
                       {"kind", "animate"},
                       {"body", "crew"},
                       {"clip", "Walk"},
                       {"blend", 0.5}}}});
    run("clip.add", {{"scene", "yard"},
                     {"clip",
                      {{"at", 2},
                       {"kind", "hold"},
                       {"body", "hammer"},
                       {"by", "crew"},
                       {"part", "item_r"},
                       {"turn", {0, 75, 0}},
                       {"offset", {0, 1.5, 0}}}}});
    run("save", json::object());
    panels_alone window(on);
    window.panels->open_scene("yard");
    window.frame();
    for (const auto& clip : window.panels->timeline_model()["clips"]) {
        window.panels->select_member("clip:" + clip["id"].dump());
        window.frame();
        window.frame();
    }
    EXPECT_FALSE(on.pack.unsaved());
}

TEST(StudioBrowser, ASpriteIsMadeOfTheModelShown) {
    const auto work = fresh("studio_browser_sprite");
    fs::copy(source / "packs/examples/small-outpost", work / "pack", fs::copy_options::recursive);
    auto pack = studio::project::open(work / "pack", work / "state");
    ASSERT_TRUE(pack);
    studio::studio_session on{std::move(*pack), STARSPEED_LAUNCHER, "test"};
    panels_alone window(on, 1280, 2600);
    auto& browser = window.panels->resources();
    browser.choose("model:ships:cargo_crate");
    settle(window);
    browser.choose("model:ships:repair_bot");
    settle(window);
    const std::string inspector = studio::panel("inspector");
    press_button(window, inspector, studio::tr("sprite_maker.title").c_str());
    settle(window);
    press_button(window, inspector, studio::tr("sprite_maker.make").c_str(), "sprite_maker");
    // (The name is the model's file's, whose sprite this pack has from the same tool.)
    const auto held = on.pack.read("sprites/repair_bot.json");
    ASSERT_TRUE(held && *held);
    EXPECT_TRUE(json::parse(**held)["tags"].contains("idle")) << **held;
    EXPECT_TRUE(on.pack.unsaved());
    settle(window);
    press_button(window, inspector, studio::tr("sprite_maker.see").c_str(), "sprite_maker");
    settle(window);
    EXPECT_EQ(browser.chosen(), "sprite:repair_bot");
    EXPECT_EQ(browser.trouble(), "");
}

TEST(StudioLayout, TheShipsAreDrawnWithTheirModels) {
    auto on = laid_out("studio_layout_models");
    panels_alone window(on);
    window.panels->open_encounter("layout");
    window.frame();
    window.frame();
    auto& view = window.panels->encounters()->layout();
    ASSERT_NE(view.scene(), nullptr);
    EXPECT_EQ(view.scene()->trouble(), "");
    EXPECT_EQ(view.scene()->model("orrow", "hammer"), "fleet.hammers:0");
    EXPECT_EQ(view.scene()->model("orrow", "spark"), "fleet.hammers:1");
    EXPECT_EQ(view.scene()->model("vellid", "kite"), "fleet.kites:0");
    EXPECT_GE(view.scene()->bodies().size(), 2u); // (Margin has a world and a sun)
}

TEST(StudioLayout, DraggingInTheGridMovesRaisesAndTurns) {
    auto on = laid_out("studio_layout_drag");
    panels_alone window(on);
    window.panels->open_encounter("layout");
    window.frame();
    window.frame();
    auto& view = window.panels->encounters()->layout();

    // Across the grid: the height stays.
    const auto before = place(laid(on), 2);
    ImVec2 at = held(window, grip::move, 2);
    window.drag(at, ImVec2(at.x + 60, at.y));
    auto now = place(laid(on), 2);
    EXPECT_NE(now, before);
    EXPECT_GT(now[0], before[0]);
    EXPECT_EQ(now[2], before[2]);
    EXPECT_EQ(window.panels->encounters()->chosen(), 2);

    // Up, by the double arrow: the place over the grid stays.
    const auto low = now;
    at = held(window, grip::raise, 2);
    window.drag(at, ImVec2(at.x, at.y - 40));
    now = place(laid(on), 2);
    EXPECT_EQ(now[0], low[0]);
    EXPECT_EQ(now[1], low[1]);
    EXPECT_GT(now[2], low[2]);

    // Round, by the knob on the level ring.
    at = held(window, grip::heading, 2);
    window.drag(at, held(window, grip::move, 1));
    const auto turned = laid(on);
    EXPECT_NE(turned["ships"][1]["heading"], 32768);
    EXPECT_EQ(place(turned, 2), now);

    // Nose up, by the knob on the arc.
    at = held(window, grip::pitch, 2);
    window.drag(at, ImVec2(at.x, at.y - 70));
    EXPECT_GT(laid(on)["ships"][1].value("pitch", 0), 0);

    // Looking about changes nothing of the encounter.
    const auto kept = laid(on);
    const double yaw = view.camera().yaw;
    window.drag(at, ImVec2(at.x + 90, at.y + 30), 2);
    EXPECT_NE(view.camera().yaw, yaw);
    EXPECT_EQ(laid(on), kept);

    // Each drag is one step to undo.
    const auto undone = studio::run_command(on, "undo", nlohmann::ordered_json::object());
    ASSERT_TRUE(undone) << undone.error().message;
    EXPECT_EQ(laid(on)["ships"][1].value("pitch", 0), 0);
}

TEST(StudioLayout, SeveralShipsChosenInAFlatBoxMoveTogetherAndAreChosenInEveryView) {
    auto on = laid_out("studio_layout_maps");
    panels_alone window(on);
    window.panels->open_encounter("layout");
    window.frame();
    window.frame();
    auto& view = window.panels->encounters()->layout();

    const auto one = place(laid(on), 1), two = place(laid(on), 2), three = place(laid(on), 3);
    window.drag(held(window, grip::move, 1, 1), held(window, grip::move, 1, 1));
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, 1);
    window.rest();
    const ImVec2 second = held(window, grip::move, 2, 1);
    window.click(second.x, second.y);
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, false);
    window.frame();
    EXPECT_EQ(view.chosen_all(), (std::set<int>{1, 2}));

    const ImVec2 at = held(window, grip::move, 2, 1);
    window.drag(at, ImVec2(at.x + 40, at.y - 30));
    const auto a = place(laid(on), 1), b = place(laid(on), 2);
    EXPECT_GT(a[0], one[0]);
    EXPECT_GT(a[1], one[1]);
    EXPECT_EQ(a[2], one[2]);
    for (std::size_t i = 0; i < 3; ++i)
        EXPECT_EQ(a[i] - one[i], b[i] - two[i]);
    EXPECT_EQ(place(laid(on), 3), three);

    EXPECT_EQ(view.chosen_all(), (std::set<int>{1, 2}));
}

TEST(StudioLayout, TheSunAndWorldsStayWhereTheyAreUntilUnlocked) {
    auto on = laid_out("studio_layout_lock");
    panels_alone window(on);
    window.panels->open_encounter("layout");
    window.frame();
    window.frame();
    auto& view = window.panels->encounters()->layout();
    EXPECT_TRUE(view.locked());

    /// The studio's place for a moved body, recorded.
    struct recorder final : studio::layout_bodies {
        std::vector<std::string>& moved;
        explicit recorder(std::vector<std::string>& into) : moved(into) {}
        std::vector<studio::layout_body>
        get(const std::vector<studio::layout_body>&) const override {
            return {{"sys.world", {4000, 3000, 0}, 500}};
        }
        bool move(const std::string& encounter, const std::string& id,
                  const std::array<double, 3>& to, std::string&) override {
            moved.push_back(encounter + " " + id + (to[0] > 4000 ? " right" : " left"));
            return true;
        }
    };
    std::vector<std::string> moved;
    view.set_bodies(std::make_unique<recorder>(moved));
    const auto kept = laid(on);
    ImVec2 at = held(window, grip::body, 0, 1);
    window.drag(at, ImVec2(at.x + 30, at.y));
    EXPECT_TRUE(moved.empty());

    view.lock(false);
    at = held(window, grip::body, 0, 1);
    window.drag(at, ImVec2(at.x + 30, at.y));
    EXPECT_EQ(moved, std::vector<std::string>{"layout sys.world right"});
    EXPECT_EQ(laid(on), kept);
}

TEST(StudioLayout, ADraggedWorldIsKeptInTheEncounterOrInTheSystemsLayout) {
    auto on = laid_out("studio_layout_bodies");
    panels_alone window(on);
    const auto world_of = [](studio::body_panel& bodies) {
        for (const auto& one : bodies.list()["bodies"])
            if (one["id"] == "sys.world")
                return one;
        return nlohmann::ordered_json();
    };
    const auto drag_world = [&](studio::layout_view& view, int number) {
        view.lock(false);
        window.frame();
        const auto at = view.handle(grip::body, 0, number);
        ASSERT_TRUE(at);
        window.drag(*at, ImVec2(at->x + 30, at->y));
        window.frame();
    };
    window.panels->open_encounter("layout");
    window.frame();
    window.frame();
    auto& shown = *window.panels->encounters();
    ASSERT_EQ(world_of(shown.bodies())["from"], "scenery");
    // (The scenery's world is off a map that shows the ships: it is brought among them first.)
    std::string why;
    ASSERT_TRUE(shown.bodies().move("sys.world", {1000, 7000, 0}, why)) << why;
    shown.read();
    window.frame();
    window.frame();
    drag_world(shown.layout(), 1);
    const auto kept = world_of(shown.bodies());
    EXPECT_EQ(kept["from"], "encounter");
    EXPECT_GT(kept["place"][0], 1000);
    EXPECT_EQ(laid(on)["bodies"]["sys.world"]["place"], kept["place"]);

    // Its pull is set apart from its place.
    const auto set = studio::run_command(
        on, "encounter.set",
        {{"name", "layout"}, {"values", {{"bodies", {{"sys.world", {{"mass_percent", 50}}}}}}}});
    ASSERT_TRUE(set) << set.error().message;
    EXPECT_TRUE(laid(on)["bodies"]["sys.world"].contains("place"));

    // The system's own layout, in the Systems workspace: views of its own, locked as they open.
    window.panels->open_system("Harbour");
    auto& systems = *window.panels->systems();
    systems.show(studio::system_view::tab::bodies);
    settle(window);
    auto& view = systems.layout();
    view.show(0, box::above);
    settle(window);
    EXPECT_TRUE(view.locked());
    EXPECT_TRUE(systems.showing_bodies());
    ASSERT_EQ(world_of(systems.bodies())["from"], "scenery");
    ASSERT_TRUE(systems.bodies().move("sys.world", {-9000, 30000, -2000}, why)) << why;
    systems.read();
    settle(window);
    EXPECT_EQ(world_of(systems.bodies())["from"], "layout");
    drag_world(view, 0);
    const auto dragged = world_of(systems.bodies());
    EXPECT_EQ(dragged["from"], "layout");
    EXPECT_NE(dragged["place"], (nlohmann::ordered_json{-9000, 30000, -2000}));
    // (One undo takes back the drag alone, and the panel shows it.)
    window.panels->undo();
    settle(window);
    EXPECT_EQ(world_of(systems.bodies())["place"], (nlohmann::ordered_json{-9000, 30000, -2000}));

    // Another system's are locked again, and the encounter still shows its own.
    view.lock(false);
    systems.open("Margin");
    settle(window);
    EXPECT_TRUE(view.locked());
    window.panels->open_encounter("layout");
    window.frame();
    EXPECT_EQ(world_of(shown.bodies())["place"], kept["place"]);
}

// ---- the Systems workspace ----------------------------------------------------------------------

using system_tab = studio::system_view::tab;

/// What a command answers, which must not refuse.
json answer(studio::studio_session& on, const std::string& command,
            const json& args = json::object()) {
    const auto done = studio::run_command(on, command, args);
    EXPECT_TRUE(done) << command << ": " << done.error().message;
    return done ? *done : json();
}

json position_of(studio::studio_session& on, const std::string& system) {
    return answer(on, "system.show", {{"system", system}})["values"]["position"]["value"];
}

/// Presses `key` alone, or with Shift held.
void type_key(panels_alone& window, ImGuiKey key) {
    ImGui::GetIO().AddKeyEvent(key, true);
    window.frame();
    ImGui::GetIO().AddKeyEvent(key, false);
    window.frame();
}

TEST(StudioLayout, TheCommandsTellAndDrawWhatTheViewsShow) {
    auto on = laid_out("studio_layout_commands");
    on.look_at_encounter = studio::look_at_encounter;
    const auto was = laid(on);
    const auto told = answer(on, "encounter.in_view", {{"name", "layout"}, {"view", "behind"}});
    ASSERT_EQ(told["ships"].size(), 4u) << told.dump(); // (yours too)
    panels_alone window(on, 1600, 900);
    window.panels->open_encounter("layout");
    settle(window);
    const auto& view = window.panels->encounters()->layout();
    const auto options = answer(on, "encounter.options", json::object());
    int sized = 0;
    for (int who = 1; who <= 3; ++who) {
        const auto& one = told["ships"][static_cast<std::size_t>(who)];
        const auto& at = was["ships"][static_cast<std::size_t>(who - 1)]["place"];
        const auto seen = studio::layout::see(
            view.sight(), {at[0].get<double>(), at[1].get<double>(), at[2].get<double>()}, 1);
        EXPECT_TRUE(one["in_picture"] == true || !seen.in);
        EXPECT_NEAR(one["at"][0].get<double>(), seen.x / view.sight().width, .002);
        EXPECT_NEAR(one["at"][1].get<double>(), seen.y / view.sight().height, .002);
        EXPECT_NEAR(one["distance"].get<double>(), seen.distance, 2);
        // (As large as the window's own marks have it: a model does not fill its radius.)
        for (const auto& people : options["species"])
            for (const auto& kind : people["kinds"])
                if (people["species"] == one["species"] && kind["kind"] == one["kind"]) {
                    const auto drawn = studio::layout::see(
                        view.sight(),
                        {at[0].get<double>(), at[1].get<double>(), at[2].get<double>()},
                        kind["size"].get<double>() * .72);
                    EXPECT_NEAR(one["width"].get<double>(), 2 * drawn.radius / view.sight().width,
                                .002);
                    ++sized;
                }
    }
    EXPECT_EQ(sized, 3);
    EXPECT_EQ(
        answer(on, "encounter.in_view", {{"name", "layout"}, {"view", "cockpit"}})["ships"].size(),
        3u);
    const auto out = fresh("studio_layout_commands_out");
    fs::create_directories(out);
    ImGuiContext* const before = ImGui::GetCurrentContext();
    for (const char* name :
         {"behind", "cockpit", "free", "grid", "above", "side", "front", "composed_edit"}) {
        const auto file = out / (std::string(name) + ".png");
        answer(on, "render", {{"encounter", "layout"}, {"view", name}, {"out", file.string()}});
        EXPECT_GT(fs::file_size(file), 2000u) << name;
        if (name == std::string("grid")) {
            // (The game's picture lies under the grid: black space, and not the box's own colour.)
            const auto png = bytes_of(file);
            const auto read = starspeed::formats::decode_png(
                std::span(reinterpret_cast<const std::uint8_t*>(png.data()), png.size()));
            ASSERT_TRUE(read);
            int black = 0;
            for (std::size_t i = 0; i + 3 < read->pixels.size(); i += 4)
                black += read->pixels[i] + read->pixels[i + 1] + read->pixels[i + 2] == 0;
            EXPECT_GT(black, 100000);
        }
    }
    EXPECT_EQ(ImGui::GetCurrentContext(), before);
    window.frame();
    EXPECT_EQ(laid(on), was);
}

TEST(StudioRoomWindow, EveryKindOfStepIsShownAndLeftAsItIs) {
    auto on = on_pack(fresh("studio_room_steps"), "packs/examples/small-rooms", STARSPEED_LAUNCHER);
    auto manifest = bytes_of(on.pack.dir() / "game.toml");
    manifest.replace(manifest.find("\nformat = 11\n"), 13, "\nformat = 13\n");
    std::ofstream(on.pack.dir() / "game.toml", std::ios::binary) << manifest;
    std::ofstream(on.pack.dir() / "scripts/rooms.lua", std::ios::binary | std::ios::app)
        << "\nstarspeed.action(\"mod.small-rooms.ring\", function()\n"
           "  return { handled = true, follow_up = \"\" }\nend)\n";
    std::ofstream(on.pack.dir() / "layouts/boxes.json", std::ios::binary)
        << R"({"corner": {"kind": "words", "x": 20, "y": 20, "w": 300}})";
    answer(on, "room.set_thing", json::parse(R"({"room": "chandlery", "id": "crate",
        "values": {"name": "A crate", "area": {"box": [120, 260, 40, 30]}}})"));
    const json steps = json::parse(R"([
        {"do": "choice", "text": "Open the crate?", "answers": ["Yes", "No"], "var": "answer"},
        {"do": "visit", "room": "workshop", "if": {"var": "answer", "is": 1}},
        {"do": "say", "text": "Rain on the roof.", "at": [300, 90], "box": {"w": 260}},
        {"do": "say", "text": "Hm.", "box": "corner", "if": {"var": "mod.small-rooms.key", "is": 1}},
        {"do": "caption", "text": "Later", "at": [320, 20], "align": "centre", "ticks": 280},
        {"do": "action", "action": "mod.small-rooms.ring:twice"},
        {"do": "talk", "with": "crate", "species": 3}])");
    answer(on, "room.click", {{"room", "chandlery"}, {"id", "crate"}, {"steps", steps}});
    panels_alone window(on, 1600, 1400);
    window.panels->open_room("chandlery", "crate");
    settle(window);
    for (float down : {0.0f, 1e6f}) {
        ImGui::SetScrollY(ImGui::FindWindowByName(studio::panel("room_inspector").c_str()), down);
        settle(window);
    }
    EXPECT_EQ(answer(on, "room.click", {{"room", "chandlery"}, {"id", "crate"}})["steps"], steps);
}

TEST(StudioRoomWindow, ThePictureComesNearerAndTheKeysMoveWhatIsChosen) {
    auto on = on_pack(fresh("studio_room_keys"), "packs/examples/small-flight", STARSPEED_LAUNCHER);
    panels_alone window(on, 1600, 900);
    window.panels->open_room("berth", "log");
    settle(window);
    auto& shown = *window.panels->rooms();
    const auto place = [&]() -> json {
        for (auto whole = answer(on, "room.info", {{"room", "berth"}});
             const auto& each : whole["things"])
            if (each["id"] == "log")
                return each["record"]["area"]["box"];
        return {};
    };
    const json was = place();
    ASSERT_EQ(was.size(), 4u);
    ImGuiIO& io = ImGui::GetIO();
    const ImVec2 on_room(was[0].get<float>() + 40, was[1].get<float>() + 40);
    const ImVec2 at = shown.place_of(on_room);
    io.AddMousePosEvent(at.x, at.y - 2);
    window.frame();
    for (int i = 0; i < 4; ++i) {
        io.AddMouseWheelEvent(0, 1);
        window.frame();
    }
    window.frame();
    EXPECT_NEAR(shown.nearer(), 2.07f, .02f);
    const ImVec2 near = shown.place_of(on_room);
    window.drag(near, ImVec2(near.x + 12, near.y + 9), 1);
    EXPECT_EQ(place(), was) << "the right button moved the thing";

    // Keys pressed one after the other are one change.
    type_key(window, ImGuiKey_RightArrow);
    type_key(window, ImGuiKey_RightArrow);
    type_key(window, ImGuiKey_DownArrow);
    EXPECT_EQ(place(), was);
    settle(window);
    for (int i = 0; i < 50; ++i)
        window.frame();
    EXPECT_EQ(place(), (json{was[0].get<int>() + 2, was[1].get<int>() + 1, was[2], was[3]}));
    window.panels->undo();
    settle(window);
    EXPECT_EQ(place(), was);
    type_key(window, ImGuiKey_LeftArrow);
    type_key(window, ImGuiKey_Escape);
    for (int i = 0; i < 50; ++i)
        window.frame();
    EXPECT_EQ(place(), was);
    type_key(window, ImGuiKey_Home);
    EXPECT_EQ(shown.nearer(), 1);
    // (A script of the pack names this one, so it stays and the reason is said.)
    type_key(window, ImGuiKey_Delete);
    settle(window);
    EXPECT_EQ(place(), was);
    EXPECT_NE(window.panels->hint().find("was not removed"), std::string::npos);
}

TEST(StudioRoomWindow, AMoveByTheKeysIsOfWhatWasChosenAndIsMadeBeforeAnythingElse) {
    auto on =
        on_pack(fresh("studio_room_waits"), "packs/examples/small-flight", STARSPEED_LAUNCHER);
    panels_alone window(on, 1600, 900);
    window.panels->open_room("berth", "seal");
    settle(window);
    auto& shown = *window.panels->rooms();
    const auto place = [&](std::size_t n) -> json {
        return json::parse(on.pack.read("rooms/berth.json").value().value())["emitters"][n]["at"];
    };
    const json seal = place(0), pipe = place(1);
    const auto to = [&](int by) { return json{seal[0].get<int>() + by, seal[1]}; };
    ImGuiIO& io = ImGui::GetIO();
    const auto held = [&] {
        const auto at = shown.emitter_place("seal");
        ASSERT_TRUE(at);
        io.AddMousePosEvent(at->x + 60, at->y);
        window.frame();
        const json was = place(0);
        type_key(window, ImGuiKey_RightArrow);
        ASSERT_EQ(place(0), was) << "it was not held";
    };
    // Another is chosen in the list, with the keyboard and by the command that opens the room.
    held();
    press_button(window, studio::panel("things"), "      pipe##emitter");
    EXPECT_EQ(shown.emitter_chosen(), "pipe");
    window.rest();
    window.rest();
    EXPECT_EQ(place(0), to(1));
    EXPECT_EQ(place(1), pipe);
    shown.select("seal");
    window.frame();
    held();
    shown.select("pipe");
    window.rest();
    window.rest();
    EXPECT_EQ(place(0), to(2));
    EXPECT_EQ(place(1), pipe);
    // And by a click on its mark.
    shown.select("seal");
    window.frame();
    held();
    const auto other = shown.emitter_place("pipe");
    ASSERT_TRUE(other);
    window.click(other->x, other->y);
    EXPECT_EQ(shown.emitter_chosen(), "pipe");
    EXPECT_EQ(place(0), to(3));
    EXPECT_EQ(place(1), pipe);

    // Saving has it in, and the picture takes the pointer afterwards.
    shown.select("seal");
    window.frame();
    held();
    press(window, ImGuiKey_S);
    EXPECT_FALSE(on.pack.unsaved());
    EXPECT_EQ(place(0), to(4));
    settle(window);
    const auto at = shown.emitter_place("seal");
    ASSERT_TRUE(at);
    window.drag(*at, ImVec2(at->x + 40, at->y - 30));
    EXPECT_NE(place(0), to(4)) << "the picture takes no click";
    window.panels->undo();
    settle(window);
    EXPECT_EQ(place(0), to(4));

    // An undo takes back the move itself; reading again and closing keep it.
    held();
    window.panels->undo();
    EXPECT_EQ(place(0), to(4));
    settle(window);
    held();
    window.panels->reload();
    EXPECT_EQ(place(0), to(5));
    settle(window);
    window.panels->save();
    held();
    window.panels->close_asked();
    EXPECT_TRUE(on.pack.unsaved());
    EXPECT_TRUE(window.panels->open()) << "it closed without asking";
    EXPECT_EQ(place(0), to(6));
}

/// Where a ship may be put in the box shown on top with no other near: a point of it with nothing.
ImVec2 empty_place(panels_alone& window) {
    window.frame();
    const auto& view = window.panels->encounters()->layout();
    ImVec2 low(1e9f, 1e9f), high(-1e9f, -1e9f);
    for (int who = 0; who <= 3; ++who)
        if (const auto at = view.handle(grip::move, who)) {
            low = ImVec2(std::min(low.x, at->x), std::min(low.y, at->y));
            high = ImVec2(std::max(high.x, at->x), std::max(high.y, at->y));
        }
    return {low.x - 40, low.y - 30};
}

int undo_steps(studio::studio_session& on) {
    const auto done = on.pack.history();
    EXPECT_TRUE(done) << done.error().message;
    return done ? static_cast<int>(done->size()) : 0;
}

TEST(StudioLayout, EveryKindOfBoxHasTheSameControls) {
    auto on = laid_out("studio_layout_table", true);
    panels_alone window(on, 1600, 900);
    window.panels->open_encounter("layout");
    settle(window);
    auto& shown = *window.panels->encounters();
    auto& view = shown.layout();
    ImGuiIO& io = ImGui::GetIO();
    const auto undo = [&] {
        window.panels->undo();
        settle(window);
    };
    for (const auto kind : {box::grid, box::above, box::side, box::front, box::composed}) {
        SCOPED_TRACE(static_cast<int>(kind));
        view.show(0, kind);
        view.fit();
        settle(window);
        const auto was = laid(on);

        // A click chooses, with Shift it adds, and beside them all it chooses none.
        ImVec2 at = held(window, grip::move, 1);
        window.rest();
        window.click(at.x, at.y);
        EXPECT_EQ(view.chosen_all(), (std::set<int>{1}));
        io.AddKeyEvent(ImGuiMod_Shift, true);
        window.rest();
        at = held(window, grip::move, 3);
        window.click(at.x, at.y);
        io.AddKeyEvent(ImGuiMod_Shift, false);
        window.frame();
        EXPECT_EQ(view.chosen_all(), (std::set<int>{1, 3}));

        // A drag moves both as far.
        at = held(window, grip::move, 3);
        window.drag(at, ImVec2(at.x + 30, at.y - 6));
        auto now = laid(on);
        EXPECT_NE(place(now, 3), place(was, 3));
        for (std::size_t k = 0; k < 3; ++k)
            EXPECT_EQ(place(now, 3)[k] - place(was, 3)[k], place(now, 1)[k] - place(was, 1)[k]);
        EXPECT_EQ(place(now, 2), place(was, 2));
        undo();
        EXPECT_EQ(laid(on), was) << "a drag is one step";

        // With Shift it changes the height alone, in every box.
        at = held(window, grip::move, 3);
        io.AddKeyEvent(ImGuiMod_Shift, true);
        window.drag(at, ImVec2(at.x + 15, at.y - 30));
        io.AddKeyEvent(ImGuiMod_Shift, false);
        window.frame();
        now = laid(on);
        EXPECT_EQ(place(now, 3)[0], place(was, 3)[0]);
        EXPECT_EQ(place(now, 3)[1], place(was, 3)[1]);
        EXPECT_GT(place(now, 3)[2], place(was, 3)[2]);
        EXPECT_EQ(view.chosen_all(), (std::set<int>{1, 3})) << "a drag is no click";
        undo();

        // Escape lets go of a drag.
        at = held(window, grip::move, 3);
        window.rest();
        io.AddMousePosEvent(at.x, at.y);
        window.frame();
        io.AddMouseButtonEvent(0, true);
        window.frame();
        io.AddMousePosEvent(at.x + 40, at.y);
        window.frame();
        type_key(window, ImGuiKey_Escape);
        io.AddMouseButtonEvent(0, false);
        settle(window);
        EXPECT_EQ(laid(on), was);

        // The arrow keys move, as one change; Tab goes on to the next ship.
        at = held(window, grip::move, 2);
        window.rest();
        window.click(at.x, at.y);
        EXPECT_EQ(shown.chosen(), 2);
        type_key(window, ImGuiKey_RightArrow);
        type_key(window, ImGuiKey_RightArrow);
        type_key(window, ImGuiKey_PageUp);
        window.rest();
        window.rest();
        now = laid(on);
        EXPECT_EQ(place(now, 2)[0], place(was, 2)[0] + 20);
        EXPECT_EQ(place(now, 2)[2], place(was, 2)[2] + 10);
        undo();
        EXPECT_EQ(laid(on), was);
        type_key(window, ImGuiKey_Tab);
        EXPECT_EQ(shown.chosen(), 3);
        type_key(window, ImGuiKey_Escape);
        EXPECT_EQ(shown.chosen(), -1);

        // Double-click on nothing places a ship, under the pointer.
        view.fit();
        settle(window);
        at = empty_place(window);
        window.rest();
        window.click(at.x, at.y);
        window.click(at.x, at.y);
        settle(window);
        now = laid(on);
        ASSERT_EQ(now["ships"].size(), 4u);
        EXPECT_EQ(shown.chosen(), 4);
        if (kind != box::grid) {
            view.show(0, kind);
            window.frame();
        }
        undo();
        EXPECT_EQ(laid(on), was);

        // A drag over nothing chooses what is in its box, and Delete takes those out as one step.
        view.fit();
        settle(window);
        ImVec2 low(1e9f, 1e9f), high(-1e9f, -1e9f);
        for (int who = 1; who <= 3; ++who) {
            const auto one = held(window, grip::move, who);
            low = ImVec2(std::min(low.x, one.x), std::min(low.y, one.y));
            high = ImVec2(std::max(high.x, one.x), std::max(high.y, one.y));
        }
        window.drag(empty_place(window), ImVec2(high.x + 8, high.y + 8));
        for (const int who : {1, 2, 3})
            EXPECT_TRUE(view.chosen_all().contains(who)) << who;
        EXPECT_EQ(laid(on), was);
        type_key(window, ImGuiKey_Delete);
        settle(window);
        EXPECT_FALSE(laid(on).contains("ships") && !laid(on)["ships"].empty());
        undo();
        EXPECT_EQ(laid(on), was);
    }
}

TEST(StudioLayout, ComposedEditKeepsAShipAsFarFromTheCameraFromEachOfTheThreeViews) {
    auto on = laid_out("studio_layout_composed_edit", true);
    panels_alone window(on, 1600, 900);
    const auto set = studio::run_command(
        on, "encounter.set",
        {{"name", "layout"},
         {"values",
          {{"player", {{"place", {200, -300, 100}}, {"heading", 3000}, {"pitch", 1500}}}}}});
    ASSERT_TRUE(set) << set.error().message;
    window.panels->open_encounter("layout");
    auto& view = window.panels->encounters()->layout();
    view.show(1, box::composed);
    for (const auto from : {look_from::behind, look_from::cockpit, look_from::free}) {
        SCOPED_TRACE(static_cast<int>(from));
        view.look(from);
        if (from == look_from::free)
            view.look_freely({-6000, -2000, 5000}, {0, 5000, 0});
        view.fit();
        settle(window);
        const auto sight = view.sight();
        const auto deep = [&](const std::array<int, 3>& at) {
            return studio::layout::dot(studio::layout::vec3{static_cast<double>(at[0]),
                                                            static_cast<double>(at[1]),
                                                            static_cast<double>(at[2])} -
                                           sight.eye,
                                       sight.forward);
        };
        const auto was = place(laid(on), 2);
        const auto at = held(window, grip::move, 2, 1);
        window.drag(at, ImVec2(at.x + 50, at.y - 30));
        const auto now = place(laid(on), 2);
        EXPECT_NE(now, was);
        EXPECT_NEAR(deep(now), deep(was), 10);
        // It is where the pointer let it go.
        const auto then = held(window, grip::move, 2, 1);
        EXPECT_NEAR(then.x, at.x + 50, 2);
        EXPECT_NEAR(then.y, at.y - 30, 2);

        // The plane is held while your own ship, which carries the camera, is dragged.
        if (from != look_from::free) {
            const auto own = held(window, grip::move, 0, 1);
            window.drag(own, ImVec2(own.x + 40, own.y + 10));
            const auto after = held(window, grip::move, 0, 1);
            EXPECT_NEAR(after.x, own.x + 40, 2);
            EXPECT_NEAR(after.y, own.y + 10, 2);
            window.panels->undo();
        }
        window.panels->undo();
        settle(window);
        EXPECT_EQ(place(laid(on), 2), was);
    }
}

TEST(StudioLayout, LookingNeverChangesThePack) {
    auto on = laid_out("studio_layout_looking", true);
    panels_alone window(on, 1600, 900);
    window.panels->open_encounter("layout");
    settle(window);
    auto& view = window.panels->encounters()->layout();
    const auto was = laid(on);
    const int steps = undo_steps(on);
    ImGuiIO& io = ImGui::GetIO();
    for (const auto from : {look_from::behind, look_from::cockpit, look_from::free}) {
        view.look(from);
        settle(window);
        const auto sight = view.sight();
        const auto at = held(window, grip::move, 2, 2);
        const ImVec2 clear(at.x - 60, at.y + 60);
        window.drag(clear, ImVec2(clear.x + 50, clear.y + 20), 2);
        window.drag(clear, ImVec2(clear.x + 50, clear.y + 20), 1);
        window.drag(at, ImVec2(at.x + 50, at.y + 20)); // (a ship is not dragged in it)
        io.AddMousePosEvent(clear.x, clear.y);
        io.AddMouseWheelEvent(0, 2);
        settle(window);
        if (from == look_from::cockpit)
            EXPECT_NEAR(view.sight().eye.x, sight.eye.x, 1e-6) << "the seat is fixed";
        else
            EXPECT_GT(studio::layout::length(view.sight().eye - sight.eye), 100);
        type_key(window, ImGuiKey_Home);
        settle(window);
        if (from == look_from::behind) {
            EXPECT_LT(studio::layout::length(view.sight().eye - sight.eye), 1);
        }
    }
    for (int number = 0; number < 2; ++number)
        for (const auto kind : {box::grid, box::above, box::side, box::front, box::composed}) {
            view.show(number, kind);
            settle(window);
            const auto at = held(window, grip::move, 1, number);
            window.drag(ImVec2(at.x + 30, at.y + 40), ImVec2(at.x + 60, at.y + 60), 2);
            window.drag(ImVec2(at.x + 30, at.y + 40), ImVec2(at.x + 60, at.y + 60), 1);
            io.AddMouseWheelEvent(0, -1);
            settle(window);
        }
    // The game's own picture takes the place of the live one until it is asked for no more.
    EXPECT_TRUE(view.handle(grip::move, 2, 2));
    view.ask_still(true);
    settle(window);
    EXPECT_FALSE(view.handle(grip::move, 2, 2)) << window.panels->hint();
    view.ask_still(false);
    settle(window);
    EXPECT_TRUE(view.handle(grip::move, 2, 2));
    EXPECT_EQ(laid(on), was);
    EXPECT_EQ(undo_steps(on), steps);
}

/// The part of the window that differs between two pictures: its corners.
std::optional<std::array<int, 4>> differs(const starspeed::content::image& a,
                                          const starspeed::content::image& b,
                                          const studio::layout::sight& in) {
    std::optional<std::array<int, 4>> out;
    const double by = a.width / in.width;
    for (int y = static_cast<int>(in.top * by); y < static_cast<int>((in.top + in.high) * by); ++y)
        for (int x = static_cast<int>(in.left * by); x < static_cast<int>((in.left + in.wide) * by);
             ++x) {
            const auto at = static_cast<std::size_t>(y * a.width + x) * 4;
            if (std::equal(a.pixels.begin() + static_cast<std::ptrdiff_t>(at),
                           a.pixels.begin() + static_cast<std::ptrdiff_t>(at + 3),
                           b.pixels.begin() + static_cast<std::ptrdiff_t>(at)))
                continue;
            if (!out)
                out = {x, y, x, y};
            auto& o = *out;
            o = {std::min(o[0], x), std::min(o[1], y), std::max(o[2], x), std::max(o[3], y)};
        }
    return out;
}

TEST(StudioLayout, AMoveByTheKeysIsMadeBeforeAnythingElse) {
    auto on = laid_out("studio_layout_waits", true);
    panels_alone window(on, 1600, 900);
    window.panels->open_encounter("layout");
    settle(window);
    auto& view = window.panels->encounters()->layout();
    int x = place(laid(on), 2)[0];
    const auto now = [&] { return place(laid(on), 2)[0]; };
    const auto hold = [&] {
        view.fit();
        settle(window);
        const auto at = held(window, grip::move, 2);
        window.rest();
        window.click(at.x, at.y);
        type_key(window, ImGuiKey_RightArrow);
        ASSERT_EQ(now(), x) << "it was not held";
        x += 10;
    };
    // Any button, in an editing box and in the composed view.
    for (const int number : {0, 1, 2})
        for (const int button : {1, 2}) {
            SCOPED_TRACE(number * 10 + button);
            hold();
            const auto at = held(window, grip::move, 1, number);
            window.drag(ImVec2(at.x + 20, at.y + 30), ImVec2(at.x + 40, at.y + 40), button);
            EXPECT_EQ(now(), x);
            settle(window);
        }
    hold();
    type_key(window, ImGuiKey_F5);
    EXPECT_EQ(now(), x);
    settle(window);
    hold();
    press(window, ImGuiKey_S);
    EXPECT_EQ(now(), x);
    EXPECT_FALSE(on.pack.unsaved());
    hold();
    window.panels->undo();
    x -= 10;
    EXPECT_EQ(now(), x) << "the move was not the one undone";
    settle(window);
    window.panels->save();
    hold();
    window.panels->close_asked();
    EXPECT_EQ(now(), x);
    EXPECT_TRUE(window.panels->open()) << "it closed without asking";
}

TEST(StudioLayout, TheKeysLeaveTheShipsAloneWhileASunOrWorldIsChosen) {
    auto on = laid_out("studio_layout_body_keys");
    panels_alone window(on, 1600, 900);
    window.panels->open_encounter("layout");
    settle(window);
    auto& shown = *window.panels->encounters();
    const auto was = laid(on);
    const auto at = held(window, grip::move, 2);
    window.click(at.x, at.y);
    ASSERT_EQ(shown.chosen(), 2);
    shown.bodies().choose("sys.sun");
    window.frame();
    for (const auto key : {ImGuiKey_RightArrow, ImGuiKey_PageUp, ImGuiKey_Delete})
        type_key(window, key);
    window.rest();
    window.rest();
    EXPECT_EQ(laid(on), was);
    EXPECT_EQ(shown.bodies().chosen(), "sys.sun");
    // The same ship takes the inspector back.
    window.click(at.x, at.y);
    EXPECT_EQ(shown.chosen(), 2);
    EXPECT_EQ(shown.bodies().chosen(), "");
    shown.bodies().choose("sys.sun");
    window.frame();
    shown.select("ship:1");
    window.frame();
    EXPECT_EQ(shown.chosen(), 1);
    EXPECT_EQ(shown.bodies().chosen(), "");
}

TEST(StudioLayout, NoViewLooksFromFartherThanASceneHolds) {
    auto on = laid_out("studio_layout_far", true);
    panels_alone window(on, 1600, 900);
    window.panels->open_encounter("layout");
    settle(window);
    auto& view = window.panels->encounters()->layout();
    view.look(look_from::free);
    settle(window);
    ImGuiIO& io = ImGui::GetIO();
    const auto inside = [](const studio::layout::vec3& eye) {
        const double most = studio::farthest_look + 1.0;
        return std::abs(eye.x) <= most && std::abs(eye.y) <= most && std::abs(eye.z) <= most;
    };
    const auto wheel = [&](int number, float by) {
        const auto at = held(window, grip::move, 0, number);
        io.AddMousePosEvent(at.x + 5, at.y + 5);
        window.frame();
        for (int i = 0; i < 120; ++i) {
            io.AddMouseWheelEvent(0, by);
            window.frame();
        }
        settle(window);
    };
    wheel(0, -1);
    EXPECT_GT(view.camera().distance, 1000000);
    EXPECT_TRUE(inside(view.camera().eye()));
    wheel(2, -1);
    EXPECT_GT(studio::layout::length(view.sight().eye), 1000000);
    EXPECT_TRUE(inside(view.sight().eye));
    // Turned about there, and from behind too.
    const auto at = held(window, grip::move, 0);
    window.drag(ImVec2(at.x + 60, at.y + 60), ImVec2(at.x + 260, at.y + 90), 2);
    EXPECT_TRUE(inside(view.camera().eye()));
    view.look(look_from::behind);
    settle(window);
    wheel(2, -1);
    EXPECT_TRUE(inside(view.sight().eye));
    EXPECT_EQ(view.scene()->trouble(), "");
}

TEST(StudioLayout, AShipDraggedPastTheLimitIsRefusedAndStays) {
    auto on = laid_out("studio_layout_past", true);
    panels_alone window(on, 1600, 900);
    window.panels->open_encounter("layout");
    settle(window);
    window.panels->encounters()->layout().show(0, box::above);
    settle(window);
    const auto was = laid(on);
    ImGuiIO& io = ImGui::GetIO();
    auto at = held(window, grip::move, 1);
    io.AddMousePosEvent(at.x, at.y);
    window.frame();
    for (int i = 0; i < 60; ++i) {
        io.AddMouseWheelEvent(0, -1);
        window.frame();
    }
    settle(window);
    at = held(window, grip::move, 1);
    window.drag(at, ImVec2(at.x + 80, at.y));
    EXPECT_EQ(laid(on), was);
    EXPECT_NE(window.panels->hint().find("1000000"), std::string::npos) << window.panels->hint();
}

TEST(StudioLayout, ASlowPictureIsDrawnLessOftenWhileSomethingIsDragged) {
    auto on = laid_out("studio_layout_slow", true);
    panels_alone window(on, 1600, 900);
    window.panels->open_encounter("layout");
    settle(window);
    auto& view = window.panels->encounters()->layout();
    ImGuiIO& io = ImGui::GetIO();
    const auto drawn_in_a_drag = [&](double slow) {
        view.slow_from(slow);
        view.fit();
        settle(window);
        window.rest();
        const auto at = held(window, grip::move, 1);
        io.AddMousePosEvent(at.x, at.y);
        window.frame();
        io.AddMouseButtonEvent(0, true);
        window.frame();
        const int before = view.scene()->drawn(0);
        for (int i = 1; i <= 18; ++i) { // (three tenths of a second)
            io.AddMousePosEvent(at.x + 3.0f * static_cast<float>(i), at.y);
            window.frame();
        }
        const int drawn = view.scene()->drawn(0) - before;
        io.AddMouseButtonEvent(0, false);
        settle(window);
        window.panels->undo();
        settle(window);
        return drawn;
    };
    EXPECT_GE(drawn_in_a_drag(1e9), 12);
    const int few = drawn_in_a_drag(0);
    EXPECT_GE(few, 1);
    EXPECT_LE(few, 3);
}

TEST(StudioLayout, TheMarksOfTheComposedViewLieWhereThePictureDrawsTheShip) {
    int number = 0;
    // (The last time with no cockpit of its own, which has the plain view.)
    for (const char* pack :
         {"games/long_ebb", "packs/examples/small-flight", "packs/examples/small-flight"}) {
        SCOPED_TRACE(pack);
        const auto work = fresh("studio_layout_marks" + std::to_string(number));
        auto on = on_pack(work, pack, STARSPEED_LAUNCHER);
        if (number++ == 2) {
            fs::remove(work / "pack/layouts/cockpit.json");
        }
        const auto options = answer(on, "encounter.options");
        studio::layout_item own, ship;
        own.place = {100, -400, 50};
        own.heading = 2000;
        own.pitch = 700;
        own.size = options["player_size"].get<int>();
        for (const auto& one : options["species"])
            if (!one["kinds"].empty() && ship.species.empty()) {
                ship.species = one["species"].get<std::string>();
                ship.kind = one["kinds"][0]["kind"].get<std::string>();
                ship.size = one["kinds"][0]["size"].get<int>();
            }
        ASSERT_FALSE(ship.species.empty());
        const std::string system = options["systems"][0]["name"].get<std::string>();
        ship.place = {1700, 6000, 700};
        auto away = ship;
        away.place = {0, -300000, 0};
        studio::layout_view view(on.pack, nullptr, nullptr);
        for (const auto from : {look_from::behind, look_from::cockpit, look_from::free}) {
            SCOPED_TRACE(static_cast<int>(from));
            view.look(from);
            if (from == look_from::free)
                view.look_freely({-3000, 500, 2500}, {1500, 6000, 0});
            int chosen = -1;
            view.begin({own, away}, system, true, chosen);
            ASSERT_NE(view.scene(), nullptr) << view.trouble();
            const auto* picture = view.composed_picture();
            ASSERT_NE(picture, nullptr) << view.scene()->trouble();
            const auto without = *picture;
            view.begin({own, ship}, system, true, chosen);
            const auto with = *view.composed_picture();
            const auto sight = view.sight();
            const auto place = differs(with, without, sight);
            ASSERT_TRUE(place) << "the ship is not in the picture";
            const auto seen =
                studio::layout::see(sight, {1700, 6000, 700}, static_cast<double>(ship.size));
            const double by = with.width / sight.width;
            EXPECT_TRUE(seen.in);
            EXPECT_NEAR(((*place)[0] + (*place)[2]) / 2.0, seen.x * by, 14 * by);
            EXPECT_NEAR(((*place)[1] + (*place)[3]) / 2.0, seen.y * by, 14 * by);
        }
    }
}

TEST(StudioLayout, TheStudiosOwnBodiesAreNotOnTheCockpitsRadar) {
    auto on = laid_out("studio_layout_radar");
    auto scene = studio::layout_scene::open(on.pack, "Margin", {}, nullptr);
    ASSERT_TRUE(scene) << scene.error().message;
    studio::layout_shot shot;
    shot.ships.emplace_back();
    shot.cockpit = true;
    const auto* picture = (*scene)->picture(shot);
    ASSERT_NE(picture, nullptr);
    const auto was = *picture;
    shot.eye = {900, 2500, 0};
    shot.aim = {-1400, 1800, 0};
    picture = (*scene)->picture(shot);
    ASSERT_NE(picture, nullptr);
    EXPECT_EQ(picture->pixels, was.pixels);
    EXPECT_EQ((*scene)->drawn(), 2);
}

TEST(StudioLayout, AShipIsChosenInTheComposedViewAndOneOutsideItIsTold) {
    auto on = laid_out("studio_layout_choose", true);
    const auto behind = studio::run_command(
        on, "encounter.set_ship",
        {{"name", "layout"}, {"ship", 1}, {"values", {{"place", {0, -9000, 0}}}}});
    ASSERT_TRUE(behind) << behind.error().message;
    panels_alone window(on, 1600, 900);
    window.panels->open_encounter("layout");
    settle(window);
    auto& shown = *window.panels->encounters();
    const auto was = laid(on);
    auto at = held(window, grip::move, 2, 2);
    window.rest();
    window.click(at.x, at.y);
    EXPECT_EQ(shown.chosen(), 2);
    // (The arrow at the edge stands for the ship that is not in the picture.)
    at = held(window, grip::move, 1, 2);
    window.rest();
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, true);
    window.click(at.x, at.y);
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, false);
    window.frame();
    EXPECT_EQ(shown.layout().chosen_all(), (std::set<int>{1, 2}));
    EXPECT_EQ(laid(on), was);
}

TEST(StudioLayout, TheComposedViewIsTheOneLastUsed) {
    auto on = laid_out("studio_layout_last", true);
    const auto kept = fresh("studio_layout_last_kept");
    for (const auto expected : {look_from::behind, look_from::cockpit}) {
        panels_alone window(on);
        window.panels->start_size(100, 100, kept);
        window.panels->open_encounter("layout");
        settle(window);
        auto& view = window.panels->encounters()->layout();
        EXPECT_EQ(view.looking(), expected);
        const auto at = held(window, grip::move, 0);
        ImGui::GetIO().AddMousePosEvent(at.x, at.y);
        window.frame();
        if (expected == look_from::behind)
            type_key(window, ImGuiKey_C);
        EXPECT_EQ(view.looking(), look_from::cockpit);
    }
}

TEST(StudioLayout, WhatHasNoRoomBesideTheOthersGoesUnderTabsAndNothingIsCutOff) {
    auto on = laid_out("studio_layout_sizes", true);
    struct room {
        int width, height, size;
        bool beside;
        int boxes;
    };
    for (const auto& one : {room{1920, 1080, 75, true, 2}, room{1920, 1080, 100, true, 2},
                            room{1920, 1080, 125, true, 2}, room{1920, 1080, 150, true, 2},
                            room{1920, 1080, 200, true, 1}, room{1600, 900, 100, true, 2},
                            room{1600, 900, 150, true, 1}, room{1600, 900, 200, false, 0},
                            room{1280, 720, 100, true, 2}, room{1280, 720, 200, false, 0},
                            room{2560, 1440, 200, true, 2}}) {
        SCOPED_TRACE(std::to_string(one.width) + "x" + std::to_string(one.height) + " at " +
                     std::to_string(one.size));
        panels_alone window(on, one.width, one.height);
        window.panels->open_encounter("layout", "ship:1");
        settle(window);
        window.panels->choose_size(one.size);
        settle(window);
        EXPECT_EQ(window.panels->narrow(), !one.beside);
        if (one.beside) {
            EXPECT_EQ(window.panels->encounters()->layout().boxes_shown(), one.boxes);
        }
        auto& view = window.panels->encounters()->layout();
        for (const auto from : {look_from::behind, look_from::cockpit, look_from::free}) {
            view.look(from);
            view.show(0, box::composed);
            settle(window);
            EXPECT_EQ(cut_off(), "") << static_cast<int>(from);
        }
        // Back at the usual size both have the shares they had.
        window.panels->choose_size(100);
        settle(window);
        settle(window);
        EXPECT_EQ(cut_off(), "");
    }
}

/// Pictures of the views, saved where STARSPEED_STUDIO_STILLS names a folder.
TEST(StudioLayout, IsPicturedForApproval) {
    const char* const into = std::getenv("STARSPEED_STUDIO_STILLS");
    if (!into)
        GTEST_SKIP() << "STARSPEED_STUDIO_STILLS names no folder to save pictures into.";
    const fs::path out = into;
    auto on = laid_out("studio_layout_stills");
    panels_alone window(on, 1600, 900);
    window.paint();
    window.panels->open_encounter("layout", "ship:1");
    settle(window);
    auto& view = window.panels->encounters()->layout();
    window.save(out / "layout_1_from_behind.png");
    view.show(1, box::composed);
    view.look(look_from::cockpit);
    window.save(out / "layout_2_cockpit.png");
    view.ask_still(true);
    settle(window);
    window.save(out / "layout_2_as_the_game_draws_it.png");
    view.ask_still(false);
    view.look(look_from::free);
    window.save(out / "layout_3_free.png");
    window.panels->open_system("Harbour");
    auto& shown = *window.panels->systems();
    shown.show(studio::system_view::tab::bodies);
    settle(window);
    shown.layout().lock(false);
    shown.bodies().choose("sys.world");
    settle(window);
    window.save(out / "layout_4_a_systems_layout.png");
}

ImVec2 on_the_chart(panels_alone& window, const std::string& system, bool side = false) {
    settle(window);
    const auto at = window.panels->systems()->chart_place(system, side);
    EXPECT_TRUE(at) << system << " is not on the chart";
    return at.value_or(ImVec2(0, 0));
}

TEST(StudioSystemsWindow, ASystemIsDraggedOnTheChartAndTheSideViewGivesItsHeight) {
    auto on = laid_out("studio_systems_drag");
    panels_alone window(on);
    window.panels->open_system("Harbour");
    const json was = position_of(on, "Margin");
    const auto at = on_the_chart(window, "Margin");
    window.rest();
    window.click(at.x, at.y);
    EXPECT_EQ(window.panels->systems()->system(), "Margin");
    EXPECT_EQ(position_of(on, "Margin"), was) << "a click alone moved it";

    window.drag(at, ImVec2(at.x + 40, at.y + 25));
    const json moved = position_of(on, "Margin");
    EXPECT_GT(moved[0], was[0]);
    EXPECT_GT(moved[1], was[1]);
    EXPECT_EQ(moved[2], was[2]);
    const auto now = on_the_chart(window, "Margin");
    EXPECT_NEAR(now.x, at.x + 40, 4);
    EXPECT_NEAR(now.y, at.y + 25, 4);

    const auto side = on_the_chart(window, "Margin", true);
    window.drag(side, ImVec2(side.x + 30, side.y - 20));
    const json raised = position_of(on, "Margin");
    EXPECT_EQ(raised[0], moved[0]);
    EXPECT_EQ(raised[1], moved[1]);
    EXPECT_GT(raised[2], moved[2]);

    // Each was one step.
    window.panels->undo();
    settle(window);
    EXPECT_EQ(position_of(on, "Margin"), moved);
    window.panels->undo();
    settle(window);
    EXPECT_EQ(position_of(on, "Margin"), was);
    EXPECT_NEAR(on_the_chart(window, "Margin").x, at.x, 1);
}

TEST(StudioSystemsWindow, TheArrowKeysChooseASystemAndWithShiftMoveItAsOneChange) {
    auto on = laid_out("studio_systems_keys");
    panels_alone window(on);
    window.panels->open_system("Harbour");
    auto& shown = *window.panels->systems();
    const auto at = on_the_chart(window, "Harbour");
    window.rest();
    window.click(at.x, at.y);
    std::set<std::string> reached;
    for (const auto key : {ImGuiKey_RightArrow, ImGuiKey_DownArrow, ImGuiKey_LeftArrow,
                           ImGuiKey_UpArrow, ImGuiKey_RightArrow, ImGuiKey_RightArrow}) {
        type_key(window, key);
        reached.insert(shown.system());
    }
    EXPECT_GT(reached.size(), 2u);
    EXPECT_FALSE(answer(on, "system.show", {{"system", "Harbour"}}).empty());

    shown.open("Margin");
    settle(window);
    const json was = position_of(on, "Margin");
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, true);
    type_key(window, ImGuiKey_RightArrow);
    type_key(window, ImGuiKey_RightArrow);
    type_key(window, ImGuiKey_UpArrow);
    type_key(window, ImGuiKey_PageUp);
    EXPECT_EQ(position_of(on, "Margin"), was) << "it moved before Shift was let go";
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, false);
    settle(window);
    EXPECT_EQ(shown.system(), "Margin");
    EXPECT_EQ(position_of(on, "Margin"),
              (json{was[0].get<int>() + 2, was[1].get<int>() - 1, was[2].get<int>() + 1}));
    window.panels->undo();
    settle(window);
    EXPECT_EQ(position_of(on, "Margin"), was);
}

/// The price of `item` that is charged at `system`, and what its people charge elsewhere.
std::pair<json, json> charged(studio::studio_session& on, const std::string& system,
                              const std::string& item) {
    const json found = answer(on, "price.show", {{"system", system}});
    for (const auto& one : found["prices"])
        if (one["item"] == item)
            return {one["sells"]["here"], one["sells"]["people"]};
    return {};
}

TEST(StudioSystemsWindow, APriceIsChangedForAPeopleOrAtOneSystemAlone) {
    auto on = laid_out("studio_systems_goods");
    panels_alone window(on, 1600, 900);
    window.panels->open_system("Margin");
    auto& shown = *window.panels->systems();
    shown.show(system_tab::goods);
    settle(window);
    ASSERT_EQ(charged(on, "Margin", "fore_screen"), std::pair(json(6), json(6)));
    const auto press_price = [&](const std::string& people) {
        const auto at = shown.price_place(people, "fore_screen", true);
        ASSERT_TRUE(at);
        window.rest();
        window.click(at->x, at->y);
    };
    // At Margin alone: 1 more than elsewhere, which follows what the people charge.
    press_price("");
    type_key(window, ImGuiKey_KeypadAdd);
    settle(window);
    EXPECT_EQ(charged(on, "Margin", "fore_screen"), std::pair(json(7), json(6)));
    EXPECT_EQ(charged(on, "Lectern", "fore_screen"), std::pair(json(6), json(6)));
    press_price("vellid");
    type_key(window, ImGuiKey_KeypadAdd);
    type_key(window, ImGuiKey_KeypadAdd);
    settle(window);
    EXPECT_EQ(charged(on, "Margin", "fore_screen"), std::pair(json(9), json(8)));
    EXPECT_EQ(charged(on, "Lectern", "fore_screen"), std::pair(json(8), json(8)));
    // Delete takes away what is Margin's own.
    press_price("");
    type_key(window, ImGuiKey_Delete);
    settle(window);
    EXPECT_EQ(charged(on, "Margin", "fore_screen"), std::pair(json(8), json(8)));
    for (int i = 0; i < 4; ++i) {
        window.panels->undo();
        settle(window);
    }
    EXPECT_EQ(charged(on, "Margin", "fore_screen"), std::pair(json(6), json(6)));
    // Enter types a price.
    press_price("vellid");
    type_key(window, ImGuiKey_Enter);
    settle(window);
    ASSERT_TRUE(ImGui::GetIO().WantTextInput);
    press(window, ImGuiKey_A);
    ImGui::GetIO().AddInputCharactersUTF8("11");
    window.frame();
    type_key(window, ImGuiKey_Enter);
    settle(window);
    EXPECT_EQ(charged(on, "Margin", "fore_screen"), std::pair(json(11), json(11)));
}

namespace {

/// Whether the panel is the tab in front of those it is among.
bool tab_in_front(const char* name) {
    const auto* const panel = ImGui::FindWindowByName(studio::panel(name).c_str());
    return panel && panel->DockNode && panel->DockNode->TabBar &&
           panel->DockNode->TabBar->SelectedTabId == panel->TabId;
}

/// Gives the panel the keys, as a click in it does, and sees that it is in front.
void give_keys(panels_alone& window, const char* name) {
    ImGui::SetWindowFocus(studio::panel(name).c_str());
    settle(window);
    EXPECT_TRUE(tab_in_front(name)) << name;
}

} // namespace

TEST(StudioSystemsWindow, ASystemIsAddedNamedAnewTakenOutAndBroughtBack) {
    auto on = laid_out("studio_systems_add");
    panels_alone window(on, 1600, 900);
    window.panels->open_system("Harbour");
    auto& shown = *window.panels->systems();
    const auto margin = on_the_chart(window, "Margin");
    const auto listed = answer(on, "system.list")["systems"].size();
    window.rest();
    shown.place_new("Ebbgate", "Lectern");
    settle(window);
    window.click(margin.x + 60, margin.y + 40);
    settle(window);
    EXPECT_EQ(shown.system(), "Ebbgate");
    ASSERT_EQ(answer(on, "system.list")["systems"].size(), listed + 1);
    const auto put = on_the_chart(window, "Ebbgate");
    EXPECT_NEAR(put.x, margin.x + 60, 4);
    EXPECT_NEAR(put.y, margin.y + 40, 4);

    // Another name: what files call it stays.
    const auto form = studio::panel("system_inspector");
    const auto* const inspector = ImGui::FindWindowByName(form.c_str());
    ASSERT_NE(inspector, nullptr);
    ImGuiID field = inspector->ID;
    for (const char* part : {"1/Ebbgate", "Name", "##v"})
        field = ImHashStr(part, 0, field);
    ImGui::ActivateItemByID(field);
    settle(window);
    ASSERT_TRUE(ImGui::GetIO().WantTextInput);
    press(window, ImGuiKey_A);
    ImGui::GetIO().AddInputCharactersUTF8("Sluice");
    window.frame();
    type_key(window, ImGuiKey_Enter);
    settle(window);
    EXPECT_EQ(shown.system(), "Ebbgate");
    EXPECT_EQ(shown.shown_name(), "Sluice");

    // A script gives its number: it is taken out only once someone has read that line.
    const auto scenes = on.pack.dir() / "scripts/scenes.lua";
    const auto script = bytes_of(scenes);
    std::ofstream(scenes, std::ios::binary)
        << script << "\nlocal function there() return ss.system() == " << listed << " end\n";
    // (What mentions it, and then what changed, comes in front of the tab that has the keys.)
    give_keys(window, "system_changes");
    shown.ask_removal();
    settle(window);
    EXPECT_TRUE(tab_in_front("system_mentions"));
    const auto lines = studio::panel("system_mentions");
    const std::string take = studio::tr("systems.take_it_out", {"Sluice"});
    const auto retired = [&] {
        return answer(on, "system.show", {{"system", "Ebbgate"}}).contains("retired");
    };
    press_button(window, lines, take.c_str());
    settle(window);
    EXPECT_FALSE(retired());
    press_button(window, lines, studio::tr("systems.numbers_checked", {"Sluice"}).c_str());
    press_button(window, lines, take.c_str());
    settle(window);
    EXPECT_TRUE(retired()) << window.panels->hint();
    EXPECT_TRUE(tab_in_front("system_changes"));
    EXPECT_EQ(shown.shown_name(), "Sluice");
    press_button(window, form, studio::tr("systems.restore").c_str(), "1/Ebbgate");
    settle(window);
    EXPECT_FALSE(retired());
    // One undo for each: brought back, taken out, renamed, added.
    for (int i = 0; i < 4; ++i)
        window.panels->undo();
    settle(window);
    EXPECT_EQ(answer(on, "system.list")["systems"].size(), listed);
}

TEST(StudioSystemsWindow, TheGameIsNotStartedFromASystemAndTheButtonSaysWhy) {
    auto on = laid_out("studio_systems_play");
    panels_alone window(on);
    window.panels->open_system("Margin");
    settle(window);
    EXPECT_EQ(window.panels->why_not_played(), studio::tr("play.a_system"));
    window.panels->show_talk("orrow");
    settle(window);
    EXPECT_NE(window.panels->why_not_played(), studio::tr("play.a_system"));
}

TEST(StudioSystemsWindow, AMoveByTheKeysIsPutBeforeThePointerTakesHoldOfAnother) {
    for (const bool side : {false, true}) {
        SCOPED_TRACE(side ? "from the side" : "from above");
        auto on = laid_out("studio_systems_keys_and_pointer");
        panels_alone window(on);
        window.panels->open_system("Margin");
        auto& shown = *window.panels->systems();
        const auto at = on_the_chart(window, "Margin");
        window.rest();
        window.click(at.x, at.y);
        const json margin = position_of(on, "Margin"), anvil = position_of(on, "Anvil");
        window.rest();
        ImGuiIO& io = ImGui::GetIO();
        io.AddKeyEvent(ImGuiMod_Shift, true);
        type_key(window, ImGuiKey_RightArrow);
        type_key(window, ImGuiKey_RightArrow);
        const auto other = shown.chart_place("Anvil", side);
        ASSERT_TRUE(other);
        window.click(other->x, other->y);
        io.AddKeyEvent(ImGuiMod_Shift, false);
        settle(window);
        EXPECT_EQ(shown.system(), "Anvil");
        EXPECT_EQ(position_of(on, "Anvil"), anvil);
        EXPECT_EQ(position_of(on, "Margin"),
                  (json{margin[0].get<int>() + 2, margin[1], margin[2]}));
        // (One change, and no other.)
        window.panels->undo();
        settle(window);
        EXPECT_EQ(position_of(on, "Margin"), margin);
        EXPECT_EQ(position_of(on, "Anvil"), anvil);
    }
}

TEST(StudioSystemsWindow, AfterAnAddIsUndoneAnotherIsShownAsIfChosenAndNothingLooksLikeWhatIsGone) {
    auto on = laid_out("studio_systems_undone");
    panels_alone window(on, 1600, 900);
    window.panels->open_system("Harbour");
    auto& shown = *window.panels->systems();
    const auto margin = on_the_chart(window, "Margin");
    const auto listed = answer(on, "system.list")["systems"].size();
    const auto add = [&](const std::string& name, const std::string& like, float down) {
        window.rest();
        shown.place_new(name, like);
        settle(window);
        window.click(margin.x + 60, margin.y + down);
        settle(window);
        EXPECT_EQ(shown.system(), name) << window.panels->hint();
    };
    add("Ebbgate", "Lectern", 40);
    shown.show(system_tab::bodies);
    settle(window);
    shown.bodies().choose("sys.world");
    shown.layout().lock(false);
    window.panels->undo();
    settle(window);
    EXPECT_EQ(shown.system(), "Harbour");
    EXPECT_EQ(shown.bodies().chosen(), "");
    EXPECT_TRUE(shown.layout().locked());

    // What a new one was to look like is gone: the next looks like no other.
    add("Ebbgate", "Lectern", 40);
    shown.place_new("Sluice", "Ebbgate");
    settle(window);
    EXPECT_EQ(shown.new_like(), "Ebbgate");
    window.panels->undo();
    settle(window);
    EXPECT_EQ(shown.new_like(), "");
    window.click(margin.x + 60, margin.y + 40);
    settle(window);
    EXPECT_EQ(shown.system(), "Sluice") << window.panels->hint();
    EXPECT_EQ(answer(on, "system.list")["systems"].size(), listed + 1);

    // The same for one that is taken out.
    shown.place_new("Weir", "Sluice");
    settle(window);
    answer(on, "system.remove", {{"system", "Sluice"}, {"numbers_checked", true}});
    shown.read();
    EXPECT_EQ(shown.new_like(), "");
}

TEST(StudioSystemsWindow, PlusAndMinusLeaveAPriceOfASystemsOwnItsOwn) {
    auto on = laid_out("studio_systems_outright");
    answer(on, "price.adjust",
           {{"system", "Margin"}, {"item", "fore_screen"}, {"sells", 9}, {"outright", true}});
    panels_alone window(on, 1600, 900);
    window.panels->open_system("Margin");
    auto& shown = *window.panels->systems();
    shown.show(system_tab::goods);
    settle(window);
    const auto at = shown.price_place("", "fore_screen", true);
    ASSERT_TRUE(at);
    window.rest();
    window.click(at->x, at->y);
    type_key(window, ImGuiKey_KeypadAdd);
    type_key(window, ImGuiKey_KeypadAdd);
    type_key(window, ImGuiKey_KeypadSubtract);
    settle(window);
    EXPECT_EQ(charged(on, "Margin", "fore_screen"), std::pair(json(10), json(6)));
    // (It does not follow what the people charge.)
    answer(on, "price.set", {{"people", "vellid"}, {"item", "fore_screen"}, {"sells", 8}});
    EXPECT_EQ(charged(on, "Margin", "fore_screen"), std::pair(json(10), json(8)));
}

/// Pictures of the Systems workspace, saved where STARSPEED_STUDIO_STILLS names a folder.
TEST(StudioSystemsWindow, IsPicturedForApproval) {
    const char* const into = std::getenv("STARSPEED_STUDIO_STILLS");
    if (!into)
        GTEST_SKIP() << "STARSPEED_STUDIO_STILLS names no folder to save pictures into.";
    const fs::path out = into;
    auto on = laid_out("studio_systems_stills");
    panels_alone window(on, 1600, 900);
    window.paint();
    window.panels->open_system("Margin");
    auto& shown = *window.panels->systems();
    settle(window);
    window.save(out / "1_chart_and_form.png");
    ImGuiIO& io = ImGui::GetIO();
    const auto at = on_the_chart(window, "Margin");
    window.rest();
    io.AddMousePosEvent(at.x, at.y);
    window.frame();
    io.AddMouseButtonEvent(0, true);
    window.frame();
    for (int i = 1; i <= 8; ++i) {
        io.AddMousePosEvent(at.x + static_cast<float>(i) * 11, at.y + static_cast<float>(i) * 8);
        window.frame();
    }
    window.save(out / "2_a_system_being_dragged.png");
    io.AddMouseButtonEvent(0, false);
    settle(window);
    window.save(out / "3_what_the_move_changed.png");
    shown.place_new("Ebbgate", "Lectern");
    settle(window);
    io.AddMousePosEvent(at.x + 60, at.y - 60);
    window.frame();
    window.save(out / "4_placing_a_new_system.png");
    window.click(at.x + 60, at.y - 60);
    settle(window);
    window.save(out / "5_the_new_system.png");
    shown.open("Lowwater");
    shown.ask_removal();
    settle(window);
    window.save(out / "6_what_mentions_a_system.png");
    shown.open("Margin");
    shown.show(system_tab::goods);
    settle(window);
    const auto price = shown.price_place("", "fore_screen", true);
    ASSERT_TRUE(price);
    window.rest();
    window.click(price->x, price->y);
    type_key(window, ImGuiKey_KeypadAdd);
    settle(window);
    window.save(out / "7_goods_a_price_at_one_system.png");
    const auto people = shown.price_place("vellid", "fore_screen", true);
    ASSERT_TRUE(people);
    window.rest();
    window.click(people->x, people->y);
    window.save(out / "8_goods_a_peoples_price.png");
    shown.show(system_tab::bodies);
    settle(window);
    shown.bodies().choose("sys.world");
    shown.layout().lock(false);
    window.save(out / "9_sun_and_worlds.png");
}

// ---- the Ships workspace ------------------------------------------------------------------------

using ship_tab = studio::ship_view::tab;

json value_of(studio::studio_session& on, const std::string& people, const std::string& kind,
              const std::string& value) {
    return answer(on, "fleet.show", {{"people", people}})["ships"][kind][value];
}

json small_fleet(studio::studio_session& on, const std::string& people) {
    return answer(on, "fleet.show", {{"people", people}})["fleets"][0]["ships"];
}

/// How many changes are held that can be undone.
int steps_back(studio::studio_session& on) {
    int count = 0;
    while (studio::run_command(on, "undo", json::object()))
        ++count;
    return count;
}

/// Opens a people's small fleet seen from above, with the panel in front.
studio::ship_view& at_the_fleet(panels_alone& window, const std::string& ship) {
    window.panels->open_ships(ship);
    auto& shown = *window.panels->ships();
    shown.show(ship_tab::fleets);
    shown.layout().show(0, box::above);
    settle(window);
    EXPECT_TRUE(shown.showing_fleet());
    return shown;
}

ImVec2 ship_at(panels_alone& window, grip what, int who) {
    settle(window);
    const auto at = window.panels->ships()->layout().handle(what, who);
    EXPECT_TRUE(at) << "no handle for ship " << who;
    return at.value_or(ImVec2(0, 0));
}

TEST(StudioShipsWindow, AShipIsChosenInTheListWithTheArrowKeysAndInTheTable) {
    auto on = laid_out("studio_ships_choose");
    panels_alone window(on, 1600, 900);
    window.panels->open_ships("player");
    auto& shown = *window.panels->ships();
    settle(window);
    const auto row = shown.row_place("craft/gnat");
    ASSERT_TRUE(row);
    window.rest();
    window.click(row->x, row->y);
    EXPECT_EQ(shown.ship(), "craft/gnat");
    type_key(window, ImGuiKey_UpArrow);
    EXPECT_EQ(shown.ship(), "craft/maul");
    type_key(window, ImGuiKey_DownArrow);
    type_key(window, ImGuiKey_DownArrow);
    EXPECT_EQ(shown.ship(), "craft/hornet");

    shown.show(ship_tab::compare);
    settle(window);
    const auto compared = shown.row_place("orrow/spark", true);
    ASSERT_TRUE(compared);
    window.rest();
    window.click(compared->x, compared->y);
    EXPECT_EQ(shown.ship(), "orrow/spark");
    type_key(window, ImGuiKey_UpArrow);
    EXPECT_EQ(shown.ship(), "orrow/hammer");

    // A people without ships of its own is in the list, and has a reason in place of a form.
    window.panels->open_ships("player");
    settle(window);
    EXPECT_FALSE(shown.field_place("hull"));
    EXPECT_EQ(steps_back(on), 4); // (the encounter made for the test, and nothing else)
}

TEST(StudioShipsWindow, AValueDraggedInItsFieldIsOneChangeOfThatShipAlone) {
    auto on = laid_out("studio_ships_field");
    panels_alone window(on, 1600, 900);
    window.panels->open_ships("orrow/hammer");
    auto& shown = *window.panels->ships();
    settle(window);
    const json was = value_of(on, "orrow", "hammer", "hull");
    const json other = value_of(on, "orrow", "spark", "hull");
    const auto at = shown.field_place("hull");
    ASSERT_TRUE(at);
    window.rest();
    window.drag(*at, ImVec2(at->x + 40, at->y));
    settle(window);
    const json now = value_of(on, "orrow", "hammer", "hull");
    EXPECT_GT(now, was);
    EXPECT_EQ(value_of(on, "orrow", "spark", "hull"), other);
    window.panels->undo();
    settle(window);
    EXPECT_EQ(value_of(on, "orrow", "hammer", "hull"), was);
    EXPECT_EQ(shown.ship(), "orrow/hammer");
}

TEST(StudioShipsWindow, AShipsBehaviourAndItsValuesAreChangedInItsForm) {
    auto on = laid_out("studio_ships_behaviour");
    panels_alone window(on, 1600, 1400);
    window.panels->open_ships("sesh/skiff");
    auto& shown = *window.panels->ships();
    settle(window);
    const auto behaviour = [&] { return value_of(on, "sesh", "skiff", "behaviour"); };
    // A value dragged is one change.
    const auto at = shown.field_place("behaviour.circle_gap");
    ASSERT_TRUE(at);
    window.rest();
    window.drag(*at, ImVec2(at->x + 40, at->y));
    settle(window);
    EXPECT_GT(behaviour()["values"]["circle_gap"], 2600);
    window.panels->undo();
    settle(window);
    EXPECT_EQ(behaviour()["values"]["circle_gap"], 2600);
    // The list: the first of it is the hammer's, which a skiff can have too.
    const auto list = shown.field_place("behaviour");
    ASSERT_TRUE(list);
    window.rest();
    window.click(list->x, list->y);
    type_key(window, ImGuiKey_Escape);
    EXPECT_EQ(behaviour()["name"], "ebb.circle_and_dart");
    EXPECT_TRUE(shown.behave("ebb.charge_and_pass", 1));
    settle(window);
    EXPECT_EQ(behaviour()["name"], "ebb.charge_and_pass");
    EXPECT_TRUE(shown.field_place("behaviour.pass_gap"));
    EXPECT_FALSE(shown.field_place("behaviour.circle_gap"));
    EXPECT_TRUE(shown.set_behaviour_value("pass_gap", 900));
    EXPECT_TRUE(shown.set_behaviour_value("pass_gap", nullptr));
    EXPECT_EQ(behaviour()["values"]["pass_gap"], 1400);
    // One it cannot have is refused, and the ship stays as it was.
    EXPECT_FALSE(shown.behave("ebb.escort", 1));
    EXPECT_EQ(behaviour()["name"], "ebb.charge_and_pass");
}

void spill(const fs::path& path, const std::string& text) {
    std::ofstream(path, std::ios::binary | std::ios::trunc) << text;
}

TEST(StudioShipsWindow, ABehaviourFileThatCannotBeReadIsToldAndTheWindowGoesOn) {
    for (const std::string which : {"other", "circle_and_dart"}) {
        SCOPED_TRACE(which);
        auto on = laid_out("studio_ships_behaviour_wrong_" + which);
        spill(on.pack.dir() / ("scripts/behaviours/" + which + ".lua"), "this is not lua\n");
        // (A script that needs the file does not start. This one flies the ships itself.)
        spill(on.pack.dir() / "scripts/fights.lua",
              bytes_of(fs::path(STARSPEED_SOURCE_DIR) /
                       "tests/fixtures/fleet_scripts/long_ebb_fights.lua"));
        panels_alone window(on, 1600, 1400);
        window.panels->open_ships("sesh/skiff");
        auto& shown = *window.panels->ships();
        settle(window);
        EXPECT_NE(shown.behaviours_trouble().find("scripts/behaviours/" + which + ".lua"),
                  std::string::npos);
        // (The ship has no values to show only where they were in that file.)
        EXPECT_EQ(shown.field_place("behaviour.circle_gap").has_value(), which == "other");
        EXPECT_TRUE(shown.field_place("behaviour"));
        shown.show(ship_tab::fleets);
        settle(window);
        shown.open("sesh/skiff");
        EXPECT_TRUE(shown.set("hull", 1300));
        settle(window);
        EXPECT_EQ(value_of(on, "sesh", "skiff", "hull"), 1300);
    }
}

TEST(StudioShipsWindow, WhyAShipCannotHaveABehaviourIsToldInTheFormsOwnWords) {
    auto on = laid_out("studio_ships_behaviour_reasons");
    panels_alone window(on, 1600, 1400);
    const auto why = [&](const char* ship, const char* behaviour) {
        window.panels->open_ships(ship);
        settle(window);
        return window.panels->ships()->why_not(behaviour);
    };
    EXPECT_EQ(
        why("vellid/kite", "ebb.escort"),
        "\"Escort another ship\" needs engines, and the kite has none: its Top speed is 0. Set "
        "Top speed above 0 to choose this.");
    EXPECT_EQ(why("sesh/skiff", "ebb.escort"),
              "\"Escort another ship\" needs another kind of ship to go with, and the skiff is the "
              "only kind its people have.");
    EXPECT_EQ(why("orrow/hammer", "ebb.escort"),
              "With \"Escort another ship\" the hammer would follow a ship that follows it, so "
              "neither would lead. Give the other ship another behaviour first.");
    EXPECT_EQ(why("sesh/skiff", "ebb.charge_and_pass"), "");
}

TEST(StudioShipsWindow, TheDistancesOfABehaviourAreDrawnRoundThePlayersShip) {
    auto on = laid_out("studio_ships_rings");
    panels_alone window(on, 1600, 900);
    auto& shown = at_the_fleet(window, "sesh/skiff");
    const auto rings = [&] {
        settle(window);
        std::map<std::string, double> out;
        for (const auto& one : shown.layout().rings())
            out[one.label] = one.radius;
        return out;
    };
    // (Gaps as flown, at a pace of 200, and the radii of the two ships, 512 and 410.)
    const std::map<std::string, double> skiff{{"Fires from  gap 4800", 5722},
                                              {"Circles at  gap 5200", 6122},
                                              {"Breaks off at  gap 2800", 3722},
                                              {"Breaks off for certain at  gap 1800", 2722}};
    EXPECT_EQ(rings(), skiff);
    // The ship chosen in the fleet has its own.
    shown.open("orrow/spark");
    shown.show(ship_tab::fleets);
    EXPECT_EQ(rings().size(), 3u);
    shown.show_fleet(1);
    settle(window);
    shown.choose_in_fleet(1);
    EXPECT_TRUE(rings().contains("Stops charging at  gap 2800"));
    // Kites go by no distance.
    shown.open("vellid/kite");
    EXPECT_TRUE(rings().empty());
}

TEST(StudioShipsWindow, ABehaviourIsBuiltOfPhasesWithThePointer) {
    auto on = laid_out("studio_ships_phases");
    panels_alone window(on, 1600, 1800);
    window.panels->open_ships("sesh/skiff");
    auto& shown = *window.panels->ships();
    settle(window);
    const auto press_at = [&](const std::string& place) {
        const auto at = shown.field_place(place);
        ASSERT_TRUE(at) << place;
        window.rest();
        window.click(at->x, at->y);
        settle(window);
    };
    const auto built = [&] {
        const json all = answer(on, "behaviour.show", {{"behaviour", "built." + shown.built()}});
        return all["phases"];
    };
    press_at("behaviour.phases"); // the button in the ship's own form
    press_at("phase.new_for");
    EXPECT_EQ(shown.built(), "behaviour_of_the_skiff");
    EXPECT_EQ(value_of(on, "sesh", "skiff", "behaviour")["name"], "built.behaviour_of_the_skiff");
    ASSERT_EQ(built().size(), 3u);
    // A value dragged is one change.
    const auto speed = shown.field_place("phase.close_in.speed");
    ASSERT_TRUE(speed);
    window.rest();
    window.drag(*speed, ImVec2(speed->x - 40, speed->y));
    settle(window);
    EXPECT_LT(built()[0]["values"]["speed"], 100);
    window.panels->undo();
    settle(window);
    EXPECT_FALSE(built()[0].contains("values"));
    // So is the number of an end.
    const auto number = shown.field_place("phase.hold_off.end.1.value");
    ASSERT_TRUE(number);
    const json was = built()[1]["ends"][0]["value"];
    window.rest();
    window.drag(*number, ImVec2(number->x + 40, number->y));
    settle(window);
    EXPECT_GT(built()[1]["ends"][0]["value"], was);
    press_at("phase.hold_off.add_end");
    EXPECT_EQ(built()[1]["ends"].size(), 2u);
    press_at("phase.hold_off.end.2.drop");
    EXPECT_EQ(built()[1]["ends"].size(), 1u);
    press_at("phase.close_in.phases.later");
    EXPECT_EQ(built()[0]["name"], "hold_off");
    press_at("phase.close_in.phases.take_out");
    EXPECT_EQ(built().size(), 2u);
    EXPECT_TRUE(shown.change_built("behaviour.add_phase", {{"do", "run"}}));
    settle(window);
    EXPECT_TRUE(shown.field_place("phase.run.do"));
    // What a command refuses changes nothing.
    EXPECT_FALSE(
        shown.change_built("behaviour.set_phase", {{"phase", "run"}, {"name", "hold_off"}}));
    // The gaps of its phases are drawn round the player's ship.
    shown.show(ship_tab::fleets);
    settle(window);
    EXPECT_TRUE(std::ranges::any_of(shown.layout().rings(), [](const auto& one) {
        return one.label.starts_with("Hold off: Holds off at");
    }));
    while (shown.built() != "")
        window.panels->undo(), settle(window);
    EXPECT_EQ(value_of(on, "sesh", "skiff", "behaviour")["name"], "ebb.circle_and_dart");
}

TEST(StudioShipsWindow, WhatIsBeingTypedNeverLandsOnAnotherShip) {
    for (const std::string way : {"click", "open", "undo"}) {
        SCOPED_TRACE(way);
        auto on = laid_out("studio_ships_typed_" + way);
        answer(on, "fleet.set",
               {{"people", "orrow"}, {"kind", "hammer"}, {"values", {{"mass", 3000}}}});
        panels_alone window(on, 1600, 900);
        window.panels->open_ships("orrow/hammer");
        auto& shown = *window.panels->ships();
        settle(window);
        const json hammer = value_of(on, "orrow", "hammer", "hull");
        const json spark = value_of(on, "orrow", "spark", "hull");
        const auto at = shown.field_place("hull");
        ASSERT_TRUE(at);
        // Ctrl and a click: the number is typed.
        window.rest();
        ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, true);
        window.click(at->x, at->y);
        ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, false);
        window.frame();
        ASSERT_TRUE(ImGui::GetIO().WantTextInput);
        press(window, ImGuiKey_A);
        ImGui::GetIO().AddInputCharactersUTF8("1234");
        window.frame();
        window.frame();
        if (way == "click") {
            const auto row = shown.row_place("orrow/spark");
            ASSERT_TRUE(row);
            window.rest();
            window.click(row->x, row->y);
        } else if (way == "open") {
            window.panels->open_ships("orrow/spark");
        } else {
            window.panels->undo();
        }
        settle(window);
        EXPECT_EQ(value_of(on, "orrow", "spark", "hull"), spark);
        if (way == "click") {
            // (Left by a click elsewhere, what was typed is taken for its own ship.)
            EXPECT_EQ(shown.ship(), "orrow/spark");
            EXPECT_EQ(value_of(on, "orrow", "hammer", "hull"), 1234);
        } else {
            EXPECT_EQ(value_of(on, "orrow", "hammer", "hull"), hammer);
        }
    }
}

TEST(StudioShipsWindow, AShipOfAFleetIsDraggedTurnedAddedAndTakenOut) {
    auto on = laid_out("studio_ships_fleet");
    panels_alone window(on, 1600, 900);
    auto& shown = at_the_fleet(window, "orrow/spark");
    const json was = small_fleet(on, "orrow");
    ASSERT_EQ(was.size(), 2u);
    auto at = ship_at(window, grip::move, 1);
    window.rest();
    window.drag(at, ImVec2(at.x + 30, at.y + 12));
    json now = small_fleet(on, "orrow");
    EXPECT_GT(now[0]["place"][0], was[0]["place"][0]);
    EXPECT_LT(now[0]["place"][1], was[0]["place"][1]);
    EXPECT_EQ(now[0]["place"][2], was[0]["place"][2]);
    EXPECT_EQ(now[1], was[1]);
    EXPECT_EQ(shown.in_fleet(), 1);
    // (It is put where the pointer let go of it: the places shown are those flown.)
    const auto there = ship_at(window, grip::move, 1);
    EXPECT_NEAR(there.x, at.x + 30, 3);
    EXPECT_NEAR(there.y, at.y + 12, 3);
    window.panels->undo();
    settle(window);
    EXPECT_EQ(small_fleet(on, "orrow"), was);

    // The player's ship is what places are measured from, and takes no hold.
    shown.layout().fit();
    settle(window);
    const auto own = ship_at(window, grip::move, 0);
    window.drag(own, ImVec2(own.x + 40, own.y + 10));
    EXPECT_FALSE(shown.layout().handle(grip::heading, 0));
    EXPECT_EQ(small_fleet(on, "orrow"), was);

    // Turned by the end of its line, and one more by a double click on an empty place.
    at = ship_at(window, grip::move, 1);
    window.rest();
    window.click(at.x, at.y);
    const auto knob = ship_at(window, grip::heading, 1);
    window.drag(knob, ImVec2(at.x + 60, at.y));
    now = small_fleet(on, "orrow");
    EXPECT_NEAR(now[0]["heading"].get<int>(), 16384, 400) << "to starboard";
    EXPECT_EQ(now[0]["place"], was[0]["place"]);
    window.panels->undo();
    settle(window);
    const auto first = ship_at(window, grip::move, 1);
    window.rest();
    window.click(first.x + 40, first.y + 60);
    window.click(first.x + 40, first.y + 60);
    settle(window);
    now = small_fleet(on, "orrow");
    ASSERT_EQ(now.size(), 3u);
    EXPECT_EQ(now[2]["kind"], "spark") << "it is one like the ship shown";
    EXPECT_EQ(shown.in_fleet(), 3);
    const auto added = ship_at(window, grip::move, 3);
    EXPECT_NEAR(added.x, first.x + 40, 3);
    EXPECT_NEAR(added.y, first.y + 60, 3);
    window.panels->undo();
    settle(window);
    EXPECT_EQ(small_fleet(on, "orrow"), was);

    // Taken out by a key, down to the last.
    shown.choose_in_fleet(2);
    window.rest();
    at = ship_at(window, grip::move, 2);
    window.click(at.x, at.y);
    type_key(window, ImGuiKey_Delete);
    settle(window);
    EXPECT_EQ(small_fleet(on, "orrow").size(), 1u);
    at = ship_at(window, grip::move, 1);
    window.rest();
    window.click(at.x, at.y);
    type_key(window, ImGuiKey_Delete);
    settle(window);
    EXPECT_EQ(small_fleet(on, "orrow").size(), 1u);
    EXPECT_NE(window.panels->hint().find("at least one ship"), std::string::npos);
    window.panels->undo();
    settle(window);
    EXPECT_EQ(small_fleet(on, "orrow"), was);
}

TEST(StudioShipsWindow, ArrowKeysMoveAShipAsOneChangePutBeforeThePointerTakesAnother) {
    auto on = laid_out("studio_ships_keys");
    panels_alone window(on, 1600, 900);
    auto& shown = at_the_fleet(window, "orrow/spark");
    const json was = small_fleet(on, "orrow");
    const auto first = ship_at(window, grip::move, 1);
    window.rest();
    window.click(first.x, first.y);
    EXPECT_EQ(shown.in_fleet(), 1);
    ImGuiIO& io = ImGui::GetIO();
    io.AddKeyEvent(ImGuiMod_Shift, true);
    type_key(window, ImGuiKey_RightArrow);
    type_key(window, ImGuiKey_RightArrow);
    EXPECT_EQ(small_fleet(on, "orrow"), was) << "it moved before Shift was let go";
    const auto second = shown.layout().handle(grip::move, 2);
    ASSERT_TRUE(second);
    window.click(second->x, second->y);
    io.AddKeyEvent(ImGuiMod_Shift, false);
    settle(window);
    json now = small_fleet(on, "orrow");
    EXPECT_EQ(now[0]["place_as_flown"][0].get<int>(), was[0]["place_as_flown"][0].get<int>() + 200);
    EXPECT_EQ(now[1], was[1]);
    window.panels->undo();
    settle(window);
    EXPECT_EQ(small_fleet(on, "orrow"), was);

    // Escape gives a move up, and so does an undo in its midst.
    const auto back = ship_at(window, grip::move, 1);
    window.rest();
    window.click(back.x, back.y);
    io.AddKeyEvent(ImGuiMod_Shift, true);
    type_key(window, ImGuiKey_PageUp);
    type_key(window, ImGuiKey_Escape);
    io.AddKeyEvent(ImGuiMod_Shift, false);
    settle(window);
    EXPECT_EQ(small_fleet(on, "orrow"), was);

    // Another people chosen in the list ends the move for the ship it was of.
    const json kites = small_fleet(on, "vellid");
    io.AddKeyEvent(ImGuiMod_Shift, true);
    type_key(window, ImGuiKey_RightArrow);
    const auto row = shown.row_place("vellid/kite");
    ASSERT_TRUE(row);
    window.click(row->x, row->y);
    io.AddKeyEvent(ImGuiMod_Shift, false);
    settle(window);
    EXPECT_EQ(shown.ship(), "vellid/kite");
    EXPECT_EQ(small_fleet(on, "vellid"), kites);
    now = small_fleet(on, "orrow");
    EXPECT_EQ(now[0]["place_as_flown"][0].get<int>(), was[0]["place_as_flown"][0].get<int>() + 100);
}

TEST(StudioShipsWindow, AFleetIsLookedAtFromYourSeatAndFromAnyAngleAndKeepsWithinTheLimit) {
    auto on = laid_out("studio_ships_views");
    panels_alone window(on, 1600, 900);
    auto& shown = at_the_fleet(window, "orrow/spark");
    auto& view = shown.layout();
    const json was = small_fleet(on, "orrow");
    view.show(0, box::grid);
    settle(window);
    EXPECT_TRUE(view.handle(grip::move, 0));
    view.look_from_seat(0);
    settle(window);
    EXPECT_LT(studio::layout::length(view.camera().eye()), 2000);
    EXPECT_GT(view.camera().forward().y, .99);
    EXPECT_FALSE(view.handle(grip::move, 0)) << "your own ship is in its own way";
    const auto ahead = ship_at(window, grip::move, 1);
    window.drag(ImVec2(ahead.x + 70, ahead.y + 60), ImVec2(ahead.x + 100, ahead.y + 90), 2);
    EXPECT_LT(view.camera().forward().y, .999);

    // Any angle is flat, and is turned like the others.
    view.show(0, box::composed);
    settle(window);
    ASSERT_EQ(view.shows(0), box::composed);
    const auto before = ship_at(window, grip::move, 1);
    window.drag(ImVec2(before.x + 70, before.y + 60), ImVec2(before.x + 170, before.y + 60), 2);
    const auto after = ship_at(window, grip::move, 1);
    EXPECT_GT(std::hypot(after.x - before.x, after.y - before.y), 5);
    EXPECT_EQ(small_fleet(on, "orrow"), was);
    window.drag(after, ImVec2(after.x + 30, after.y));
    EXPECT_NE(small_fleet(on, "orrow")[0]["place"], was[0]["place"]);
    window.panels->undo();
    settle(window);
    EXPECT_EQ(small_fleet(on, "orrow"), was);

    // Past the limit it is refused, and not put at the edge.
    view.show(0, box::above);
    settle(window);
    auto at = ship_at(window, grip::move, 1);
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(at.x, at.y);
    window.frame();
    for (int i = 0; i < 60; ++i) {
        io.AddMouseWheelEvent(0, -1);
        window.frame();
    }
    at = ship_at(window, grip::move, 1);
    window.drag(at, ImVec2(at.x + 80, at.y));
    EXPECT_EQ(small_fleet(on, "orrow"), was);
    EXPECT_NE(window.panels->hint().find("at most 1000000"), std::string::npos)
        << window.panels->hint();

    // A move by the keys is kept by a middle click, by reading again and by closing.
    view.fit();
    at = ship_at(window, grip::move, 1);
    window.rest();
    window.click(at.x, at.y);
    const int x = was[0]["place_as_flown"][0].get<int>();
    const auto now = [&] { return small_fleet(on, "orrow")[0]["place_as_flown"][0].get<int>(); };
    type_key(window, ImGuiKey_RightArrow);
    window.drag(ImVec2(at.x + 60, at.y + 60), ImVec2(at.x + 80, at.y + 60), 2);
    EXPECT_EQ(now(), x + 10);
    type_key(window, ImGuiKey_RightArrow);
    window.panels->reload();
    EXPECT_EQ(now(), x + 20);
    settle(window);
    window.panels->save();
    at = ship_at(window, grip::move, 1);
    window.click(at.x, at.y);
    type_key(window, ImGuiKey_RightArrow);
    window.panels->close_asked();
    EXPECT_EQ(now(), x + 30);
    EXPECT_TRUE(window.panels->open()) << "it closed without asking";
}

/// Changes a file of the pack on disk, as another program would.
void change_outside(studio::studio_session& on, const std::string& file, const std::string& from,
                    const std::string& to) {
    auto text = bytes_of(on.pack.dir() / file);
    const auto at = text.find(from);
    ASSERT_NE(at, std::string::npos) << from;
    std::ofstream(on.pack.dir() / file, std::ios::binary) << text.replace(at, from.size(), to);
}

TEST(StudioShipsWindow, WhatSomethingElseChangedIsNotWrittenOverByAWholeListReadBefore) {
    auto on = on_pack(fresh("studio_ships_outside"), "games/long_ebb", STARSPEED_LAUNCHER);
    panels_alone window(on, 1600, 900);
    auto& shown = at_the_fleet(window, "orrow/spark");
    const json was = small_fleet(on, "orrow");
    const auto at = ship_at(window, grip::move, 1);
    window.rest();
    window.click(at.x, at.y);
    // The other ship of the fleet is moved in the file, and then the first one here.
    change_outside(on, "rules/fleet_ships.json", "[2600, 7000, -750]", "[2700, 7100, -700]");
    ImGuiIO& io = ImGui::GetIO();
    io.AddKeyEvent(ImGuiMod_Shift, true);
    type_key(window, ImGuiKey_RightArrow);
    io.AddKeyEvent(ImGuiMod_Shift, false);
    window.rest();
    window.rest(); // (the keys are put once they rest)
    settle(window);
    json now = small_fleet(on, "orrow");
    EXPECT_EQ(now[0], was[0]);
    EXPECT_EQ(now[1]["place"], json({2700, 7100, -700}));
    EXPECT_FALSE(on.pack.unsaved()) << "nothing is written";
    EXPECT_NE(window.panels->hint().find("something else changed"), std::string::npos)
        << window.panels->hint();
    // (It is shown as it is now, and the change can be made again.)
    const auto again = ship_at(window, grip::move, 1);
    window.rest();
    window.drag(again, ImVec2(again.x + 30, again.y));
    now = small_fleet(on, "orrow");
    EXPECT_GT(now[0]["place"][0], was[0]["place"][0]);
    EXPECT_EQ(now[1]["place"], json({2700, 7100, -700}));

    // The same for the sockets of a bay.
    const auto fitted = [&](std::size_t socket) {
        const json ship = answer(on, "ship.show");
        for (const auto& bay : ship["bays"])
            if (bay["bay"] == "power")
                return bay["sockets"][socket]["new_ship"];
        return json();
    };
    window.panels->open_ships("player");
    settle(window);
    ASSERT_TRUE(fitted(2).is_null());
    ASSERT_TRUE(fitted(3).is_null());
    const auto ship = json::parse(bytes_of(on.pack.dir() / "rules/ship.json"));
    auto other = ship;
    other["new_ship"]["fitted"]["power"] = {"cell_stack", "cell_stack", "cell_stack", nullptr};
    std::ofstream(on.pack.dir() / "rules/ship.json") << other.dump(1);
    EXPECT_FALSE(shown.fit("power", 3, "cell_stack"));
    EXPECT_NE(window.panels->hint().find("something else changed"), std::string::npos);
    EXPECT_EQ(fitted(2), "cell_stack");
    EXPECT_TRUE(fitted(3).is_null());
    EXPECT_TRUE(shown.fit("power", 3, "cell_stack")) << window.panels->hint();
    EXPECT_EQ(fitted(2), "cell_stack");
    EXPECT_EQ(fitted(3), "cell_stack");
}

TEST(StudioShipsWindow, TheShipChosenInAFleetIsLetGoWhereAnUndoMakesItAnotherFleet) {
    auto on = laid_out("studio_ships_chosen");
    panels_alone window(on, 1600, 900);
    auto& shown = at_the_fleet(window, "orrow/spark");
    shown.choose_in_fleet(1);
    settle(window);
    const auto at = ship_at(window, grip::move, 1);
    window.rest();
    window.click(at.x, at.y);
    type_key(window, ImGuiKey_Delete);
    settle(window);
    ASSERT_EQ(small_fleet(on, "orrow").size(), 1u);
    // (The first is what was the second.)
    shown.choose_in_fleet(1);
    settle(window);
    window.panels->undo();
    settle(window);
    EXPECT_EQ(shown.in_fleet(), -1) << "after the undo";
    shown.choose_in_fleet(1);
    window.panels->redo();
    settle(window);
    EXPECT_EQ(shown.in_fleet(), -1) << "after the redo";
    // The pack read again with the same fleet keeps the choice, and with another lets it go.
    shown.choose_in_fleet(1);
    window.panels->reload();
    settle(window);
    EXPECT_EQ(shown.in_fleet(), 1);
    window.panels->undo();
    settle(window);
    shown.choose_in_fleet(1);
    answer(on, "fleet.set_ships",
           {{"people", "orrow"},
            {"size", "small"},
            {"ships", {{{"kind", "spark"}, {"place", {0, 8000, 0}}}}}});
    window.panels->reload();
    settle(window);
    EXPECT_EQ(shown.in_fleet(), -1) << "after a reload";
}

TEST(StudioShipsWindow, WhatChangedComesInFrontOfTheTabThatHasTheKeys) {
    auto on = laid_out("studio_ships_tabs");
    panels_alone window(on, 1600, 900);
    window.panels->open_ships("player");
    auto& shown = *window.panels->ships();
    settle(window);
    give_keys(window, "try_fight");
    ASSERT_TRUE(shown.set("player_mass", 600));
    settle(window);
    EXPECT_TRUE(tab_in_front("ship_changes"));
}

TEST(StudioShipsWindow, AChangeThatBreaksSavedGamesIsAskedAboutFirst) {
    auto on = laid_out("studio_ships_saves");
    panels_alone window(on, 1600, 900);
    window.panels->open_ships("player");
    auto& shown = *window.panels->ships();
    settle(window);
    EXPECT_TRUE(shown.set("player_mass", 600));
    EXPECT_FALSE(shown.asking());
    EXPECT_FALSE(shown.set("player_mass", 600)) << "the same value is no change";
    settle(window);
    EXPECT_FALSE(shown.set("player_mass", -5));
    EXPECT_FALSE(shown.asking()) << "a value the game does not take is refused, not asked about";
    EXPECT_FALSE(window.panels->hint().empty());

    // (No value of the form does so in this pack, so another of the ship's file is given.)
    const json args{{"file", "rules/ship.json"}, {"at", "refit_saved_ships"}, {"value", false}};
    const auto refits = [&] {
        return json::parse(on.pack.read("rules/ship.json")->value())["refit_saved_ships"];
    };
    EXPECT_FALSE(shown.change("data.set", args));
    settle(window);
    EXPECT_TRUE(shown.asking());
    EXPECT_EQ(refits(), true);
    type_key(window, ImGuiKey_Escape);
    settle(window);
    EXPECT_FALSE(shown.asking());
    EXPECT_EQ(refits(), true);
    EXPECT_FALSE(shown.change("data.set", args));
    settle(window);
    shown.answer(true);
    settle(window);
    EXPECT_FALSE(shown.asking());
    EXPECT_EQ(refits(), false);

    // (An undo in its midst takes the question away.)
    window.panels->undo();
    EXPECT_FALSE(shown.change("data.set", args));
    EXPECT_TRUE(shown.asking());
    window.panels->undo();
    settle(window);
    EXPECT_FALSE(shown.asking());
}

#ifndef _WIN32
TEST(StudioShipsWindow, TryAFightStartsTheGameOnACopyWithTheChangesHeld) {
    // (In the game's place, a script that keeps the copy's file and what it is started with, and
    // stays until it is told to go.)
    const auto work = fresh("studio_ships_try");
    const auto game = work / "game", told = work / "told", go = work / "go";
    std::ofstream(game) << "#!/bin/sh\ncp \"$2/rules/fleet_ships.json\" '" << work.string()
                        << "/seen.json'\nprintf '%s\\n' \"$@\" > '" << told.string()
                        << ".part'\nmv '" << told.string() << ".part' '" << told.string()
                        << "'\nwhile [ ! -e '" << go.string() << "' ]; do sleep 0.02; done\n";
    fs::permissions(game, fs::perms::owner_all);
    auto on = on_pack(work, "games/long_ebb", game);
    on.stays = true; // (as the window's own session does)
    panels_alone window(on, 1600, 900);
    window.panels->open_ships("orrow/hammer");
    auto& shown = *window.panels->ships();
    settle(window);
    ASSERT_TRUE(shown.set("hull", 1234)) << window.panels->hint();
    settle(window);
    EXPECT_EQ(window.panels->why_not_played(), "") << "changes held need not be saved";
    shown.choose_fight("orrow", 2);
    const auto& [from, to] = window.panels->play_button();
    window.rest();
    window.click((from.x + to.x) / 2, (from.y + to.y) / 2);
    const auto until = [&](const auto& holds) {
        for (int i = 0; i < 500 && !holds(); ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        return holds();
    };
    ASSERT_TRUE(until([&] { return fs::exists(told); })) << window.panels->hint();
    std::vector<std::string> args;
    std::ifstream in(told);
    for (std::string line; std::getline(in, line);)
        args.push_back(line);
    ASSERT_GE(args.size(), 4u);
    EXPECT_EQ(args[0], "--data");
    EXPECT_NE(args[1], on.pack.dir().string());
    EXPECT_EQ(args[2], "--fight");
    EXPECT_TRUE(args[3].ends_with(":1")) << args[3];
    EXPECT_EQ(
        json::parse(bytes_of(work / "seen.json"))["peoples"]["orrow"]["ships"]["hammer"]["hull"],
        1234);
    // (The pack itself is as it was: nothing was saved.)
    EXPECT_NE(bytes_of(on.pack.dir() / "rules/fleet_ships.json"), bytes_of(work / "seen.json"));

    // One at a time, which the button says.
    settle(window);
    EXPECT_NE(window.panels->why_not_played().find("still open"), std::string::npos);
    std::ofstream(go) << "go";
    EXPECT_TRUE(until([&] { return window.panels->why_not_played().empty(); }));
    EXPECT_FALSE(fs::exists(args[1])) << "the copy is left behind";
}
#endif

/// Pictures of how a ship behaves, saved where STARSPEED_STUDIO_STILLS names a folder.
TEST(StudioShipsWindow, BehavioursArePicturedForApproval) {
    const char* const into = std::getenv("STARSPEED_STUDIO_STILLS");
    if (!into)
        GTEST_SKIP() << "STARSPEED_STUDIO_STILLS names no folder to save pictures into.";
    const fs::path out = into;
    auto on = laid_out("studio_behaviour_stills");
    panels_alone window(on, 1600, 1400);
    window.paint();
    window.panels->open_ships("sesh/skiff");
    auto& shown = *window.panels->ships();
    settle(window);
    window.save(out / "1_how_a_ship_behaves.png");
    shown.open("vellid/kite");
    settle(window);
    const auto list = shown.field_place("behaviour");
    ASSERT_TRUE(list);
    window.rest();
    window.click(list->x, list->y);
    settle(window);
    ImGui::GetIO().AddMousePosEvent(list->x, list->y + 60);
    settle(window);
    window.save(out / "2_choosing_with_the_reasons.png");
    type_key(window, ImGuiKey_Escape);
    shown.open("sesh/skiff");
    settle(window);
    shown.set_behaviour_value("break_gap", 3000);
    settle(window);
    window.save(out / "3_values_that_do_not_go_together.png");
    window.panels->undo();
    settle(window);
    shown.behave("ebb.charge_and_pass", 1);
    settle(window);
    window.save(out / "4_another_behaviour.png");
    window.panels->undo();
    shown.show(ship_tab::fleets);
    settle(window);
    window.save(out / "5_its_distances_round_your_ship.png");
    spill(on.pack.dir() / "scripts/behaviours/other.lua", "this is not lua\n");
    window.panels->ships()->show(ship_tab::model);
    window.panels->open_ships("orrow/spark");
    shown.set_behaviour_value("clear_gap", 5000);
    settle(window);
    window.save(out / "6_a_file_that_cannot_be_read.png");
}

/// The Ships workspace with how fights feel in front, and only what `words` find in it.
studio::ship_view& at_the_feel(panels_alone& window, const std::string& words) {
    window.panels->open_ships("player");
    auto& shown = *window.panels->ships();
    shown.show(ship_tab::feel);
    shown.feel().look_for(words);
    settle(window);
    return shown;
}

json number_of(studio::studio_session& on, const std::string& group, const std::string& name) {
    return answer(on, "fight.show", {{"group", group}})["values"][name]["value"];
}

TEST(StudioFeelWindow, EveryValueHasWordsAndItsGroupAHeading) {
    for (const auto& [group, value] : studio::feel_values()) {
        auto key = "ships.group." + group;
        std::ranges::replace(key, ' ', '_');
        EXPECT_TRUE(studio::has_words(key)) << key;
        if (const auto unit = studio::unit_of(value.name, value.file); !unit.empty()) {
            EXPECT_TRUE(studio::has_words("ships.unit." + unit)) << unit;
        }
    }
    auto on = on_pack(fresh("studio_feel_words"), "games/long_ebb", STARSPEED_LAUNCHER);
    const auto game = studio::read_game(on.pack);
    ASSERT_TRUE(game);
    for (const auto& one : studio::feel_comes_to(*game)) {
        EXPECT_TRUE(studio::has_words("ships.felt." + one.name)) << one.name;
        EXPECT_TRUE(studio::has_words("ships.felt_name." + one.name)) << one.name;
    }
}

TEST(StudioFeelWindow, AValueIsFoundDraggedAndTakenBack) {
    auto on = laid_out("studio_feel_drag");
    panels_alone window(on, 1600, 900);
    auto& shown = at_the_feel(window, "gun_speed");
    const auto at = shown.feel().field_place("gun_speed");
    ASSERT_TRUE(at);
    EXPECT_FALSE(shown.feel().field_place("restitution")) << "it was not looked for";
    window.rest();
    window.drag(*at, ImVec2(at->x + 40, at->y));
    settle(window);
    EXPECT_GT(number_of(on, "gun", "gun_speed"), 800);
    window.panels->undo();
    settle(window);
    EXPECT_EQ(number_of(on, "gun", "gun_speed"), 800);

    // A value that is 1 for yes is a box to tick.
    shown.feel().look_for("shots_inherit_velocity");
    settle(window);
    const auto box = shown.feel().field_place("shots_inherit_velocity");
    ASSERT_TRUE(box);
    window.rest();
    window.click(box->x, box->y);
    EXPECT_EQ(number_of(on, "shots", "shots_inherit_velocity"), 0);
    window.panels->undo();
    settle(window);
    EXPECT_EQ(number_of(on, "shots", "shots_inherit_velocity"), 1);

    // One that no fight of the pack reads cannot be dragged.
    shown.feel().look_for("halt_damage");
    settle(window);
    const auto idle = shown.feel().field_place("halt_damage");
    ASSERT_TRUE(idle);
    window.rest();
    window.drag(*idle, ImVec2(idle->x + 40, idle->y));
    EXPECT_EQ(number_of(on, "not read", "halt_damage"), 64);
    EXPECT_EQ(steps_back(on), 4); // (the encounter made for the test, and nothing else)
}

TEST(StudioFeelWindow, ASetIsKeptUsedAndForgotten) {
    auto on = laid_out("studio_feel_kept");
    panels_alone window(on, 1600, 900);
    auto& shown = at_the_feel(window, "");
    EXPECT_TRUE(shown.feel().keep("as it was"));
    shown.show(ship_tab::kept);
    settle(window);
    EXPECT_EQ(shown.feel().chosen(), "as it was");
    ASSERT_TRUE(shown.feel().compared().is_object());
    EXPECT_TRUE(shown.feel().compared()["differ"].empty());
    shown.change("fight.set", {{"values", {{"gun_speed", 500}}}});
    settle(window);
    ASSERT_EQ(shown.feel().compared()["differ"].size(), 1u);
    EXPECT_EQ(shown.feel().compared()["differ"][0]["b"], 500);
    // (Kept by an agent meanwhile, a set is there without the pack being read again.)
    answer(on, "fight.keep", {{"name", "slow shots"}});
    for (int i = 0; i < 70; ++i)
        window.frame();
    shown.feel().choose("as it was", "slow shots");
    settle(window);
    EXPECT_EQ(shown.feel().compared()["b"], "slow shots");
    EXPECT_TRUE(shown.feel().use());
    settle(window);
    EXPECT_EQ(number_of(on, "gun", "gun_speed"), 800);
    window.panels->undo();
    settle(window);
    EXPECT_EQ(number_of(on, "gun", "gun_speed"), 500);
    EXPECT_TRUE(shown.feel().forget());
    settle(window);
    EXPECT_EQ(shown.feel().chosen(), "");
    EXPECT_EQ(answer(on, "fight.kept", json::object())["sets"].size(), 1u);
}

/// Pictures of how fights feel, saved where STARSPEED_STUDIO_STILLS names a folder.
TEST(StudioFeelWindow, IsPicturedForApproval) {
    const char* const into = std::getenv("STARSPEED_STUDIO_STILLS");
    if (!into)
        GTEST_SKIP() << "STARSPEED_STUDIO_STILLS names no folder to save pictures into.";
    const fs::path out = into;
    auto on = laid_out("studio_feel_stills");
    {
        panels_alone window(on, 1600, 900);
        window.paint();
        auto& shown = at_the_feel(window, "");
        window.save(out / "1_fight_feel.png");
        shown.feel().look_for("spin");
        settle(window);
        if (const auto at = shown.feel().field_place("spin_scale"))
            ImGui::GetIO().AddMousePosEvent(at->x, at->y);
        settle(window);
        window.save(out / "2_values_found_by_a_word.png");
        ImGui::GetIO().AddMousePosEvent(4, 4);
        shown.feel().keep("as it was");
        shown.change("fight.set", {{"values",
                                    {{"gun_speed", 200},
                                     {"gun_life_ticks", 40},
                                     {"player_speed_percent", 160},
                                     {"restitution", 600}}}});
        shown.feel().look_for("");
        settle(window);
        window.save(out / "3_what_a_change_says.png");
        shown.feel().keep("slow and heavy");
        shown.feel().choose("as it was");
        shown.show(ship_tab::kept);
        settle(window);
        window.save(out / "4_two_sets_compared.png");
        shown.feel().look_for("halt");
        shown.show(ship_tab::feel);
        settle(window);
        window.save(out / "5_values_that_do_nothing_here.png");
    }
    panels_alone narrow(on, 1280, 720);
    narrow.paint();
    at_the_feel(narrow, "");
    narrow.save(out / "6_a_small_window.png");
}

/// Pictures of a behaviour being built, saved where STARSPEED_STUDIO_STILLS names a folder.
TEST(StudioShipsWindow, PhasesArePicturedForApproval) {
    const char* const into = std::getenv("STARSPEED_STUDIO_STILLS");
    if (!into)
        GTEST_SKIP() << "STARSPEED_STUDIO_STILLS names no folder to save pictures into.";
    const fs::path out = into;
    auto on = laid_out("studio_phases_stills");
    panels_alone window(on, 1600, 1300);
    window.paint();
    window.panels->open_ships("sesh/skiff");
    auto& shown = *window.panels->ships();
    shown.show(ship_tab::phases);
    settle(window);
    window.save(out / "1_before_there_is_one.png");
    shown.build_one(true);
    settle(window);
    window.save(out / "2_one_to_begin_with.png");
    shown.change_built("behaviour.set", {{"title", "Jab and break away"}});
    shown.change_built("behaviour.add_phase", {{"do", "dart"}, {"at", 3}});
    shown.change_built("behaviour.add_phase", {{"do", "run"}});
    shown.change_built(
        "behaviour.set_ends",
        {{"ends", json::array({{{"when", "hull_under"}, {"value", 30}, {"go", "run"}}})}});
    settle(window);
    window.save(out / "3_five_phases.png");
    shown.change_built("behaviour.set_phase", {{"phase", "hold_off"}, {"values", {{"gap", 9000}}}});
    shown.change_built("behaviour.set_ends", {{"phase", "dart"}, {"ends", json::array()}});
    settle(window);
    window.save(out / "4_warnings.png");
    window.panels->undo();
    window.panels->undo();
    shown.show(ship_tab::fleets);
    settle(window);
    window.save(out / "5_its_distances_round_your_ship.png");
    shown.open("orrow/spark");
    shown.show(ship_tab::phases);
    settle(window);
    window.save(out / "6_another_ship_can_be_given_it.png");
}

/// Pictures of the Ships workspace, saved where STARSPEED_STUDIO_STILLS names a folder.
TEST(StudioShipsWindow, IsPicturedForApproval) {
    const char* const into = std::getenv("STARSPEED_STUDIO_STILLS");
    if (!into)
        GTEST_SKIP() << "STARSPEED_STUDIO_STILLS names no folder to save pictures into.";
    const fs::path out = into;
    auto on = laid_out("studio_ships_stills");
    panels_alone window(on, 1600, 900);
    window.paint();
    window.panels->open_ships("player");
    auto& shown = *window.panels->ships();
    settle(window);
    window.save(out / "1_your_ship.png");
    shown.open("orrow/hammer");
    settle(window);
    window.save(out / "2_an_enemy_ship.png");
    shown.set("top_speed", 150);
    settle(window);
    window.save(out / "3_what_a_change_says.png");
    shown.show(ship_tab::compare);
    settle(window);
    window.save(out / "4_all_ships_compared.png");
    shown.open("craft/gnat");
    shown.show(ship_tab::model);
    settle(window);
    window.save(out / "5_a_craft.png");
    shown.open("sesh/skiff");
    shown.show(ship_tab::fleets);
    settle(window);
    shown.show_fleet(1);
    shown.choose_in_fleet(1);
    settle(window);
    window.save(out / "6_a_full_fleet.png");
    shown.choose_fight("last_copies");
    ImGui::SetWindowFocus(studio::panel("try_fight").c_str());
    settle(window);
    window.save(out / "7_try_a_fight.png");
    shown.change("data.set",
                 {{"file", "rules/ship.json"}, {"at", "refit_saved_ships"}, {"value", false}});
    settle(window);
    window.save(out / "8_saved_games_asked_about.png");
}

// ---- the parts of the ship ----------------------------------------------------------------------

namespace {

using part_tab = studio::part_view::tab;

json part_told(studio::studio_session& on, const std::string& part) {
    return answer(on, "part.show", {{"part", part}});
}

} // namespace

TEST(StudioPartsWindow, APartIsChosenInTheListAndWithTheArrowKeys) {
    auto on = laid_out("studio_parts_choose");
    panels_alone window(on, 1600, 900);
    window.panels->open_parts({});
    auto& shown = *window.panels->parts();
    settle(window);
    EXPECT_EQ(shown.part(), "spin_coil");
    const auto row = shown.row_place("lance_lens");
    ASSERT_TRUE(row);
    window.rest();
    window.click(row->x, row->y);
    EXPECT_EQ(shown.part(), "lance_lens");
    type_key(window, ImGuiKey_UpArrow);
    EXPECT_EQ(shown.part(), "lance_emitter");
    type_key(window, ImGuiKey_DownArrow);
    type_key(window, ImGuiKey_DownArrow);
    EXPECT_EQ(shown.part(), "fore_screen");
    EXPECT_NE(window.panels->why_not_played(), "");
}

TEST(StudioPartsWindow, AValueDraggedIsOneChangeAndAnUndoBringsItBack) {
    auto on = laid_out("studio_parts_field");
    panels_alone window(on, 1600, 900);
    window.panels->open_parts("cell_stack");
    auto& shown = *window.panels->parts();
    settle(window);
    const auto power = [&] {
        return part_told(on, "cell_stack")["values"]["parts"]["power_per_cell"]["value"].get<int>();
    };
    const auto at = shown.field_place("power_per_cell");
    ASSERT_TRUE(at);
    window.rest();
    window.drag(*at, ImVec2(at->x + 40, at->y));
    settle(window);
    EXPECT_GT(power(), 36);
    window.panels->undo();
    settle(window);
    EXPECT_EQ(power(), 36);
    EXPECT_EQ(shown.part(), "cell_stack");
}

TEST(StudioPartsWindow, ABoxSaysWhichSocketTakesThePartAndWhatMoreOfItAdds) {
    auto on = laid_out("studio_parts_boxes");
    panels_alone window(on, 1600, 900);
    window.panels->open_parts("range_eye");
    auto& shown = *window.panels->parts();
    shown.show(part_tab::sockets);
    settle(window);
    const auto press_box = [&](const char* name) {
        const auto at = shown.field_place(name);
        ASSERT_TRUE(at) << name;
        window.rest();
        window.click(at->x, at->y);
        settle(window);
    };
    // The box of a socket that takes nothing else cannot be cleared.
    shown.open("cell_stack");
    settle(window);
    press_box("power 1");
    EXPECT_EQ(part_told(on, "cell_stack")["fits_sockets"], 4);
    EXPECT_FALSE(shown.asking());
    shown.open("range_eye");
    settle(window);
    press_box("eyes 2"); // (the bays that take it are the first)
    EXPECT_EQ(part_told(on, "range_eye")["fits_sockets"], 2);
    EXPECT_TRUE(shown.fit("eyes", 1, "range_eye"));
    EXPECT_EQ(part_told(on, "range_eye")["in_new_ship"], 2);

    shown.open("thrust_bell");
    shown.show(part_tab::does);
    settle(window);
    press_box("extra_turn");
    EXPECT_EQ(part_told(on, "thrust_bell")["extra_parts"]["turn"]["part"], "thrust_bell");
    press_box("extra_turn");
    EXPECT_FALSE(part_told(on, "thrust_bell")["extra_parts"].contains("turn"));
    // Cleared and ticked again, a box has the count and the percent it had.
    ASSERT_TRUE(shown.set("extra_drive_percent", 27));
    ASSERT_TRUE(shown.set("extra_drive_above", 2));
    settle(window);
    press_box("extra_drive");
    EXPECT_FALSE(part_told(on, "thrust_bell")["extra_parts"].contains("drive"));
    press_box("extra_drive");
    EXPECT_EQ(part_told(on, "thrust_bell")["extra_parts"]["drive"],
              (json{{"part", "thrust_bell"}, {"above", 2}, {"percent", 27}}));

    // A panel that stands by itself comes before the others.
    auto* const loose = ImGui::FindWindowByName(studio::panel("part_changes").c_str());
    ASSERT_TRUE(loose);
    ImGui::DockContextProcessUndockWindow(ImGui::GetCurrentContext(), loose);
    settle(window);
    ASSERT_FALSE(loose->DockNode);
    ImGui::BringWindowToDisplayBack(loose);
    ASSERT_TRUE(shown.set("extra_drive_percent", 28));
    settle(window);
    EXPECT_EQ(ImGui::GetCurrentContext()->Windows.back()->RootWindow, loose);
}

TEST(StudioPartsWindow, APartIsAddedNamedAndRemovedAndSavedGamesAreAskedAbout) {
    auto on = on_pack(fresh("studio_parts_new"), "packs/examples/small-flight", STARSPEED_LAUNCHER);
    panels_alone window(on, 1600, 900);
    window.panels->open_parts({});
    auto& shown = *window.panels->parts();
    settle(window);
    EXPECT_FALSE(shown.add("Deep eye", "eye"));
    ASSERT_TRUE(shown.asking());
    settle(window);
    shown.answer(false);
    settle(window);
    EXPECT_FALSE(shown.asking());
    EXPECT_FALSE(on.pack.unsaved());
    ASSERT_TRUE(shown.add("Deep eye", {}));
    EXPECT_EQ(shown.part(), "deep_eye");
    ASSERT_TRUE(shown.change("part.rename", {{"part", "deep_eye"}, {"name", "Far eye"}}));
    EXPECT_EQ(shown.shown_name(), "Far eye");
    shown.ask_removal();
    settle(window);
    EXPECT_EQ(shown.mentions()["can_be_removed"], true);
    // The button is in the tab that has the keys, and what changed still comes in front of it.
    ImGui::SetWindowFocus(studio::panel("part_mentions").c_str());
    settle(window);
    EXPECT_TRUE(tab_in_front("part_mentions"));
    shown.remove(false);
    settle(window);
    if (shown.asking())
        shown.answer(true);
    settle(window);
    EXPECT_FALSE(shown.row_place("deep_eye"));
    EXPECT_TRUE(tab_in_front("part_changes"));
}

TEST(StudioPartsWindow, ANewPartIsAskedForItsWordsAndPictureWhereTheTradePageHasThem) {
    auto on = laid_out("studio_parts_trade");
    panels_alone window(on, 1600, 900);
    window.panels->open_parts({});
    auto& shown = *window.panels->parts();
    settle(window);
    const auto press_add = [&] {
        settle(window);
        const auto at = shown.field_place("new_add");
        ASSERT_TRUE(at);
        window.rest();
        window.click(at->x, at->y);
        settle(window);
    };
    // Without words the button is not there to be pressed.
    shown.type_new("Deep eye", "range_eye", {}, {});
    press_add();
    EXPECT_FALSE(shown.row_place("deep_eye"));
    shown.type_new("Deep eye", "range_eye", "Deep eye: sees ships from farther off.", "fuel");
    press_add();
    ASSERT_EQ(shown.part(), "deep_eye") << window.panels->hint();
    const auto page = on.pack.read("layouts/trade.json");
    ASSERT_TRUE(page && *page);
    EXPECT_EQ(json::parse(**page)["items"]["pictures"].back(), 16);
    // The boxes began as the sockets of the part it is like; one is cleared and another ticked.
    EXPECT_EQ(part_told(on, "deep_eye")["fits_sockets"], 1);
    const auto press = [&](const std::string& name) {
        const auto box = shown.field_place(name);
        ASSERT_TRUE(box) << name;
        window.rest();
        window.click(box->x, box->y);
        settle(window);
    };
    shown.type_new("Far eye", "range_eye", "Far eye: sees far.", {});
    settle(window);
    press("new eyes 1");
    press("new eyes 3");
    press("new eyes 4");
    // The outline of its plain picture goes by the sockets until one is clicked.
    press("new outline hexagon");
    press_add();
    ASSERT_EQ(shown.part(), "far_eye") << window.panels->hint();
    const auto outline = [&] {
        return json::parse(**on.pack.read("rules/items.json"))["items"].back().value("outline",
                                                                                     std::string());
    };
    EXPECT_EQ(outline(), "hexagon");
    press("outline octagon");
    EXPECT_EQ(outline(), "octagon");
    press("outline square");
    EXPECT_EQ(outline(), "");
    // The boxes follow the sockets of the part it is like when those change.
    shown.type_new("Odd eye", "range_eye", "Odd eye: sees.", {});
    settle(window);
    shown.change("part.sockets", {{"part", "range_eye"}, {"bay", "eyes"}, {"sockets", {1, 2}}});
    settle(window);
    press("new eyes 1");
    press_add();
    std::vector<bool> odd;
    for (auto whole = json::parse(**on.pack.read("rules/ship.json"));
         const auto& one : whole["bays"][4]["sockets"])
        odd.push_back(std::ranges::find(one["takes"], "odd_eye") != one["takes"].end());
    EXPECT_EQ(odd, (std::vector<bool>{false, true, false, false}));
    shown.open("odd_eye");
    shown.ask_removal();
    if (!shown.remove(false) && shown.asking())
        shown.answer(true);
    settle(window);
    shown.open("far_eye");
    settle(window);
    const auto eyes = json::parse(**on.pack.read("rules/ship.json"))["bays"][4]["sockets"];
    std::vector<bool> takes;
    for (const auto& one : eyes)
        takes.push_back(std::ranges::find(one["takes"], "far_eye") != one["takes"].end());
    EXPECT_EQ(takes, (std::vector<bool>{false, false, true, true})) << eyes.dump();
    // Without another's picture it has the plain one.
    const auto items = json::parse(**on.pack.read("layouts/trade.json"))["items"];
    EXPECT_EQ(items["pictures"].back(), items["unpictured"]);
    shown.open("deep_eye");
    settle(window);
    shown.ask_removal();
    EXPECT_EQ(shown.mentions()["can_be_removed"], true);
    EXPECT_TRUE(shown.remove(false) || shown.asking());
    if (shown.asking())
        shown.answer(true);
    settle(window);
    EXPECT_FALSE(shown.row_place("deep_eye"));
}

TEST(StudioPartsWindow, IsPicturedForApproval) {
    const char* const into = std::getenv("STARSPEED_STUDIO_STILLS");
    if (!into)
        GTEST_SKIP() << "STARSPEED_STUDIO_STILLS names no folder to save pictures into.";
    const fs::path out = into;
    {
        auto on = laid_out("studio_parts_stills");
        panels_alone window(on, 1600, 900);
        window.paint();
        window.panels->open_parts("lance_emitter");
        auto& shown = *window.panels->parts();
        settle(window);
        window.save(out / "1_what_a_part_does.png");
        shown.open("cell_stack");
        settle(window);
        shown.set("power_per_cell", 40);
        settle(window);
        window.save(out / "2_a_value_changed.png");
        shown.open("range_eye");
        shown.show(part_tab::sockets);
        settle(window);
        shown.take("eyes", 1, true);
        settle(window);
        window.save(out / "3_the_sockets.png");
        shown.open("gun_mind");
        shown.show(part_tab::does);
        settle(window);
        window.save(out / "4_the_gunner.png");
        shown.open("star_compass");
        shown.ask_removal();
        settle(window);
        window.save(out / "5_what_mentions_a_part.png");
    }
    {
        auto on = laid_out("studio_parts_stills_trade");
        panels_alone window(on, 1600, 900);
        window.paint();
        window.panels->open_parts("range_eye");
        auto& shown = *window.panels->parts();
        settle(window);
        shown.type_new("Deep eye", "range_eye", "Deep eye: sees ships from farther off.", {});
        settle(window);
        window.save(out / "trade_1_a_new_part.png");
        for (const char* const name : {"new eyes 1", "new drive"}) {
            const auto box = shown.field_place(name);
            ASSERT_TRUE(box) << name;
            window.rest();
            window.click(box->x, box->y);
            settle(window);
        }
        window.save(out / "trade_1b_no_socket.png");
        const auto at = shown.field_place("new_picture");
        ASSERT_TRUE(at);
        window.rest();
        window.click(at->x, at->y);
        settle(window);
        window.save(out / "trade_2_its_picture.png");
        window.click(1000, 600); // (a click beside the list of pictures closes it)
        settle(window);
        shown.type_new({}, {}, {}, {});
        shown.add("Deep eye", "range_eye", "Deep eye: sees ships from farther off.", "range_eye");
        settle(window);
        window.save(out / "trade_3_added.png");
        shown.add("Far eye", "range_eye", "Far eye: sees ships from farther off.");
        settle(window);
        window.save(out / "trade_3b_its_outline.png");
        shown.open("deep_eye");
        settle(window);
        shown.ask_removal();
        settle(window);
        window.save(out / "trade_4_what_goes_with_it.png");
    }
    auto on =
        on_pack(fresh("studio_parts_stills_2"), "packs/examples/small-flight", STARSPEED_LAUNCHER);
    panels_alone window(on, 1600, 900);
    window.paint();
    window.panels->open_parts({});
    auto& shown = *window.panels->parts();
    settle(window);
    shown.add("Deep eye", "eye");
    settle(window);
    window.save(out / "6_saved_games_asked_about.png");
    shown.answer(true);
    settle(window);
    shown.ask_removal();
    settle(window);
    window.save(out / "7_a_new_part.png");
}

// ---- the Words workspace -----------------------------------------------------------------------

TEST(StudioWordsWindow, WordsAreLookedForAndChosenInTheList) {
    auto on = laid_out("studio_words_choose");
    panels_alone window(on, 1600, 900);
    window.panels->open_words("all");
    auto& shown = *window.panels->words();
    settle(window);
    const auto every = shown.listed();
    EXPECT_GT(every, 600u);
    const auto box = shown.field_place("find");
    ASSERT_TRUE(box);
    window.rest();
    window.click(box->x, box->y);
    ImGui::GetIO().AddInputCharactersUTF8("fleet has gone");
    settle(window);
    EXPECT_EQ(shown.listed(), 1u);
    EXPECT_EQ(shown.place(), "content/fight_words.json#fleet_gone");
    type_key(window, ImGuiKey_Enter);
    shown.look_for({}, studio::word_view::which::all, "content/fight_words.json");
    settle(window);
    EXPECT_LT(shown.listed(), every);
    const auto row = shown.row_place("content/fight_words.json#surrender");
    ASSERT_TRUE(row);
    window.rest();
    window.click(row->x, row->y);
    EXPECT_EQ(shown.place(), "content/fight_words.json#surrender");
    type_key(window, ImGuiKey_DownArrow);
    EXPECT_EQ(shown.place(), "content/fight_words.json#fleet_gone");
    type_key(window, ImGuiKey_UpArrow);
    EXPECT_EQ(shown.place(), "content/fight_words.json#surrender");
    // One far down is brought into sight.
    shown.look_for({});
    shown.choose("words/warden.json#labels/0");
    settle(window);
    EXPECT_TRUE(shown.row_place("words/warden.json#labels/0"));
    EXPECT_NE(window.panels->why_not_played(), "");
}

TEST(StudioWordsWindow, WordsTypedAreOneChangeOfBothCopiesAndAnUndoBringsThemBack) {
    auto on = laid_out("studio_words_typed");
    panels_alone window(on, 1600, 900);
    window.panels->open_words("content/fight_words.json#fleet_gone");
    auto& shown = *window.panels->words();
    settle(window);
    const auto field = shown.field_place("words");
    ASSERT_TRUE(field);
    window.rest();
    window.click(field->x, field->y);
    type_key(window, ImGuiKey_End);
    ImGui::GetIO().AddInputCharactersUTF8(" At last.");
    settle(window);
    type_key(window, ImGuiKey_Enter);
    settle(window);
    ASSERT_TRUE(shown.shown());
    EXPECT_EQ(shown.shown()->words, "The fleet has gone. At last.") << window.panels->hint();
    EXPECT_EQ(shown.shown()->at.size(), 2u);
    EXPECT_TRUE(shown.shown()->alike());
    window.panels->undo();
    settle(window);
    EXPECT_EQ(shown.shown()->words, "The fleet has gone.");
    EXPECT_EQ(shown.place(), "content/fight_words.json#fleet_gone");
}

TEST(StudioWordsWindow, IsPicturedForApproval) {
    const char* const into = std::getenv("STARSPEED_STUDIO_STILLS");
    if (!into)
        GTEST_SKIP() << "STARSPEED_STUDIO_STILLS names no folder to save pictures into.";
    const fs::path out = into;
    auto on = laid_out("studio_words_stills");
    panels_alone window(on, 1600, 900);
    window.paint();
    window.panels->open_words("all");
    auto& shown = *window.panels->words();
    shown.choose("content/fight_words.json#fleet_gone");
    settle(window);
    window.save(out / "1_every_word.png");
    shown.look_for("margin");
    shown.choose("content/screen_words.json#system_page/descriptions/1");
    settle(window);
    window.save(out / "2_looked_for.png");
    shown.set("A Vellid copy house. It drowns on day 31.");
    settle(window);
    window.save(out / "3_a_day_that_is_wrong.png");
    shown.set("A Vellid copy house. It drowns on day 30.");
    shown.look_for("fleet");
    shown.choose("content/fight_words.json#fleet_gone");
    shown.set("The fleet has gone, and nobody aboard can say where it went, or why it was ever "
              "here at all.");
    shown.look_for({}, studio::word_view::which::too_long);
    settle(window);
    window.save(out / "4_words_that_do_not_fit.png");
    shown.look_for({}, studio::word_view::which::all, "words/sesh.json");
    shown.choose("words/sesh.json#nodes/0/prose");
    settle(window);
    window.save(out / "5_a_conversation.png");
    shown.look_for({}, studio::word_view::which::all, "layouts/chart.json");
    settle(window);
    window.save(out / "6_words_of_a_tool.png");
}

// ---- the sounds and the music
// --------------------------------------------------------------------

namespace {

json sound_told(studio::studio_session& on, const std::string& name) {
    const auto told = studio::run_command(on, "sound.show", {{"name", name}});
    EXPECT_TRUE(told) << told.error().message;
    return told ? *told : json::object();
}

} // namespace

TEST(StudioSoundsWindow, ASoundIsChosenInTheListWithTheArrowKeysAndFromTheBrowser) {
    auto on = laid_out("studio_sounds_choose");
    panels_alone window(on, 1600, 900);
    window.panels->open_sounds("effect.drive.loop");
    auto& shown = *window.panels->sounds();
    settle(window);
    EXPECT_EQ(shown.sound(), "effect.drive.loop");
    EXPECT_TRUE(wait_for(window, [&] { return shown.seconds() > 1; }));
    const auto row = shown.row_place("effect.drive.run");
    ASSERT_TRUE(row);
    window.rest();
    window.click(row->x, row->y);
    EXPECT_EQ(shown.sound(), "effect.drive.run");
    type_key(window, ImGuiKey_UpArrow);
    EXPECT_EQ(shown.sound(), "effect.drive.loop");
    EXPECT_NE(window.panels->why_not_played(), "");
    // Only what is missing: the arrow keys and the rows are of that alone.
    shown.only_missing(true);
    settle(window);
    EXPECT_FALSE(shown.row_place("effect.drive.run"));
    EXPECT_TRUE(shown.row_place("effect.fight.struck"));

    window.panels->resources().open("sound:effect.trade.deal");
    settle(window);
    EXPECT_EQ(shown.sound(), "effect.trade.deal");
    window.panels->show_scene();
    settle(window);
    window.panels->resources().open("music:music.title");
    settle(window);
    EXPECT_EQ(shown.sound(), "music.title");
}

TEST(StudioSoundsWindow, AValueDraggedIsOneChangeAndAnUndoBringsItBack) {
    auto on = laid_out("studio_sounds_field");
    panels_alone window(on, 1600, 900);
    window.panels->open_sounds("effect.drive.run");
    auto& shown = *window.panels->sounds();
    settle(window);
    const auto volume = [&] { return sound_told(on, "effect.drive.run")["volume"].get<double>(); };
    const auto at = shown.field_place("volume");
    ASSERT_TRUE(at);
    window.rest();
    window.drag(*at, ImVec2(at->x + 40, at->y));
    settle(window);
    EXPECT_GT(volume(), .5);
    window.panels->undo();
    settle(window);
    EXPECT_EQ(volume(), .5);
    EXPECT_EQ(shown.sound(), "effect.drive.run");
    EXPECT_TRUE(shown.field_place("loop_start_ms"));
}

TEST(StudioSoundsWindow, AMissingSoundIsGivenAFileListenedTo) {
    auto on = laid_out("studio_sounds_missing");
    panels_alone window(on, 1600, 900);
    window.panels->open_sounds("effect.fight.struck");
    auto& shown = *window.panels->sounds();
    settle(window);
    const auto choose = shown.field_place("choose_file");
    ASSERT_TRUE(choose);
    window.rest();
    window.click(choose->x, choose->y);
    settle(window);
    const auto listen = shown.field_place("listen audio/bump.wav");
    ASSERT_TRUE(listen);
    window.click(listen->x, listen->y);
    EXPECT_TRUE(wait_for(window, [&] { return shown.seconds() > .2; }));
    EXPECT_EQ(sound_told(on, "effect.fight.struck")["state"], "missing"); // (only listened to)
    const auto use = shown.field_place("use audio/bump.wav");
    ASSERT_TRUE(use);
    window.click(use->x, use->y);
    settle(window);
    const json now = sound_told(on, "effect.fight.struck");
    EXPECT_EQ(now["state"], "plays");
    EXPECT_EQ(now["files"]["recording"], "audio/bump.wav");
    EXPECT_EQ(now["numbers"], json::array({4}));

    EXPECT_TRUE(shown.add("effect.room.creak", "audio/bump.wav"));
    EXPECT_EQ(shown.sound(), "effect.room.creak");
    // A refusal is told, and nothing is changed.
    EXPECT_FALSE(shown.set({{"volume", 7}}));
    EXPECT_NE(window.panels->hint().find("from 0"), std::string::npos);
}

TEST(StudioSoundsWindow, AFileThatIsNoSoundYetIsShownAmongTheFiles) {
    auto on = laid_out("studio_sounds_files");
    panels_alone window(on, 1600, 900);
    window.panels->open_sounds("audio/drive_spin_up.wav");
    auto& shown = *window.panels->sounds();
    settle(window);
    EXPECT_TRUE(shown.field_place("listen audio/drive_spin_up.wav"));
    EXPECT_TRUE(wait_for(window, [&] { return shown.seconds() > 2; }));
}

TEST(StudioSoundsWindow, IsPicturedForApproval) {
    const char* const into = std::getenv("STARSPEED_STUDIO_STILLS");
    if (!into)
        GTEST_SKIP() << "STARSPEED_STUDIO_STILLS names no folder to save pictures into.";
    const fs::path out = into;
    auto on = laid_out("studio_sounds_stills");
    panels_alone window(on, 1600, 900);
    window.panels->resources().draw_at_once();
    window.paint();
    window.panels->open_sounds("effect.drive.run");
    auto& shown = *window.panels->sounds();
    settle(window);
    window.save(out / "1_a_sound.png");
    shown.open("music.title");
    settle(window);
    window.save(out / "2_music.png");
    shown.open("effect.fight.struck");
    shown.only_missing(true);
    settle(window);
    window.save(out / "3_what_is_missing.png");
    shown.show(studio::sound_view::tab::files);
    shown.listen("audio/bump.wav");
    settle(window);
    window.save(out / "4_the_files_to_choose_from.png");
    shown.set({{"recording", "audio/bump.wav"}, {"volume", .6}});
    shown.only_missing(false);
    shown.show(studio::sound_view::tab::heard);
    settle(window);
    window.save(out / "5_a_missing_sound_given.png");
    shown.open("music.ending.outcome_1");
    shown.set({{"recording", "audio/title_gm.ogg"}});
    settle(window);
    window.save(out / "6_what_a_change_says.png");
}

// ---- the star map in three dimensions -----------------------------------------------------------

/// A session on The Long Ebb with its flat chart made the star map in three dimensions.
studio::studio_session deep_ebb(const std::string& name) {
    auto on = on_pack(fresh(name), "games/long_ebb", STARSPEED_LAUNCHER);
    const auto file = on.pack.dir() / "layouts/chart.json";
    json chart = json::parse(bytes_of(file));
    chart["mode"] = "space";
    std::ofstream(file, std::ios::binary) << chart.dump(1);
    return on;
}

ImVec2 on_the_map(panels_alone& window, std::size_t system) {
    settle(window);
    const auto& places = window.panels->systems()->map().places;
    const auto found = places.find(system);
    EXPECT_NE(found, places.end()) << system << " is not on the star map";
    return found == places.end() ? ImVec2(0, 0) : found->second;
}

/// The window on the example pack with its star map in front, seen from `tilt` degrees above.
void open_map(panels_alone& window, const std::string& system) {
    window.panels->open_system(system);
    window.panels->systems()->show(system_tab::map);
    settle(window);
    settle(window);
    ASSERT_TRUE(window.panels->systems()->showing_map());
    ASSERT_TRUE(window.panels->systems()->map().scene) << window.panels->systems()->map().trouble;
}

constexpr std::size_t haven = 0, gaunt = 1, ashgate = 2, skerry = 3;

TEST(StudioStarMapWindow, ItsPictureIsTheOneTheGameDraws) {
    for (const bool ebb : {false, true}) {
        auto on = ebb ? deep_ebb("studio_star_map_same_ebb")
                      : on_pack(fresh("studio_star_map_same"), "packs/examples/small-flight",
                                STARSPEED_LAUNCHER);
        auto game = studio::stage::open(on.pack, nullptr);
        ASSERT_TRUE(game) << game.error().message;
        ASSERT_TRUE((*game)->show(
            [](starspeed::games::common::campaign& engine)
                -> starspeed::core::result<std::unique_ptr<starspeed::games::ui::screen>> {
                return engine.start_new_game(1);
            }));
        ASSERT_TRUE((*game)->seek(200));
        auto* const chart =
            dynamic_cast<starspeed::games::screens::starmap_screen*>((*game)->screen());
        ASSERT_TRUE(chart && chart->is_space());
        const auto theirs = *(*game)->picture();

        auto scene = studio::map_scene::open(on.pack, 1, nullptr);
        ASSERT_TRUE(scene) << scene.error().message;
        (*scene)->eye().look_from(chart->space_motion()->eye());
        const auto* const ours = (*scene)->picture();
        ASSERT_TRUE(ours);
        ASSERT_EQ(ours->pixels.size(), theirs.pixels.size());
        // (The sign in the corner says that one turns and the other stands.)
        const auto sign = chart->turning_sign();
        const auto size =
            ours->pixels.size() / static_cast<std::size_t>(ours->width * ours->height);
        int other = 0;
        for (int y = 0; y < ours->height; ++y)
            for (int x = 0; x < ours->width; ++x) {
                const int px = x * (*scene)->page()[0] / ours->width,
                          py = y * (*scene)->page()[1] / ours->height;
                if (px >= sign.x && px < sign.x + sign.w && py >= sign.y && py < sign.y + sign.h)
                    continue;
                const auto at = static_cast<std::size_t>(y * ours->width + x) * size;
                other += !std::equal(ours->pixels.begin() + static_cast<std::ptrdiff_t>(at),
                                     ours->pixels.begin() + static_cast<std::ptrdiff_t>(at + size),
                                     theirs.pixels.begin() + static_cast<std::ptrdiff_t>(at));
            }
        EXPECT_EQ(other, 0) << (ebb ? "The Long Ebb" : "the example");
        // And a system put elsewhere is drawn elsewhere.
        const auto before = ours->pixels;
        (*scene)->put(ebb ? "margin" : "gaunt", {100, 100, 30});
        EXPECT_NE((*scene)->picture()->pixels, before);
    }
}

TEST(StudioStarMapWindow, ADragMovesASystemAtItsHeightAsOneStep) {
    auto on = opened(fresh("studio_star_map_drag"));
    const auto file = on.pack.dir() / "clusters/1.json";
    const auto bytes = bytes_of(file);
    panels_alone window(on, 1600, 900);
    open_map(window, "Haven");
    auto& map = window.panels->systems()->map();
    const json was = position_of(on, "Gaunt");
    const auto at = on_the_map(window, gaunt);
    const ImVec2 to(at.x + 50, at.y + 20);
    window.drag(at, to);
    settle(window);
    const json moved = position_of(on, "Gaunt");
    EXPECT_NE(moved, was);
    EXPECT_EQ(moved[2], was[2]) << "its height changed";
    // It is where the pointer let it go, and nothing else has moved.
    const auto now = on_the_map(window, gaunt);
    EXPECT_NEAR(now.x, to.x, 4);
    EXPECT_NEAR(now.y, to.y, 4);
    EXPECT_EQ(position_of(on, "Haven"), (json{60, 120, 20}));
    EXPECT_EQ(window.panels->systems()->system(), "Gaunt");

    // The arrow changes its height alone.
    ASSERT_TRUE(map.arrow);
    const ImVec2 arrow = *map.arrow;
    window.drag(arrow, ImVec2(arrow.x + 15, arrow.y - 40));
    settle(window);
    const json raised = position_of(on, "Gaunt");
    EXPECT_EQ(raised[0], moved[0]);
    EXPECT_EQ(raised[1], moved[1]);
    EXPECT_GT(raised[2], moved[2]);
    EXPECT_NEAR(on_the_map(window, gaunt).y, now.y - 40, 6);

    window.panels->undo();
    settle(window);
    EXPECT_EQ(position_of(on, "Gaunt"), moved);
    window.panels->undo();
    settle(window);
    EXPECT_EQ(position_of(on, "Gaunt"), was);
    EXPECT_FALSE(studio::run_command(on, "undo", json::object())) << "a drag was several steps";
    EXPECT_EQ(bytes_of(file), bytes);
}

TEST(StudioStarMapWindow, ANearlyLevelViewSaysThatItCannotTellHowFar) {
    auto on = opened(fresh("studio_star_map_level"));
    panels_alone window(on, 1600, 900);
    open_map(window, "Haven");
    auto& map = window.panels->systems()->map();
    auto eye = map.scene->eye().eye();
    eye.tilt = 4;
    map.scene->eye().look_from(eye);
    const json was = position_of(on, "Haven");
    const auto at = on_the_map(window, haven);
    window.drag(at, ImVec2(at.x + 40, at.y + 5));
    settle(window);
    EXPECT_EQ(position_of(on, "Haven"), was);
    EXPECT_TRUE(map.nearly_level);
    // A view turned since is not said to be level.
    eye.tilt = 40;
    map.scene->eye().look_from(eye);
    settle(window);
    EXPECT_FALSE(map.nearly_level);
    eye.tilt = 4;
    map.scene->eye().look_from(eye);
    settle(window);
    // Its height can be changed there.
    ASSERT_TRUE(map.arrow);
    const ImVec2 arrow = *map.arrow;
    window.drag(arrow, ImVec2(arrow.x, arrow.y + 30));
    settle(window);
    EXPECT_LT(position_of(on, "Haven")[2], was[2]);
}

TEST(StudioTalkWindow, AListOfConversationsTheGameDoesNotReadStillOpens) {
    auto on = opened(fresh("studio_talks_broken"));
    std::ofstream(on.pack.dir() / "dialog/conversations.json", std::ios::binary) << "[1]";
    panels_alone window(on, 1280, 800);
    settle(window);
    window.panels->show_talk("", "");
    settle(window);
    window.panels->open_system("");
    settle(window);
    // (The program in the window's stage says why it cannot run the game.)
    const auto stage = studio::stage::open(on.pack, nullptr);
    ASSERT_FALSE(stage);
    EXPECT_NE(stage.error().message.find("conversation 1 of the list must be an object"),
              std::string::npos)
        << stage.error().message;
}

TEST(StudioStarMapWindow, AMoveThatWaitsForTheKeysIsMadeBeforeAnythingElse) {
    auto on = opened(fresh("studio_star_map_waits"));
    panels_alone window(on, 1600, 900);
    open_map(window, "Haven");
    auto& view = *window.panels->systems();
    const json first = position_of(on, "Haven");
    const auto up = [&](int by) { return json{first[0], first[1], first[2].get<int>() + by}; };
    const auto press = [&] {
        const json was = position_of(on, "Haven");
        type_key(window, ImGuiKey_PageUp);
        ASSERT_GT(view.map().nudged, 0);
        ASSERT_EQ(position_of(on, "Haven"), was);
    };
    press();
    window.panels->save();
    EXPECT_FALSE(on.pack.unsaved());
    EXPECT_EQ(position_of(on, "Haven"), up(1));
    settle(window);

    press();
    window.panels->undo();
    EXPECT_EQ(position_of(on, "Haven"), up(1)) << "the move was not the one undone";
    settle(window);

    press();
    window.panels->open_system("Gaunt");
    settle(window);
    EXPECT_EQ(position_of(on, "Haven"), up(2));
    EXPECT_EQ(view.system(), "Gaunt");
    window.panels->open_system("Haven");
    settle(window);

    press();
    window.panels->show_scene();
    EXPECT_EQ(position_of(on, "Haven"), up(3));
    open_map(window, "Haven");

    press();
    window.panels->open_ships("");
    EXPECT_EQ(position_of(on, "Haven"), up(4));
    open_map(window, "Haven");

    window.panels->save();
    press();
    window.panels->close_asked();
    EXPECT_TRUE(on.pack.unsaved());
    EXPECT_EQ(position_of(on, "Haven"), up(5));
}

TEST(StudioStarMapWindow, SeveralMoveTogetherByThePointerAndByTheKeys) {
    auto on = opened(fresh("studio_star_map_several"));
    panels_alone window(on, 1600, 900);
    open_map(window, "Haven");
    auto& map = window.panels->systems()->map();
    const auto held = [&](const char* name) { return position_of(on, name); };
    const json first = held("Skerry"), second = held("Ashgate");
    auto at = on_the_map(window, skerry);
    window.rest();
    window.click(at.x, at.y);
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, true);
    at = on_the_map(window, ashgate);
    window.rest();
    window.click(at.x, at.y);
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, false);
    settle(window);
    EXPECT_EQ(map.picked, (std::set<std::size_t>{ashgate, skerry}));

    type_key(window, ImGuiKey_RightArrow);
    type_key(window, ImGuiKey_RightArrow);
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, true);
    type_key(window, ImGuiKey_DownArrow);
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, false);
    type_key(window, ImGuiKey_PageUp);
    EXPECT_EQ(held("Skerry"), first) << "it moved before the keys rested";
    for (int i = 0; i < 50; ++i)
        window.frame();
    const auto by = [](const json& from, int x, int y, int z) {
        return json{from[0].get<int>() + x, from[1].get<int>() + y, from[2].get<int>() + z};
    };
    EXPECT_EQ(held("Skerry"), by(first, 2, 10, 1));
    EXPECT_EQ(held("Ashgate"), by(second, 2, 10, 1));

    // Escape drops what the keys moved and what the pointer drags.
    type_key(window, ImGuiKey_RightArrow);
    type_key(window, ImGuiKey_Escape);
    for (int i = 0; i < 50; ++i)
        window.frame();
    EXPECT_EQ(held("Skerry"), by(first, 2, 10, 1));

    window.panels->undo();
    settle(window);
    EXPECT_EQ(held("Skerry"), first);
    EXPECT_EQ(held("Ashgate"), second);
}

TEST(StudioStarMapWindow, TheMapIsLookedAboutWithTheSameButtonsAsTheOtherViews) {
    auto on = opened(fresh("studio_star_map_turn"));
    panels_alone window(on, 1600, 900);
    open_map(window, "Haven");
    auto& map = window.panels->systems()->map();
    ImGuiIO& io = ImGui::GetIO();
    // (A place far from every system, and from the ball in the corner.)
    ImVec2 best{};
    float most = 0;
    for (float x = map.area[0].x + 20; x < map.area[1].x - 160; x += 20)
        for (float y = map.area[0].y + 20; y < map.area[1].y - 60; y += 20) {
            float near = map.arrow ? std::hypot(map.arrow->x - x, map.arrow->y - y) : 1e9f;
            for (const auto& [i, c] : map.places)
                near = std::min(near, std::hypot(c.x - x, c.y - y));
            if (near > most)
                most = near, best = ImVec2(x, y);
        }
    const ImVec2 end(best.x + 90, best.y + 25);
    auto before = map.scene->eye().eye();
    window.drag(best, end, 2);
    const auto after = map.scene->eye().eye();
    EXPECT_GT(after.turn, before.turn);
    EXPECT_GT(after.tilt, before.tilt);
    // It stands still until it is asked to turn.
    settle(window);
    EXPECT_EQ(map.scene->eye().eye().turn, after.turn);
    io.AddKeyEvent(ImGuiMod_Shift, true);
    window.drag(best, end, 1);
    io.AddKeyEvent(ImGuiMod_Shift, false);
    window.frame();
    EXPECT_GT(map.scene->eye().eye().turn, after.turn);
    EXPECT_EQ(map.scene->eye().eye().target.x, before.target.x);

    // The right button alone slides, and the wheel keeps what is under the pointer there.
    window.drag(best, end, 1);
    EXPECT_NE(map.scene->eye().eye().target.x, before.target.x);
    // (The one nearest the map's middle: another may have slid out of it.)
    const ImVec2 middle((map.area[0].x + map.area[1].x) / 2, (map.area[0].y + map.area[1].y) / 2);
    const auto place = *std::ranges::min_element(map.places, {}, [&](const auto& one) {
        return std::hypot(one.second.x - middle.x, one.second.y - middle.y);
    });
    io.AddMousePosEvent(place.second.x, place.second.y);
    window.frame();
    before = map.scene->eye().eye();
    io.AddMouseWheelEvent(0, 1);
    window.frame();
    window.frame();
    EXPECT_LT(map.scene->eye().eye().distance, before.distance);
    const auto now = map.places.at(place.first);
    EXPECT_NEAR(now.x, place.second.x, 3);
    EXPECT_NEAR(now.y, place.second.y, 3);

    // A drag with the left one takes all in its box together.
    type_key(window, ImGuiKey_Home);
    settle(window);
    window.drag(ImVec2(map.area[0].x + 3, map.area[1].y - 3),
                ImVec2(map.area[1].x - 3, map.area[0].y + 3));
    EXPECT_EQ(map.picked.size(), map.places.size());
    EXPECT_FALSE(on.pack.unsaved());
    map.scene->eye().set_turning(true);
    const double turn = map.scene->eye().eye().turn;
    for (int i = 0; i < 120; ++i)
        window.frame();
    EXPECT_NE(map.scene->eye().eye().turn, turn);
}

TEST(StudioStarMapWindow, TheListAndTheMapMeasureFromTheOneBefore) {
    auto on = opened(fresh("studio_star_map_measure"));
    panels_alone window(on, 1600, 900);
    open_map(window, "Haven");
    auto& map = window.panels->systems()->map();
    auto at = on_the_map(window, gaunt);
    window.rest();
    window.click(at.x, at.y);
    settle(window);
    EXPECT_EQ(window.panels->systems()->system(), "Gaunt");
    EXPECT_EQ(map.from, haven);
    EXPECT_FALSE(on.pack.unsaved()) << "a click changed something";
    ASSERT_TRUE(map.sums);
    EXPECT_EQ(map.sums->between(1, {60, 120, 20}, {150, 50, 10}).legs, 2);
    EXPECT_EQ(map.rings.at(1).front(), 60);
    // After a change of the look the map is made anew and looked at as before.
    auto eye = map.scene->eye().eye();
    eye.turn += 33;
    map.scene->eye().look_from(eye);
    settle(window);
    answer(on, "starmap.set_system",
           {{"system", "Gaunt"}, {"values", {{"colour", {255, 0, 0}}, {"shape", "ball"}}}});
    window.panels->systems()->read();
    settle(window);
    ASSERT_TRUE(map.scene) << map.trouble;
    EXPECT_NEAR(map.scene->eye().eye().turn, eye.turn, 1e-6);
}

TEST(StudioStarMapWindow, ATypedDistanceMovesTheSecondOneAlongTheLine) {
    auto on = opened(fresh("studio_star_map_typed"));
    panels_alone window(on, 1600, 900);
    open_map(window, "Haven");
    auto& map = window.panels->systems()->map();
    const auto at = on_the_map(window, gaunt);
    window.rest();
    window.click(at.x, at.y);
    settle(window);
    const auto type = [&](std::size_t field, const char* text) {
        window.rest();
        window.click(map.fields[field].x, map.fields[field].y);
        press(window, ImGuiKey_A);
        ImGui::GetIO().AddInputCharactersUTF8(text);
        window.frame();
        type_key(window, ImGuiKey_Enter);
        settle(window);
    };
    const auto is = [&] {
        const auto a = position_of(on, "Gaunt");
        return map.sums->between(1, {60, 120, 20},
                                 {a[0].get<int>(), a[1].get<int>(), a[2].get<int>()});
    };
    const json was = position_of(on, "Gaunt");
    type(0, "75");
    EXPECT_NEAR(is().distance, 75, 1);
    EXPECT_EQ(position_of(on, "Haven"), (json{60, 120, 20}));
    type(1, "1");
    EXPECT_EQ(is().legs, 1);
    window.panels->undo();
    settle(window);
    window.panels->undo();
    settle(window);
    EXPECT_EQ(position_of(on, "Gaunt"), was);
}

TEST(StudioStarMapWindow, APackWithoutTheMapIsToldWhatItNeeds) {
    auto on =
        on_pack(fresh("studio_star_map_none"), "packs/examples/small-trade", STARSPEED_LAUNCHER);
    panels_alone window(on);
    window.panels->open_system("Lantern");
    window.panels->systems()->show(system_tab::map);
    settle(window);
    settle(window);
    EXPECT_TRUE(window.panels->systems()->showing_map());
    EXPECT_FALSE(window.panels->systems()->map().scene);
    EXPECT_NE(window.panels->systems()->map().trouble.find("not the star map in three dimensions"),
              std::string::npos);
}

TEST(StudioStarMapWindow, TheCommandsDrawTheMapAndTheSuns) {
    auto on = deep_ebb("studio_star_map_drawn");
    on.draw_star_map = studio::draw_star_map;
    on.draw_sun = studio::draw_sun;
    const auto dir = on.pack.dir().parent_path();
    const auto draw = [&](const char* name, json args) {
        args["out"] = (dir / name).string();
        answer(on, "starmap.picture", args);
        const auto bytes = bytes_of(dir / name);
        const auto read = starspeed::formats::decode_png(
            std::span(reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()));
        EXPECT_TRUE(read);
        return read ? *read : starspeed::content::image();
    };
    const auto first = draw("first.png", {{"size", 640}});
    EXPECT_EQ(first.width, 640);
    EXPECT_NE(draw("turned.png", {{"size", 640}, {"yaw", 100}, {"tilt", 60}}).pixels, first.pixels);

    answer(on, "starmap.make_picture", {{"system", "Harbour"}});
    const auto made = on.pack.read("pictures/suns/harbour.png");
    ASSERT_TRUE(made && *made);
    const auto sun = starspeed::formats::decode_png(
        std::span(reinterpret_cast<const std::uint8_t*>((*made)->data()), (*made)->size()));
    ASSERT_TRUE(sun);
    ASSERT_EQ(sun->pixels.size(), 128u * 128 * 4);
    EXPECT_EQ(sun->pixels[3], 0) << "its corner is not clear";
    const auto middle = (64u * 128 + 64) * 4;
    EXPECT_EQ(sun->pixels[middle + 3], 255);
    EXPECT_GT(std::max(sun->pixels[middle], sun->pixels[middle + 1]), 120);
    // It is on the map before it is saved.
    EXPECT_NE(draw("with_sun.png", {{"size", 640}}).pixels, first.pixels);
}

/// Pictures of the star map, saved where STARSPEED_STUDIO_STILLS names a folder.
TEST(StudioStarMapWindow, IsPicturedForApproval) {
    const char* const into = std::getenv("STARSPEED_STUDIO_STILLS");
    if (!into)
        GTEST_SKIP() << "STARSPEED_STUDIO_STILLS names no folder to save pictures into.";
    const fs::path out = into;
    auto on = opened(fresh("studio_star_map_stills"));
    panels_alone window(on, 1600, 900);
    window.paint();
    open_map(window, "Haven");
    auto& map = window.panels->systems()->map();
    window.save(out / "1_the_map_and_its_form.png");
    ImGuiIO& io = ImGui::GetIO();
    auto at = on_the_map(window, gaunt);
    window.rest();
    window.click(at.x, at.y);
    settle(window);
    window.save(out / "2_the_distance_between_two.png");
    window.rest();
    io.AddMousePosEvent(at.x, at.y);
    window.frame();
    io.AddMouseButtonEvent(0, true);
    window.frame();
    for (int i = 1; i <= 8; ++i) {
        io.AddMousePosEvent(at.x - static_cast<float>(i) * 14, at.y + static_cast<float>(i) * 5);
        window.frame();
    }
    window.save(out / "3_a_system_being_dragged.png");
    io.AddMouseButtonEvent(0, false);
    settle(window);
    window.save(out / "4_what_the_move_changed.png");
    ASSERT_TRUE(map.arrow);
    at = *map.arrow;
    window.rest();
    io.AddMousePosEvent(at.x, at.y);
    window.frame();
    io.AddMouseButtonEvent(0, true);
    window.frame();
    for (int i = 1; i <= 8; ++i) {
        io.AddMousePosEvent(at.x, at.y - static_cast<float>(i) * 9);
        window.frame();
    }
    window.save(out / "5_its_height_by_the_arrow.png");
    io.AddMouseButtonEvent(0, false);
    settle(window);
    at = on_the_map(window, skerry);
    io.AddKeyEvent(ImGuiMod_Shift, true);
    window.rest();
    window.click(at.x, at.y);
    io.AddKeyEvent(ImGuiMod_Shift, false);
    settle(window);
    window.save(out / "6_two_chosen_together.png");
    auto eye = map.scene->eye().eye();
    eye.tilt = 4;
    map.scene->eye().look_from(eye);
    at = on_the_map(window, skerry);
    window.drag(at, ImVec2(at.x + 40, at.y));
    window.save(out / "7_a_nearly_level_view.png");
    window.panels->open_system("Ashgate");
    eye.tilt = 90, eye.turn = 0;
    map.scene->eye().look_from(eye);
    settle(window);
    window.save(out / "8_from_above_a_system_with_a_picture.png");
}

TEST(StudioStarMapWindow, IsPicturedOnALargePackForApproval) {
    const char* const into = std::getenv("STARSPEED_STUDIO_STILLS");
    if (!into)
        GTEST_SKIP() << "STARSPEED_STUDIO_STILLS names no folder to save pictures into.";
    auto on = deep_ebb("studio_star_map_stills_ebb");
    on.draw_sun = studio::draw_sun;
    answer(on, "starmap.set",
           {{"values", {{"lines", {{"which", "near"}}}, {"grid", json::object()}}}});
    for (const char* system : {"Harbour", "Margin"})
        answer(on, "starmap.make_picture", {{"system", system}});
    panels_alone window(on, 1600, 900);
    window.paint();
    open_map(window, "Harbour");
    const auto at = on_the_map(window, 1);
    window.rest();
    window.click(at.x, at.y);
    settle(window);
    window.save(fs::path(into) / "9_a_pack_with_days_and_suns.png");
}

// ---- everything the game trades in --------------------------------------------------------------

TEST(StudioItemsWindow, AnItemIsChosenInTheListAndWithTheArrowKeys) {
    auto on = laid_out("studio_items_choose");
    panels_alone window(on, 1600, 900);
    window.panels->open_items({});
    auto& shown = *window.panels->items();
    settle(window);
    EXPECT_EQ(shown.item(), "spin_coil");
    type_key(window, ImGuiKey_DownArrow);
    EXPECT_EQ(shown.item(), "thrust_bell");
    const auto row = shown.row_place("spin_coil");
    ASSERT_TRUE(row);
    window.rest();
    window.click(row->x, row->y);
    EXPECT_EQ(shown.item(), "spin_coil");
    shown.open("Ballast ice");
    settle(window);
    EXPECT_EQ(shown.item(), "ballast_ice");
    EXPECT_NE(window.panels->why_not_played(), "");
}

TEST(StudioItemsWindow, WhatIsTypedInAFieldIsOneChangeInEveryPlaceAndAnUndoBringsItBack) {
    auto on = laid_out("studio_items_field");
    panels_alone window(on, 1600, 900);
    window.panels->open_items("ballast_ice");
    auto& shown = *window.panels->items();
    settle(window);
    const auto type_in = [&](const char* field, const char* text) {
        const auto at = shown.field_place(field);
        ASSERT_TRUE(at) << field;
        window.rest();
        window.click(at->x - 30, at->y);
        ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, true);
        type_key(window, ImGuiKey_A);
        ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, false);
        ImGui::GetIO().AddInputCharactersUTF8(text);
        settle(window);
        type_key(window, ImGuiKey_Enter);
        settle(window);
    };
    const auto told = [&] { return answer(on, "item.show", {{"item", "ballast_ice"}}); };
    const auto was = told();
    type_in("name", "Keel ice");
    EXPECT_EQ(told()["name"], "Keel ice") << window.panels->hint();
    EXPECT_EQ(shown.shown_name(), "Keel ice");
    type_in("sells vellid", "9");
    EXPECT_EQ(told()["prices"][0]["people"], was["prices"][0]["people"]);
    const auto sells = [&] {
        for (auto whole = told(); const auto& one : whole["prices"])
            if (one["people"] == "vellid")
                return one["sells"];
        return json();
    };
    EXPECT_EQ(sells(), 9) << window.panels->hint();
    answer(on, "undo");
    answer(on, "undo");
    EXPECT_EQ(told(), was);
}

TEST(StudioItemsWindow, AnItemIsAddedByItsButtonShowsWhatIsLeftAndIsRemovedAfterAYes) {
    auto on = laid_out("studio_items_new");
    panels_alone window(on, 1600, 900);
    window.panels->open_items({});
    auto& shown = *window.panels->items();
    settle(window);
    const auto press_add = [&] {
        settle(window);
        const auto at = shown.field_place("new_add");
        ASSERT_TRUE(at);
        window.rest();
        window.click(at->x, at->y);
        settle(window);
    };
    // Without words the button is not there to be pressed.
    shown.type_new({.name = "Lamp salt"});
    press_add();
    EXPECT_FALSE(shown.row_place("lamp_salt"));
    shown.type_new(
        {.name = "Lamp salt", .words = "Lamp salt: burns blue.", .picture = "ballast_ice"});
    press_add();
    ASSERT_EQ(shown.item(), "lamp_salt") << window.panels->hint();
    EXPECT_TRUE(tab_in_front("item_changes"));
    EXPECT_FALSE(answer(on, "item.show", {{"item", "lamp_salt"}})["left"].empty());
    // Without a picture of another's it has the plain one, and its form says so.
    shown.type_new({.name = "Grey salt", .words = "Grey salt: burns grey."});
    press_add();
    ASSERT_EQ(shown.item(), "grey_salt") << window.panels->hint();
    EXPECT_TRUE(
        answer(on, "item.show", {{"item", "grey_salt"}})["trade_page"]["picture_of"].is_null());
    shown.open("lamp_salt");
    settle(window);
    shown.ask_removal();
    settle(window);
    EXPECT_TRUE(tab_in_front("item_mentions"));
    EXPECT_EQ(shown.mentions()["can_be_removed"], true);
    EXPECT_FALSE(shown.remove(false));
    ASSERT_TRUE(shown.asking());
    settle(window);
    shown.answer(false);
    settle(window);
    EXPECT_TRUE(shown.row_place("lamp_salt"));
    shown.remove(false);
    shown.answer(true);
    settle(window);
    EXPECT_FALSE(shown.row_place("lamp_salt")) << window.panels->hint();
}

/// Pictures of the Items workspace, saved where STARSPEED_STUDIO_STILLS names a folder.
TEST(StudioItemsWindow, IsPicturedForApproval) {
    const char* const into = std::getenv("STARSPEED_STUDIO_STILLS");
    if (!into)
        GTEST_SKIP() << "STARSPEED_STUDIO_STILLS names no folder to save pictures into.";
    const fs::path out = into;
    auto on = laid_out("studio_items_stills");
    panels_alone window(on, 1600, 900);
    window.paint();
    window.panels->open_items("ballast_ice");
    auto& shown = *window.panels->items();
    settle(window);
    window.save(out / "1_goods_in_the_hold.png");
    studio::typed_item salt{.name = "Lamp salt",
                            .like = "ballast_ice",
                            .words = "Lamp salt: keeps a lamp burning in thin air."};
    shown.type_new(salt);
    settle(window);
    window.save(out / "2_a_new_item.png");
    shown.add(salt);
    settle(window);
    window.save(out / "3_added_and_what_is_left.png");
    shown.ask_removal();
    settle(window);
    window.save(out / "4_what_goes_with_it.png");
    shown.remove(false);
    settle(window);
    window.save(out / "5_saved_games_asked_about.png");
    shown.answer(false);
    shown.open("range_eye");
    settle(window);
    window.save(out / "6_a_part_of_the_ship.png");
    shown.open("ballast_ice");
    shown.ask_removal();
    settle(window);
    window.save(out / "7_goods_the_pack_needs.png");
}
