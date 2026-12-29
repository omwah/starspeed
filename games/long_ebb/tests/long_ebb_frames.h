#pragma once
// Pack runs whose renderer is checked frame by frame (see `test::twin_renderer`), and the ways the
// frame tests drive them: every screen the walk makes, The Long Ebb's practice fight as
// tools/picture_hashes.sh flies it, and the example packs' recordings.
#include "assets/frame_check.h"
#include "content/convert.h"
#include "games/common/module/front_end_requests.h"
#include "games/wide/module/screen_walk.h"
#include "games/wide/room/room_screen.h"
#include "input/recording.h"
#include "long_ebb_run.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace long_ebb_tests {

inline const std::string examples = std::string(STARSPEED_SOURCE_DIR) + "/packs/examples/";

/// A pack run whose renderer is checked (see `test::twin_renderer`).
struct checked_run {
    test::frame_check_log log;
    long_ebb_run run;

    checked_run(const char* saves, const std::string& dir) : run(fresh_dir(saves), dir) {
        run.change_services = [this](ext::registry& services) {
            services.decorate<games::present::presentation>(
                "test.frame_check",
                [this](std::unique_ptr<games::present::presentation> below)
                    -> std::unique_ptr<games::present::presentation> {
                    return std::make_unique<test::frame_check_presentation>(std::move(below), log);
                });
        };
    }

    std::string differences() const {
        std::string all;
        for (const auto& d : log.differences)
            all += d + "\n";
        return all;
    }
};

/// `recording` with a mark at every `step`th tick, after what is given at that tick.
inline input::recording marked(input::recording recording, std::uint64_t step) {
    std::vector<input::recorded_step> steps;
    std::size_t next = 0;
    for (std::uint64_t t = 0; t < recording.end; ++t) {
        for (; next < recording.steps.size() && recording.steps[next].tick <= t; ++next)
            steps.push_back(recording.steps[next]);
        if (t % step == 0) {
            input::recorded_step mark;
            mark.type = input::recorded_step::kind::mark;
            mark.tick = t;
            mark.mark = "t" + std::to_string(t);
            steps.push_back(std::move(mark));
        }
    }
    for (; next < recording.steps.size(); ++next)
        steps.push_back(recording.steps[next]);
    recording.steps = std::move(steps);
    return recording;
}

/// Puts each screen the walk makes alone on the session, and draws it at each of a few ticks.
inline void walk_and_draw(checked_run& c) {
    auto& session = *c.run.session;
    const games::common::screen_probe probe =
        [&](std::unique_ptr<games::ui::screen> made) -> std::string {
        auto& stack = session.screens();
        while (!stack.empty())
            stack.pop();
        c.log.where = std::string(made->name());
        stack.push(std::move(made));
        for (int tick = 0; tick < 4 && session.tick() && !stack.empty(); ++tick)
            session.draw();
        while (!stack.empty())
            stack.pop();
        return {};
    };
    const auto walked = games::common::walk_screens(
        *c.run.game, games::common::walk_cluster_of(c.run.files), probe);
    EXPECT_EQ(walked.not_made, 0);
}

/// The recording of the practice fight as tools/picture_hashes.sh flies it: the tug under thrust
/// and turning, `key` (if any) pressed at tick 30; 150 ticks.
inline std::string practice_fight_keys(const char* key) {
    std::string text = "starspeed-input 1\nseed 1\nintro 0\n";
    const auto at = [&](int t, const char* what) { text += std::to_string(t) + " " + what + "\n"; };
    for (int t = 0; t < 150; ++t) {
        if (t == 5)
            at(t, "down key:=");
        if (t == 8)
            at(t, "down key:left");
        if (t == 12)
            at(t, "down key:w");
        if (key && t == 30)
            at(t, (std::string("down ") + key).c_str());
        if (key && t == 31)
            at(t, (std::string("up ") + key).c_str());
        if (t == 60)
            at(t, "up key:left");
        if (t == 66)
            at(t, "down key:right");
        if (t == 100)
            at(t, "up key:right");
        if (t == 110)
            at(t, "up key:w");
    }
    return text + "150 end\n";
}

/// The example packs' recordings, by name, each pack's in order.
inline std::vector<std::filesystem::path> example_recordings(const char* pack) {
    const std::filesystem::path dir = examples + pack + "/recordings";
    std::vector<std::filesystem::path> files;
    for (const auto& e : std::filesystem::directory_iterator(dir))
        if (e.path().extension() == ".input")
            files.push_back(e.path());
    std::ranges::sort(files);
    return files;
}

