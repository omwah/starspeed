// The maker of videos of 3D scenes (see the header).
#include "video_command.h"

#include <algorithm>
#include <cctype>

#ifdef STARSPEED_HAVE_SDL
#include "audio/cue_map.h"
#include "audio/mixer.h"
#include "formats/modern/png.h"
#include "games/common/present/presentation.h"
#include "games/common/session.h"
#include "games/wide/scene3d/scene3d_director.h"
#include "games/wide/scene3d/scene3d_screen.h"
#include "platform/child_process.h"
#ifdef STARSPEED_HAVE_GPU
#include "platform/gpu.h"

#include <SDL3/SDL.h>
#endif

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <system_error>
#endif

namespace starspeed::launcher {

namespace fs = std::filesystem;

namespace {

std::string lower(std::string text) {
    for (auto& c : text)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

std::string utf8(const fs::path& path) {
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

std::string ending_of(const fs::path& path) {
    return lower(utf8(path.extension()));
}

} // namespace

std::optional<video_size> video_size_named(std::string_view name) {
    const auto wanted = lower(std::string(name));
    if (wanted == "720p")
        return video_size{1280, 720};
    if (wanted == "1080p")
        return video_size{1920, 1080};
    if (wanted == "1440p")
        return video_size{2560, 1440};
    if (wanted == "4k" || wanted == "2160p")
        return video_size{3840, 2160};
    return std::nullopt;
}

video_size video_drawing_size(const video_request& request, video_size own) {
    const auto wanted = video_size_named(request.size).value_or(video_size{1920, 1080});
    if (own.width <= 0 || own.height <= 0)
        return wanted;
    // (The picture is fitted into the video, so the side that fills it first decides.)
    int times = 1;
    while (times < 16 && own.width * times < wanted.width && own.height * times < wanted.height)
        ++times;
    return {own.width * times, own.height * times};
}

std::string video_refusal(const video_request& request) {
    const auto ending = ending_of(request.out);
    if (ending != ".mp4" && ending != ".mkv" && ending != ".mov" && ending != ".png")
        return "The file of --video must end in .mp4, .mkv or .mov for a video, or in .png for "
               "one picture, for example --video launch.mp4.";
    if (!video_size_named(request.size))
        return "'" + request.size +
               "' is not a size of video. The sizes are 720p, 1080p, 1440p and 4k, for example "
               "--video-size 1440p.";
    if (request.fps != 30 && request.fps != 60)
        return "A video has 30 or 60 frames a second, for example --video-fps 30.";
    return {};
}

#ifndef STARSPEED_HAVE_SDL

int make_video(const video_stage&, const video_request&) {
    std::fputs("This copy of the program was built without SDL3, so it cannot make videos.\n",
               stderr);
    return 1;
}

#else

namespace {

/// How long FFmpeg is waited for where it only reads and writes files.
constexpr std::chrono::hours longest_file_work{2};

/// A scene nothing ends is stopped after this many seconds of the game.
constexpr long long most_seconds = 20 * 60;

/// The FFmpeg program: STARSPEED_FFMPEG's, else the one beside this program, else the system's.
/// Empty where none runs.
std::string find_ffmpeg() {
    std::vector<std::string> tried;
    if (const char* named = std::getenv("STARSPEED_FFMPEG"); named && *named)
        tried = {named};
    else {
        const auto own = platform::own_program();
        if (!own.empty()) {
            const fs::path self{std::u8string(own.begin(), own.end())};
#ifdef _WIN32
            const fs::path beside = self.parent_path() / "ffmpeg.exe";
#else
            const fs::path beside = self.parent_path() / "ffmpeg";
#endif
            std::error_code error;
            if (fs::is_regular_file(beside, error))
                tried.push_back(utf8(beside));
        }
        tried.emplace_back("ffmpeg");
    }
    for (const auto& one : tried) {
        const auto ran = platform::run_child(
            {one, "-hide_banner", "-loglevel", "quiet", "-version"}, {}, std::chrono::minutes(1));
        if (ran && *ran == 0)
            return one;
    }
    return {};
}

constexpr const char* no_ffmpeg =
    "Videos are written with the FFmpeg program, which was not found. Install FFmpeg (on Linux, "
    "the package ffmpeg; on Windows, 'winget install ffmpeg', or put ffmpeg.exe in the folder of "
    "starspeed.exe), or set STARSPEED_FFMPEG to the program's full path.";

/// The arguments of the filter that brings the drawn picture to the video's size.
std::string fitted(const video_size& to) {
    const auto w = std::to_string(to.width), h = std::to_string(to.height);
    return "scale=" + w + ":" + h +
           ":force_original_aspect_ratio=decrease:flags=lanczos:out_color_matrix=bt709:out_range=tv"
           ",pad=" +
           w + ":" + h + ":(ow-iw)/2:(oh-ih)/2";
}

/// Draws the session's pictures: on the graphics card where there is one that will, else on the
/// processor.
class artist {
public:
    artist(const video_stage& stage, const video_request& request) : stage_(stage) {
        if (request.software) {
            by_ = "the processor, as asked";
            return;
        }
#ifdef STARSPEED_HAVE_GPU
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen"); // (no window is made)
        auto opened = platform::open_gpu();
        if (!opened) {
            by_ = "the processor (no graphics card could be used: " + opened.error().message + ")";
            return;
        }
        const auto name = lower((*opened)->name());
        if (!request.card_asked && (name.find("llvmpipe") != std::string::npos ||
                                    name.find("swiftshader") != std::string::npos)) {
            by_ = "the processor (this machine has no graphics card that Vulkan can use)";
            return;
        }
        stage_.drawing.use_gpu(*opened);
        auto made = platform::make_offscreen_executor(*opened);
        if (!made) {
            stage_.drawing.use_gpu(nullptr);
            by_ = "the processor (the graphics card cannot be drawn on: " + made.error().message +
                  ")";
            return;
        }
        gpu_ = *opened;
        executor_ = std::move(*made);
        stage_.session.describe_frames(true);
        by_ = "the graphics card (" + gpu_->name() + ")";
#else
        by_ = "the processor (this build has no graphics card path)";
#endif
    }
    ~artist() { give_up(); }
    artist(const artist&) = delete;
    artist& operator=(const artist&) = delete;

    /// The picture `part` of the way to the last tick, RGBA; good until the next.
    const content::image& draw(std::int32_t part) {
#ifdef STARSPEED_HAVE_GPU
        if (executor_) {
            std::string why;
            if (const auto done = executor_->present(stage_.session.draw_frame(part)); !done)
                why = done.error().message;
            else if (auto read = executor_->picture(); !read)
                why = read.error().message;
            else {
                read_ = std::move(*read);
                return read_;
            }
            std::fprintf(stderr,
                         "video: the graphics card stopped drawing (%s); the processor goes on\n",
                         why.c_str());
            give_up();
            by_ = "the graphics card at first, then the processor";
        }
#endif
        return stage_.session.draw(part);
    }
    const std::string& by() const { return by_; }

private:
    void give_up() {
#ifdef STARSPEED_HAVE_GPU
        if (!executor_)
            return;
        executor_.reset();
        stage_.session.describe_frames(false);
        stage_.drawing.use_gpu(nullptr);
        gpu_.reset();
#endif
    }

    const video_stage& stage_;
    std::string by_;
#ifdef STARSPEED_HAVE_GPU
    std::shared_ptr<render::gpu_surface> gpu_;
    std::shared_ptr<platform::offscreen_executor> executor_;
    content::image read_;
#endif
};

games::scene3d::screen* scene_of(games::session& session) {
    auto& stack = session.screens();
    return stack.empty() ? nullptr : dynamic_cast<games::scene3d::screen*>(stack.top());
}

/// The scene played a tick at a time with nobody there: what waits for the player is given time
/// to be read, then answered; and the sound of each tick is mixed as it goes.
class performance {
public:
    performance(const video_stage& stage, const video_request& request)
        : stage_(stage), answers_(request.answers) {}

    /// Runs one tick; false where the scene has ended.
    bool tick() {
        answer();
        if (!stage_.session.tick() || stage_.session.screens().empty())
            return false;
        ++ran_;
        if (stage_.sound && stage_.mixed) {
            stage_.sound->tick();
            const auto to = ran_ * video_sound_rate / stage_.tick_rate;
            const auto from = static_cast<long long>(samples_.size() / 2);
            samples_.resize(static_cast<std::size_t>(to) * 2);
            stage_.mixed->render(std::span(samples_).subspan(static_cast<std::size_t>(from) * 2),
                                 video_sound_rate);
        }
        return true;
    }
    long long ran() const { return ran_; }
    std::vector<std::int16_t>& samples() { return samples_; }

private:
    void answer() {
        auto* const screen = scene_of(stage_.session);
        if (!screen || !screen->asks_player()) {
            held_ = 0;
            return;
        }
        auto& scene = screen->scene();
        std::size_t letters = 0;
        for (const auto* said : scene.sayings(scene.shown_tick()))
            letters += said->text.size();
        const auto& choice = scene.choice();
        if (choice)
            for (const auto& words : choice->answers)
                letters += words.size();
        // (Two seconds, and one for each fifteen letters, ten at most.)
        const long long wait = std::min<long long>(
            10 * stage_.tick_rate,
            2 * stage_.tick_rate + static_cast<long long>(letters) * stage_.tick_rate / 15);
        if (++held_ < wait)
            return;
        held_ = 0;
        if (!choice) {
            scene.press_key();
            return;
        }
        int number = choice->fallback;
        if (answered_ < answers_.size()) {
            const int given = answers_[answered_++];
            if (choice->shown_as(given) >= 0)
                number = given;
        }
        scene.answer(number);
    }

    const video_stage& stage_;
    std::vector<int> answers_;
    std::size_t answered_ = 0;
    long long ran_ = 0, held_ = 0;
    std::vector<std::int16_t> samples_;
};

bool write_wav(const fs::path& path, std::span<const std::int16_t> samples) {
    std::ofstream out(path, std::ios::binary);
    const auto put = [&out](std::uint32_t value, int bytes) {
        for (int i = 0; i < bytes; ++i)
            out.put(static_cast<char>((value >> (8 * i)) & 0xFF));
    };
    const auto data = static_cast<std::uint32_t>(samples.size() * 2);
    out.write("RIFF", 4), put(36 + data, 4), out.write("WAVEfmt ", 8);
    put(16, 4), put(1, 2), put(2, 2), put(video_sound_rate, 4), put(video_sound_rate * 4, 4);
    put(4, 2), put(16, 2), out.write("data", 4), put(data, 4);
    for (const auto s : samples)
        put(static_cast<std::uint16_t>(s), 2);
    return static_cast<bool>(out.flush());
}

/// The files a video is made in beside `out`, taken away again however it ends.
struct working_files {
    fs::path pictures, sound, whole;
    explicit working_files(const fs::path& out) {
        const auto beside = [&out](const std::string& tail) {
            fs::path name = out.stem();
            name += fs::path(tail);
            return out.parent_path() / name;
        };
        const auto ending = utf8(out.extension());
        pictures = beside(".making-pictures" + ending);
        sound = beside(".making-sound.wav");
        whole = beside(".making" + ending);
    }
    ~working_files() {
        std::error_code ignored;
        fs::remove(pictures, ignored);
        fs::remove(sound, ignored);
        fs::remove(whole, ignored);
    }
    working_files(const working_files&) = delete;
    working_files& operator=(const working_files&) = delete;
};

int refuse(const std::string& words) {
    std::fprintf(stderr, "%s\n", words.c_str());
    return 1;
}

std::string cannot_write(const fs::path& out) {
    return "The file " + utf8(out) +
           " could not be written. Check that its folder exists, can be written to and has room.";
}

int make_still(const video_stage& stage, const video_request& request) {
    const auto size = *video_size_named(request.size);
    performance scene(stage, request);
    artist drawn(stage, request);
    while (scene.ran() <= request.still_tick)
        if (!scene.tick())
            return refuse("The scene ended before tick " + std::to_string(request.still_tick) +
                          ", after " + std::to_string(scene.ran()) +
                          " ticks, so there is no "
                          "picture of it. Give a smaller tick.");
    const auto& picture = drawn.draw(65536);
    const working_files files(request.out);
    auto png = formats::encode_png(picture);
    if (!png)
        return refuse(png.error().message);
    // (Drawn larger than asked, or of another shape: FFmpeg brings it to the size.)
    const bool fits = picture.width == size.width && picture.height == size.height;
    const auto& first = fits ? request.out : files.pictures;
    {
        std::ofstream out(first, std::ios::binary);
        if (!out.write(reinterpret_cast<const char*>(png->data()),
                       static_cast<std::streamsize>(png->size())))
            return refuse(cannot_write(request.out));
    }
    if (!fits) {
        const auto ffmpeg = find_ffmpeg();
        if (ffmpeg.empty())
            return refuse(no_ffmpeg);
        const auto ran = platform::run_child(
            {ffmpeg, "-hide_banner", "-loglevel", "error", "-y", "-i", utf8(files.pictures), "-vf",
             fitted(size) + ",format=rgb24", "-frames:v", "1", "-update", "1", utf8(request.out)},
            {}, longest_file_work);
        if (!ran || *ran != 0)
            return refuse(cannot_write(request.out));
    }
    std::printf("wrote %s (tick %lld, %dx%d, drawn by %s)\n", utf8(request.out).c_str(),
                request.still_tick, size.width, size.height, drawn.by().c_str());
    return 0;
}

} // namespace

int make_video(const video_stage& stage, const video_request& request) {
    if (!scene_of(stage.session))
        return refuse("--video makes videos of 3D scenes: give the scene with --scene3d, for "
                      "example --scene3d launch --video launch.mp4.");
    if (ending_of(request.out) == ".png")
        return make_still(stage, request);

    // (Looked for before anything is drawn.)
    const auto ffmpeg = find_ffmpeg();
    if (ffmpeg.empty())
        return refuse(no_ffmpeg);
    const auto size = *video_size_named(request.size);
    const auto began = std::chrono::steady_clock::now();
    const working_files files(request.out);
    // (Frames fall between the game's ticks: the scene is drawn part of the way there.)
    scene_of(stage.session)->draw_between_ticks(true);

    performance scene(stage, request);
    artist drawn(stage, request);
    const long long rate = stage.tick_rate, fps = request.fps;
    const long long most = request.most_ticks.value_or(most_seconds * rate);
    std::unique_ptr<platform::fed_child> encoder;
    int width = 0, height = 0;
    long long frames = 0;
    bool ended = false;
    for (;; ++frames) {
        // Frame `frames` shows the scene at tick `frames` * rate / fps, between the tick before
        // and the tick at or after it.
        const long long at = frames * rate;
        const long long next = (at + fps - 1) / fps;
        while (!ended && scene.ran() <= next && scene.ran() < most)
            ended = !scene.tick();
        if (scene.ran() <= next)
            break;
        const auto part = at % fps == 0
                              ? std::int32_t{65536}
                              : static_cast<std::int32_t>((at - (next - 1) * fps) * 65536 / fps);
        const auto& picture = drawn.draw(part);
        if (!encoder) {
            width = picture.width;
            height = picture.height;
            const auto probed = platform::run_child(
                {ffmpeg, "-hide_banner", "-loglevel", "quiet", "-f", "lavfi", "-i",
                 "color=size=64x64:duration=0.04", "-c:v", "libx264", "-f", "null", "-"},
                {}, std::chrono::minutes(1));
            std::vector<std::string> args{ffmpeg,
                                          "-hide_banner",
                                          "-loglevel",
                                          "error",
                                          "-y",
                                          "-f",
                                          "rawvideo",
                                          "-pix_fmt",
                                          "rgba",
                                          "-s",
                                          std::to_string(width) + "x" + std::to_string(height),
                                          "-r",
                                          std::to_string(fps),
                                          "-i",
                                          "pipe:0",
                                          "-vf",
                                          fitted(size) + ",format=yuv420p"};
            if (probed && *probed == 0)
                args.insert(args.end(), {"-c:v", "libx264", "-preset", "medium", "-crf", "18"});
            else
                args.insert(args.end(), {"-c:v", "mpeg4", "-q:v", "3"});
            args.insert(args.end(), {"-color_primaries", "bt709", "-color_trc", "bt709",
                                     "-colorspace", "bt709", utf8(files.pictures)});
            auto started = platform::fed_child::start(args);
            if (!started)
                return refuse("FFmpeg could not be started: " + started.error().message + ".");
            encoder = std::move(*started);
        }
        if (picture.width != width || picture.height != height || !encoder->write(picture.pixels))
            return refuse("FFmpeg stopped before the video was done (what it said is above). " +
                          cannot_write(request.out));
        if (frames % fps == 0) {
            std::printf("video: %lld s made\n", frames / fps);
            std::fflush(stdout);
        }
    }
    if (!encoder)
        return refuse("The scene ended before its first picture, so there is no video.");
    const auto encoded = encoder->finish();
    if (!encoded || *encoded != 0)
        return refuse("FFmpeg could not write the pictures (what it said is above). " +
                      cannot_write(request.out));

    std::error_code error;
    fs::path made = files.pictures;
    if (stage.sound && stage.mixed) {
        // The sound is as long as the pictures, to the sample, and does not stop with a click.
        auto& samples = scene.samples();
        samples.resize(static_cast<std::size_t>(frames * video_sound_rate / fps) * 2);
        const std::size_t tail = std::min<std::size_t>(video_sound_rate / 10, samples.size() / 2);
        for (std::size_t i = 0; i < tail; ++i)
            for (std::size_t side = 0; side < 2; ++side) {
                auto& s = samples[samples.size() - 2 * (i + 1) + side];
                s = static_cast<std::int16_t>(s * static_cast<long long>(i) /
                                              static_cast<long long>(tail));
            }
        if (!write_wav(files.sound, samples))
            return refuse(cannot_write(request.out));
        std::vector<std::string> args{
            ffmpeg, "-hide_banner",    "-loglevel", "error", "-y",   "-i",  utf8(files.pictures),
            "-i",   utf8(files.sound), "-c:v",      "copy",  "-c:a", "aac", "-b:a",
            "192k"};
        if (ending_of(request.out) != ".mkv")
            args.insert(args.end(), {"-movflags", "+faststart"});
        args.push_back(utf8(files.whole));
        const auto joined = platform::run_child(args, {}, longest_file_work);
        if (!joined || *joined != 0)
            return refuse("FFmpeg could not join the sound to the pictures (what it said is "
                          "above). " +
                          cannot_write(request.out));
        made = files.whole;
    }
    fs::rename(made, request.out, error);
    if (error)
        return refuse(cannot_write(request.out));
    if (!ended && !request.most_ticks)
        std::printf("video: the scene had not ended after %lld minutes, so the video stops there\n",
                    most_seconds / 60);
    const double took =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
    std::printf("wrote %s (%.1f s, %lld frames, %dx%d at %lld a second, %s, drawn by %s, in %.0f "
                "s)\n",
                utf8(request.out).c_str(), static_cast<double>(frames) / static_cast<double>(fps),
                frames, size.width, size.height, fps, stage.sound ? "with sound" : "with no sound",
                drawn.by().c_str(), took);
    return 0;
}

#endif

} // namespace starspeed::launcher
