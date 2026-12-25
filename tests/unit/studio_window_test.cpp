// starspeed-studio's window: the playlist's tracks are what the game's log says; its preview shows
// the pictures the game itself draws, after going back in time too, and shows a change before it
// is saved; and the window can be drawn with no display.
#include "engine/platform/gpu.h"
#include "run_program.h"
#include "studio/core/commands.h"
#include "studio/core/preview.h"
#include "studio/window/app.h"
#include "studio/window/stage.h"
#include "studio/window/strings.h"
#include "studio/window/timeline.h"
#include "temp_root.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <iterator>
#include <nlohmann/json.hpp>
#include <regex>
#include <string>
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
    explicit panels_alone(studio::studio_session& on) {
        surface_ = SDL_CreateSurface(1280, 800, SDL_PIXELFORMAT_RGBA32);
        renderer_ = SDL_CreateSoftwareRenderer(surface_);
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures; // (nothing is drawn)
        io.DisplaySize = ImVec2(1280, 800);
        const auto fonts = studio::set_theme(source / "app/studio/fonts");
        panels = std::make_unique<studio::app>(on, nullptr, renderer_, nullptr);
        panels->font = fonts;
    }
    ~panels_alone() {
        panels.reset();
        ImGui::DestroyContext();
        SDL_DestroyRenderer(renderer_);
        SDL_DestroySurface(surface_);
    }
    void frame() {
        ImGui::GetIO().DeltaTime = 1.0f / 60;
        ImGui::NewFrame();
        panels->frame();
        ImGui::Render();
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
    std::unique_ptr<studio::app> panels;

private:
    SDL_Surface* surface_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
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

TEST(StudioWords, EveryKeyTheWindowAsksForHasEnglish) {
    const std::regex key(
        "\"(?!clip\\.add\")((app|menu|workspace|button|transport|check|browser|preview|inspector|"
        "playlist|track|"
        "hint|close|error|edit|row|add|clip|new|label|rooms|step|op|facing)\\.[a-z_]+)\"");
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
    for (const char* panel : {"browser", "preview", "inspector", "playlist", "talks", "graph",
                              "words", "call", "line", "things", "room", "room_inspector"})
        EXPECT_TRUE(studio::has_words(std::string("panel.") + panel)) << panel;
}

TEST(StudioWords, AKeyALanguageHasNotIsShownInEnglish) {
    const auto dir = fresh("studio_words");
    std::ofstream(dir / "xx.json") << R"({"menu.file": "Fichier", "check.one": "{0} chose"})";
    ASSERT_TRUE(studio::load_language(dir, "xx"));
    EXPECT_EQ(studio::tr("menu.file"), "Fichier");
    EXPECT_EQ(studio::tr("menu.edit"), "Edit");
    EXPECT_EQ(studio::tr("check.one", {"1"}), "1 chose");
    EXPECT_EQ(studio::tr("no.such_key"), "no.such_key");
    std::ofstream(dir / "yy.json") << "[1]";
    const auto bad = studio::load_language(dir, "yy");
    ASSERT_FALSE(bad);
    EXPECT_EQ(bad.error().message,
              "Can't read the language file yy.json. It must be a JSON object that pairs each "
              "text's key with its translation, like {\"key\": \"text\"}.");
    EXPECT_EQ(studio::tr("menu.file"), "Fichier"); // (left as it was)
    EXPECT_FALSE(studio::load_language(dir, "../x"));
    ASSERT_TRUE(studio::load_language(dir, "en"));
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
    panels_alone window(on);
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
    const auto done = studio::load_language(dir, "fr");
    ASSERT_FALSE(done);
    EXPECT_NE(done.error().message.find("There is no language file fr.json, so the window is "
                                        "shown in English."),
              std::string::npos)
        << done.error().message;
    EXPECT_EQ(studio::tr("menu.file"), "File");
    EXPECT_TRUE(studio::load_language(dir, "en"));
    EXPECT_TRUE(studio::load_language(dir, ""));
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