/// A recording file's text.
inline std::string file_text(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

/// `recording` cut to its first `ticks` ticks.
inline input::recording first_ticks(input::recording recording, std::uint64_t ticks) {
    recording.end = std::min<std::uint64_t>(recording.end, ticks);
    std::erase_if(recording.steps, [&](const input::recorded_step& step) {
        return step.tick >= recording.end;
    });
    return recording;
}

/// small-flight's recording that ends in the wardens' talk at Ashgate (recordings/ashgate.input:
/// the 3D scene there, its second answer, and the talk it asks for), played in `c` to its end with
/// its seed, as the launcher's --replay plays it, by `walk` (made here); the talk on top, or null
/// if it is not.
inline games::screens::conversation_screen*
play_to_the_wardens_talk(checked_run& c, std::optional<games::headless_run>& walk) {
    const auto file = std::filesystem::path(examples) / "small-flight/recordings/ashgate.input";
    const auto recording = input::parse_recording(file_text(file), file.string());
    EXPECT_TRUE(recording) << recording.error().message;
    if (!recording)
        return nullptr;
    c.run.request.intro = recording->intro;
    EXPECT_TRUE(c.run.start());
    if (!c.run.session)
        return nullptr;
    c.run.host->random().seed(recording->seed);
    c.log.where = file.filename().string();
    walk.emplace(*c.run.session);
    EXPECT_TRUE(walk->play(*recording));
    return dynamic_cast<games::screens::conversation_screen*>(c.run.session->screens().top());
}

/// small-trade's recording that enters the room of its lamp wheel from Pell's talk
/// (recordings/wheel.input), played in `c` to its tick `until` with its seed, by `walk` (made
/// here); the room on top, or null if it is not.
inline games::room::screen* play_to_the_lamp_wheel(checked_run& c,
                                                   std::optional<games::headless_run>& walk,
                                                   std::uint64_t until,
                                                   const char* played = "wheel.input") {
    const auto file = std::filesystem::path(examples) / "small-trade/recordings" / played;
    auto recording = input::parse_recording(file_text(file), file.string());
    EXPECT_TRUE(recording) << recording.error().message;
    if (!recording)
        return nullptr;
    std::erase_if(recording->steps,
                  [until](const input::recorded_step& s) { return s.tick >= until; });
    recording->end = until;
    c.run.request.intro = recording->intro;
    EXPECT_TRUE(c.run.start());
    if (!c.run.session)
        return nullptr;
    c.run.host->random().seed(recording->seed);
    c.log.where = file.filename().string();
    walk.emplace(*c.run.session);
    EXPECT_TRUE(walk->play(*recording));
    return dynamic_cast<games::room::screen*>(c.run.session->screens().top());
}

/// The colours of the frame the speaker shows now (its body's, from its sheet's palette, colour 0
/// clear), each as 0xRRGGBB; with `above`, only those it has above that row of the scene. Of a
/// frame in full colour, the solid colours that are the same a pixel around: at another size,
/// smoothly, those are still there.
inline std::set<std::uint32_t> speaker_colours(const games::screens::sprite_speaker_view& view,
                                               std::optional<int> above = std::nullopt) {
    const auto& sheet = *view.speaker().sheet;
    std::set<std::uint32_t> out;
    const int frame = view.body().frame();
    if (frame < 0 || static_cast<std::size_t>(frame) >= sheet.frames.size())
        return out;
    const auto& f = sheet.frames[static_cast<std::size_t>(frame)];
    const int top = view.speaker().at_y - f.origin_y;
    if (f.picture.format == content::pixel_format::rgba8) {
        const auto pixel = [&](int x, int y) {
            const auto* p = &f.picture.pixels[(static_cast<std::size_t>(y) *
                                                   static_cast<std::size_t>(f.picture.width) +
                                               static_cast<std::size_t>(x)) *
                                              4];
            return std::array<std::uint8_t, 4>{p[0], p[1], p[2], p[3]};
        };
        for (int y = 1; y + 1 < f.picture.height && (!above || top + f.part_y + y + 1 < *above);
             ++y)
            for (int x = 1; x + 1 < f.picture.width; ++x) {
                const auto c = pixel(x, y);
                bool same = c[3] == 255;
                for (int k = 0; k < 9 && same; ++k)
                    same = pixel(x - 1 + k % 3, y - 1 + k / 3) == c;
                if (same)
                    out.insert(std::uint32_t{c[0]} << 16 | std::uint32_t{c[1]} << 8 | c[2]);
            }
        return out;
    }
    if (!sheet.palette)
        return out;
    const auto width = static_cast<std::size_t>(std::max(1, f.picture.width));
    for (std::size_t i = 0; i < f.picture.pixels.size(); ++i) {
        const auto index = f.picture.pixels[i];
        if (index != 0 && (!above || top + static_cast<int>(i / width) < *above)) {
            const auto& c = sheet.palette->colors[index];
            out.insert(std::uint32_t{c.r} << 16 | std::uint32_t{c.g} << 8 | c.b);
        }
    }
    return out;
}

/// Of `colours`, those that no pixel of the RGBA picture `picture` has.
inline std::set<std::uint32_t> colours_missing(const content::image& picture,
                                               std::set<std::uint32_t> colours) {
    for (std::size_t i = 0; i + 3 < picture.pixels.size() && !colours.empty(); i += 4)
        colours.erase(std::uint32_t{picture.pixels[i]} << 16 |
                      std::uint32_t{picture.pixels[i + 1]} << 8 | picture.pixels[i + 2]);
    return colours;
}

} // namespace long_ebb_tests
