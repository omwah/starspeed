// The maker of videos of 3D scenes (see the header).
#include "video_command.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <vector>

#ifdef STARSPEED_HAVE_SDL
#include "audio/cue_map.h"
#include "audio/mixer.h"
#include "core/words.h"
#include "formats/modern/png.h"
#include "games/common/present/presentation.h"
#include "games/common/session.h"
#include "games/wide/scene3d/scene3d_director.h"
#include "games/wide/scene3d/scene3d_screen.h"
#include "platform/child_process.h"
#ifdef STARSPEED_HAVE_GPU
#include "platform/gpu.h"
#endif

#include <SDL3/SDL.h>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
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

std::optional<content::image> fitted_picture(const content::image& picture, video_size to) {
    const auto bytes = [](int width, int height) {
        return static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4;
    };
    if (picture.width <= 0 || picture.height <= 0 || to.width <= 0 || to.height <= 0 ||
        picture.format != content::pixel_format::rgba8 ||
        picture.pixels.size() != bytes(picture.width, picture.height))
        return std::nullopt;
    content::image out;
    out.width = to.width, out.height = to.height;
    out.format = content::pixel_format::rgba8;
    out.pixels.assign(bytes(to.width, to.height), 0);
    for (std::size_t i = 3; i < out.pixels.size(); i += 4)
        out.pixels[i] = 255;
    // (The side that fills it first decides.)
    const auto w = static_cast<std::int64_t>(picture.width), h = std::int64_t{picture.height};
    const bool across = w * to.height >= h * to.width;
    const auto wide =
        across ? std::int64_t{to.width} : std::max<std::int64_t>(1, w * to.height / h);
    const auto high =
        across ? std::max<std::int64_t>(1, h * to.width / w) : std::int64_t{to.height};
    const auto left = (to.width - wide) / 2, top = (to.height - high) / 2;
    // Where the middle of the pixel `i` of `n` falls among `of` pixels: the two it lies between,
    // and how far it is to the second, in 256ths.
    struct place {
        std::int64_t first, second, part;
    };
    const auto place_of = [](std::int64_t i, std::int64_t n, std::int64_t of) -> place {
        const auto at =
            std::clamp<std::int64_t>(((2 * i + 1) * of * 128) / n - 128, 0, (of - 1) * 256);
        return {at / 256, std::min(at / 256 + 1, of - 1), at % 256};
    };
    std::vector<place> columns;
    for (std::int64_t x = 0; x < wide; ++x)
        columns.push_back(place_of(x, wide, w));
    for (std::int64_t y = 0; y < high; ++y) {
        const auto row = place_of(y, high, h);
        const auto* const upper = picture.pixels.data() + row.first * w * 4;
        const auto* const lower = picture.pixels.data() + row.second * w * 4;
        auto* put = out.pixels.data() + ((top + y) * to.width + left) * 4;
        for (const auto& column : columns) {
            for (int c = 0; c < 3; ++c) {
                const auto mixed = [&](const std::uint8_t* from) {
                    return from[column.first * 4 + c] * (256 - column.part) +
                           from[column.second * 4 + c] * column.part;
                };
                put[c] = static_cast<std::uint8_t>(
                    (mixed(upper) * (256 - row.part) + mixed(lower) * row.part + 32768) / 65536);
            }
            put += 4;
        }
    }
    return out;
}

video_size video_pictures_size(video_size said, video_size first) {
    return said.width >= first.width && said.height >= first.height ? said : first;
}

std::string video_refusal(const video_request& request) {
    const auto ending = ending_of(request.out);
    if (ending != ".mp4" && ending != ".mkv" && ending != ".mov" && ending != ".png")
        return core::tr("video_command.file_video_must_end_mp4");
    if (!video_size_named(request.size))
        return core::tr("video_command.not_size_video_sizes_720p", {request.size});
    if (request.fps != 30 && request.fps != 60)
        return core::tr("video_command.video_has_30_60_frames");
    if (request.most_ticks && *request.most_ticks > longest_video_seconds * 70)
        return core::tr("video_command.video_most_6_hours_long",
                        {std::to_string(longest_video_seconds * 70)});
    return {};
}

#ifndef STARSPEED_HAVE_SDL

int make_video(const video_stage&, const video_request&) {
    std::fputs(core::tr("video_command.copy_program_built_without_sdl3").c_str(), stderr);
    return 1;
}

#else

