// Every picture of the packs' screens, made by the software executor from the frame the renderer
// tells in its layers (the planes under the meshes, the meshes, the planes over them), is the
// picture of the renderer that draws the meshes at once, byte for byte; and so is the renderer's
// own picture, whether it makes the frame whole at once or carries it into the next picture. The
// pictures: every screen the walk makes, a few ticks in, for The Long Ebb and both example packs;
// The Long Ebb's practice fight flown as tools/picture_hashes.sh flies it, with the cinematic view,
// the chart and the engine room opened from it (a picture every other tick); and each recording of
// the example packs (a picture every 8th tick of its first 2200).
#include "long_ebb_frames.h"

namespace {

using namespace long_ebb_tests;

} // namespace

TEST(long_ebb_frames, every_screen_the_walk_makes_comes_out_the_same_from_its_frame) {
    SKIP_WITHOUT_LARGE_FILES();
    checked_run c("frames_walk", game_dir);
    ASSERT_TRUE(c.run.start());
    walk_and_draw(c);
    EXPECT_GT(c.log.pictures, 20);
    EXPECT_TRUE(c.log.differences.empty()) << c.differences();
}

TEST(long_ebb_frames, the_example_packs_screens_come_out_the_same_from_their_frames) {
    for (const char* pack : {"small-trade", "small-flight"}) {
        SCOPED_TRACE(pack);
        checked_run c((std::string("frames_walk_") + pack).c_str(), examples + pack);
        ASSERT_TRUE(c.run.start());
        walk_and_draw(c);
        EXPECT_GT(c.log.pictures, 4);
        EXPECT_TRUE(c.log.differences.empty()) << c.differences();
    }
}

TEST(long_ebb_frames, the_practice_fight_and_its_views_come_out_the_same_from_their_frames) {
    SKIP_WITHOUT_LARGE_FILES();
    // (As tools/picture_hashes.sh flies it: the tug under thrust and turning, a key at tick 30.)
    const auto keys = practice_fight_keys;
    int layered = 0, over = 0, blends = 0, carried = 0, worlds = 0;
    for (const char* key : {static_cast<const char*>(nullptr), "key:f2", "key:n", "key:tab"}) {
        SCOPED_TRACE(key ? key : "cockpit");
        checked_run c("frames_fight", game_dir);
        c.run.request.species = 2;
        c.run.request.intro = false;
        ASSERT_TRUE(c.run.start());
        const auto recording = input::parse_recording(keys(key), "fight");
        ASSERT_TRUE(recording) << recording.error().message;
        games::headless_run walk(*c.run.session);
        walk.hash_pictures(true);
        c.log.where = key ? key : "cockpit";
        ASSERT_TRUE(walk.play(marked(*recording, 2)));
        EXPECT_EQ(c.log.pictures, 75);
        EXPECT_TRUE(c.log.differences.empty()) << c.differences();
        layered += c.log.layered;
        over += c.log.with_over;
        blends += c.log.with_blends;
        carried += c.log.carried;
        worlds += c.log.worlds;
    }
    // (The frames had meshes, things drawn over them, soft letters waiting on what is under them,
    // and frames carried into the next picture: each way through the over planes was taken. The
    // cockpit's and the cinematic view's frames had the world's brushes kept.)
    EXPECT_GT(layered, 50);
    EXPECT_GT(over, 50);
    EXPECT_GT(blends, 0);
    EXPECT_GT(carried, 25);
    EXPECT_GT(worlds, 100);
}

TEST(long_ebb_frames, the_example_packs_recordings_come_out_the_same_from_their_frames) {
    int layered = 0;
    for (const char* pack : {"small-trade", "small-flight"}) {
        const auto files = example_recordings(pack);
        ASSERT_FALSE(files.empty()) << pack;
        for (const auto& file : files) {
            SCOPED_TRACE(file.string());
            checked_run c("frames_recordings", examples + pack);
            const auto recording = input::parse_recording(file_text(file), file.string());
            ASSERT_TRUE(recording) << recording.error().message;
            c.run.request.intro = recording->intro;
            ASSERT_TRUE(c.run.start());
            games::headless_run walk(*c.run.session);
            walk.hash_pictures(true);
            c.log.where = file.filename().string();
            // (At most the first 2200 ticks, a picture every 8th: the long journey is the same
            // screens over again.)
            walk.play(marked(first_ticks(*recording, 2200), 8));
            EXPECT_GT(c.log.pictures, 10);
            EXPECT_TRUE(c.log.differences.empty()) << c.differences();
            layered += c.log.layered;
        }
    }
    // (small-flight's fight has meshes.)
    EXPECT_GT(layered, 0);
}

TEST(long_ebb_frames,
     small_flights_wardens_talk_shows_its_sprite_speaker_in_its_colours_and_moving) {
    // (The recording of the path to it: the 3D scene at Ashgate, its second answer, and the
    // talk with the wardens it asks for, on the plain page with Warden Oss in its scene frame.)
    checked_run c("frames_wardens_talk", examples + "small-flight");
    std::optional<games::headless_run> walk;
    auto* const talk = play_to_the_wardens_talk(c, walk);
    ASSERT_NE(talk, nullptr) << "the recording ends in a talk";
    const auto* const speaker = talk->speaker_sprite();
    ASSERT_NE(speaker, nullptr) << "the wardens' speaker is the sprite scenes/2d/warden.json names";
    EXPECT_EQ(speaker->speaker().sprite, "warden");
    std::set<int> frames;
    std::set<std::vector<std::uint8_t>> scenes;
    const auto background = games::ui::toolkit_colours()[1];
    for (int tick = 0; tick < 280; ++tick) {
        ASSERT_TRUE(walk->tick());
        ASSERT_EQ(c.run.session->screens().top(), talk) << "tick " << tick;
        frames.insert(speaker->body().frame());
        if (tick % 7 != 0)
            continue;
        const auto picture = content::to_rgba(c.run.session->draw());
        ASSERT_TRUE(picture) << picture.error().message;
        // Every colour of the frame the speaker shows is on the page, as the sprite's palette has
        // it, and the page around it keeps the toolkit's colours.
        const auto colours = speaker_colours(*speaker);
        ASSERT_GT(colours.size(), 4u);
        const auto missing = colours_missing(*picture, colours);
        EXPECT_TRUE(missing.empty()) << "tick " << tick << ": " << missing.size() << " of "
                                     << colours.size() << " colours not drawn";
        EXPECT_EQ(picture->pixels[0], background.r);
        EXPECT_EQ(picture->pixels[1], background.g);
        EXPECT_EQ(picture->pixels[2], background.b);
        // (The scene frame: the left half of the page.)
        std::vector<std::uint8_t> left;
        for (int y = 0; y < picture->height; y += 2)
            for (int x = 0; x < picture->width / 2; x += 2)
                left.push_back(picture->pixels[(static_cast<std::size_t>(y) *
                                                    static_cast<std::size_t>(picture->width) +
                                                static_cast<std::size_t>(x)) *
                                               4]);
        scenes.insert(std::move(left));
    }
    // It talks and idles: more than one frame shown, and more than one picture of the scene.
    EXPECT_GT(frames.size(), 2u);
    EXPECT_GT(scenes.size(), 2u);
    EXPECT_TRUE(c.log.differences.empty()) << c.differences();
}