namespace {

/// How long FFmpeg is waited for where it only reads and writes files.
constexpr std::chrono::hours longest_file_work{2};

/// A scene nothing ends is stopped after this many seconds of the game.
constexpr long long most_seconds = 20 * 60;

/// Set once the program has been told to stop.
volatile std::sig_atomic_t told_to_stop = 0;

extern "C" void on_stop_signal(int) {
    told_to_stop = 1;
}

/// From here on, being told to stop is noticed between two pictures, so that FFmpeg is stopped
/// and the working files are taken away.
void listen_for_stop() {
    // (SDL would turn the signals into events that nobody here reads.)
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    std::signal(SIGINT, on_stop_signal);
    std::signal(SIGTERM, on_stop_signal);
#ifdef SIGHUP
    std::signal(SIGHUP, on_stop_signal);
#endif
#ifdef SIGBREAK
    std::signal(SIGBREAK, on_stop_signal);
#endif
}

constexpr const char* given_up = "video_command.given_up";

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

constexpr const char* no_ffmpeg = "video_command.no_ffmpeg";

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
            by_ = core::tr("video_command.processor_asked");
            return;
        }
#ifdef STARSPEED_HAVE_GPU
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen"); // (no window is made)
        auto opened = platform::open_gpu();
        if (!opened) {
            by_ = core::tr("video_command.processor_no_graphics_card_could",
                           {opened.error().message});
            return;
        }
        const auto name = lower((*opened)->name());
        if (!request.card_asked && (name.find("llvmpipe") != std::string::npos ||
                                    name.find("swiftshader") != std::string::npos)) {
            by_ = core::tr("video_command.processor_machine_has_no_graphics");
            return;
        }
        stage_.drawing.use_gpu(*opened);
        auto made = platform::make_offscreen_executor(*opened);
        if (!made) {
            stage_.drawing.use_gpu(nullptr);
            by_ = core::tr("video_command.processor_graphics_card_cannot_drawn",
                           {made.error().message});
            return;
        }
        gpu_ = *opened;
        executor_ = std::move(*made);
        stage_.session.describe_frames(true);
        by_ = "the graphics card (" + gpu_->name() + ")";
#else
        by_ = core::tr("video_command.processor_build_has_no_graphics");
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

/// The sound of a video, written to a WAV file as it is mixed: only the last second is held, so
/// that the end can be cut to the pictures' length and faded.
class wav_file {
public:
    bool open(const fs::path& path) {
        out_.open(path, std::ios::binary);
        header(0);
        return static_cast<bool>(out_);
    }
    /// Adds samples, two sides after each other.
    void add(std::span<const std::int16_t> samples) {
        held_.insert(held_.end(), samples.begin(), samples.end());
        constexpr std::size_t keep = video_sound_rate * 2;
        if (held_.size() > keep * 2)
            write(held_.size() - keep);
    }
    /// Ends the file at `frames` frames of sound, the last tenth of a second faded out.
    bool finish(long long frames) {
        const auto wanted = std::max<long long>(0, frames * 2 - written_);
        held_.resize(static_cast<std::size_t>(wanted));
        const std::size_t tail = std::min<std::size_t>(video_sound_rate / 10, held_.size() / 2);
        for (std::size_t i = 0; i < tail; ++i)
            for (std::size_t side = 0; side < 2; ++side) {
                auto& s = held_[held_.size() - 2 * (i + 1) + side];
                s = static_cast<std::int16_t>(s * static_cast<long long>(i) /
                                              static_cast<long long>(tail));
            }
        write(held_.size());
        out_.seekp(0);
        header(static_cast<std::uint32_t>(written_ * 2));
        out_.close();
        return !out_.fail();
    }

private:
    void put(std::uint32_t value, int bytes) {
        for (int i = 0; i < bytes; ++i)
            out_.put(static_cast<char>((value >> (8 * i)) & 0xFF));
    }
    void header(std::uint32_t data) {
        out_.write("RIFF", 4), put(36 + data, 4), out_.write("WAVEfmt ", 8);
        put(16, 4), put(1, 2), put(2, 2), put(video_sound_rate, 4), put(video_sound_rate * 4, 4);
        put(4, 2), put(16, 2), out_.write("data", 4), put(data, 4);
    }
    void write(std::size_t samples) {
        for (std::size_t i = 0; i < samples; ++i)
            put(static_cast<std::uint16_t>(held_[i]), 2);
        held_.erase(held_.begin(), held_.begin() + static_cast<std::ptrdiff_t>(samples));
        written_ += static_cast<long long>(samples);
    }

    std::ofstream out_;
    std::vector<std::int16_t> held_;
    long long written_ = 0; ///< samples written, both sides counted
};

/// The scene played a tick at a time with nobody there: what waits for the player is given time
/// to be read, then answered; and the sound of each tick is mixed as it goes.
class performance {
public:
    /// With `nobody` false, nothing is pressed or answered here (a picture's answers are the
    /// campaign's, taken as `--shot` takes them). `sound` null: the sound is not kept.
    performance(const video_stage& stage, const video_request& request, bool nobody,
                wav_file* sound)
        : stage_(stage), answers_(request.answers), nobody_(nobody), kept_(sound) {}

    /// Runs one tick; false where the scene has ended.
    bool tick() {
        if (nobody_ && !stage_.replay)
            answer();
        if (stage_.replay) {
            if (!stage_.replay->tick() || stage_.session.screens().empty())
                return false;
        } else if (!stage_.session.tick() || stage_.session.screens().empty()) {
            return false;
        }
        ++ran_;
        if (stage_.sound && stage_.mixed) {
            stage_.sound->tick();
            const auto to = ran_ * video_sound_rate / stage_.tick_rate;
            samples_.resize(static_cast<std::size_t>(to - mixed_) * 2);
            mixed_ = to;
            stage_.mixed->render(samples_, video_sound_rate);
            if (kept_)
                kept_->add(samples_);
        }
        return true;
    }
    long long ran() const { return ran_; }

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
    bool nobody_;
    wav_file* kept_;
    long long ran_ = 0, held_ = 0, mixed_ = 0;
    std::vector<std::int16_t> samples_; ///< one tick's
};

/// The files a video is made in beside `out`, taken away again however it ends. Their names are
/// this run's own: `<name>.making-<owner>-<this process>-…`.
struct working_files {
    fs::path pictures, sound, whole;
    working_files(const fs::path& out, long long owner) {
        const std::string run =
            ".making-" + std::to_string(owner) + "-" + std::to_string(platform::process_id());
        const auto beside = [&out, &run](const std::string& tail) {
            fs::path name = out.stem();
            name += fs::path(run + tail);
            return out.parent_path() / name;
        };
        const auto ending = utf8(out.extension());
        pictures = beside("-pictures" + ending);
        sound = beside("-sound.wav");
        whole = beside("-whole" + ending);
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

/// Why nothing is to be written of what has been played (empty: all is well).
std::string went_wrong(const video_stage& stage) {
    if (stage.replay)
        return stage.replay->failure();
    if (stage.failure && !stage.failure->empty())
        return core::tr("video_command.scenes_script_failed_nothing_written", {*stage.failure});
    return {};
}

int refuse(const std::string& words) {
    std::fprintf(stderr, "%s\n", words.c_str());
    return 1;
}

std::string cannot_write(const fs::path& out) {
    return core::tr("video_command.file_could_not_written_check", {utf8(out)});
}

int make_still(const video_stage& stage, const video_request& request) {
    const auto size = *video_size_named(request.size);
    performance scene(stage, request, false, nullptr);
    artist drawn(stage, request);
    while (scene.ran() <= request.still_tick)
        if (!scene.tick() || (stage.replay && !stage.replay->failure().empty())) {
            if (const auto why = went_wrong(stage); !why.empty())
                return refuse(why);
            return refuse(
                core::tr("video_command.ended_before_tick_after_ticks",
                         {std::string(stage.replay ? core::tr("video_command.recording")
                                                   : core::tr("video_command.scene")),
                          std::to_string(request.still_tick), std::to_string(scene.ran())}));
        }
    if (const auto why = went_wrong(stage); !why.empty())
        return refuse(why);
    if (stage.replay)
        stage.replay->before_picture(scene.ran());
    const auto& picture = drawn.draw(65536);
    if (stage.replay)
        stage.replay->after_picture();
    const working_files files(request.out, request.owner);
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
            return refuse(core::tr(no_ffmpeg));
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
    if (!stage.replay && !scene_of(stage.session))
        return refuse(core::tr("video_command.video_makes_videos_3d_scenes"));
    if (ending_of(request.out) == ".png")
        return make_still(stage, request);

    // (Looked for before anything is drawn.)
    const auto ffmpeg = find_ffmpeg();
    if (ffmpeg.empty())
        return refuse(core::tr(no_ffmpeg));
    const auto size = *video_size_named(request.size);
    const auto began = std::chrono::steady_clock::now();
    listen_for_stop();
    const std::function<bool()> abandoned = [owner = request.owner] {
        return told_to_stop != 0 || (owner != 0 && !platform::parent_still_runs(owner));
    };
    // (Made before the programs that write them, so that they are taken away after those end.)
    const working_files files(request.out, request.owner);
    wav_file sound;
    const bool heard = stage.sound && stage.mixed;
    if (heard && !sound.open(files.sound))
        return refuse(cannot_write(request.out));
    // (Frames fall between the game's ticks: the scene is drawn part of the way there.)
    if (!stage.replay)
        scene_of(stage.session)->draw_between_ticks(true);

    performance scene(stage, request, true, heard ? &sound : nullptr);
    artist drawn(stage, request);
    const long long rate = stage.tick_rate, fps = request.fps;
    // (A recording is played to its end, or as far as `--ticks` says.)
    const long long most =
        stage.replay
            ? std::min(stage.replay->length(), request.most_ticks.value_or(stage.replay->length()))
            : request.most_ticks.value_or(most_seconds * rate);
    std::unique_ptr<platform::fed_child> encoder;
    int width = 0, height = 0;
    long long frames = 0;
    bool ended = false;
    for (;; ++frames) {
        if (abandoned())
            return refuse(core::tr(given_up));
        // Frame `frames` shows the scene at tick `frames` * rate / fps, between the tick before
        // and the tick at or after it.
        const long long at = frames * rate;
        const long long next = (at + fps - 1) / fps;
        while (!ended && scene.ran() <= next && scene.ran() < most)
            ended = !scene.tick();
        if (const auto why = went_wrong(stage); !why.empty())
            return refuse(why);
        if (scene.ran() <= next)
            break;
        const auto part = at % fps == 0
                              ? std::int32_t{65536}
                              : static_cast<std::int32_t>((at - (next - 1) * fps) * 65536 / fps);
        if (stage.replay)
            stage.replay->before_picture(scene.ran());
        const auto& picture = drawn.draw(part);
        if (stage.replay)
            stage.replay->after_picture();
        if (!encoder) {
            const auto given = video_pictures_size(stage.picture, {picture.width, picture.height});
            width = given.width, height = given.height;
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
            // (At 4K FFmpeg's threads and the frames it looks ahead over hold gigabytes.)
            if (size.height >= 2160) {
                args.insert(args.end(), {"-threads", "8"});
                if (probed && *probed == 0)
                    args.insert(args.end(), {"-x264-params", "rc-lookahead=20"});
            }
            args.insert(args.end(), {"-color_primaries", "bt709", "-color_trc", "bt709",
                                     "-colorspace", "bt709", utf8(files.pictures)});
            auto started = platform::fed_child::start(args);
            if (!started)
                return refuse(
                    core::tr("video_command.ffmpeg_could_not_started", {started.error().message}));
            encoder = std::move(*started);
        }
        // (FFmpeg takes pictures of one size: that of a screen laid out in another space is
        // fitted.)
        std::optional<content::image> brought;
        if (picture.width != width || picture.height != height) {
            brought = fitted_picture(picture, {width, height});
            if (!brought)
                return refuse(core::tr("video_command.picture_cannot_be_fitted",
                                       {std::to_string(scene.ran()), std::to_string(picture.width),
                                        std::to_string(picture.height), std::to_string(width),
                                        std::to_string(height), utf8(request.out)}));
        }
        if (!encoder->write(brought ? brought->pixels : picture.pixels, abandoned))
            return refuse(abandoned() ? std::string(core::tr(given_up))
                                      : core::tr("video_command.ffmpeg_stopped_before_video_done",
                                                 {cannot_write(request.out)}));
        if (frames % fps == 0) {
            std::printf("video: %lld s made\n", frames / fps);
            std::fflush(stdout);
        }
    }
    if (!encoder)
        return refuse(core::tr("video_command.ended_before_first_picture_there",
                               {std::string(stage.replay ? core::tr("video_command.recording")
                                                         : core::tr("video_command.scene"))}));
    const auto encoded = encoder->finish(abandoned);
    if (abandoned())
        return refuse(core::tr(given_up));
    if (!encoded || *encoded != 0)
        return refuse(
            core::tr("video_command.ffmpeg_could_not_write_pictures", {cannot_write(request.out)}));

    std::error_code error;
    fs::path made = files.pictures;
    if (heard) {
        // The sound is as long as the pictures, to the sample, and does not stop with a click.
        if (!sound.finish(frames * video_sound_rate / fps))
            return refuse(cannot_write(request.out));
        std::vector<std::string> args{
            ffmpeg, "-hide_banner",    "-loglevel", "error", "-y",   "-i",  utf8(files.pictures),
            "-i",   utf8(files.sound), "-c:v",      "copy",  "-c:a", "aac", "-b:a",
            "192k"};
        if (ending_of(request.out) != ".mkv")
            args.insert(args.end(), {"-movflags", "+faststart"});
        args.push_back(utf8(files.whole));
        auto joiner = platform::fed_child::start(args);
        if (!joiner)
            return refuse(
                core::tr("video_command.ffmpeg_could_not_started", {joiner.error().message}));
        const auto joined = (*joiner)->finish(abandoned);
        if (abandoned())
            return refuse(core::tr(given_up));
        if (!joined || *joined != 0)
            return refuse(
                core::tr("video_command.ffmpeg_could_not_join_sound", {cannot_write(request.out)}));
        made = files.whole;
    }
    fs::rename(made, request.out, error);
    if (error)
        return refuse(cannot_write(request.out));
    if (!ended && !request.most_ticks && !stage.replay)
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
