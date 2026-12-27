#include "studio/core/preview.h"

#include "studio/core/json_edit.h"
#include "studio/core/run_program.h"

#include <charconv>
#include <chrono>
#include <fstream>
#include <random>
#include <system_error>
#include <thread>

namespace starspeed::studio {

namespace fs = std::filesystem;

namespace {

/// The longest a run of the game is waited for.
constexpr std::chrono::seconds longest_run{600};
/// The longest the making of a video is waited for (4K on a processor alone is slow).
constexpr std::chrono::seconds longest_film{12 * 3600};

std::string utf8(const fs::path& path) {
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

/// A folder of its own for one command, taken away with all in it.
class scratch {
public:
    scratch() {
        std::random_device random;
        std::error_code error;
        for (int tries = 0; tries < 64 && dir_.empty(); ++tries) {
            const fs::path at =
                fs::temp_directory_path(error) / ("starspeed-studio-" + std::to_string(random()));
            if (fs::create_directory(at, error))
                dir_ = at;
        }
    }
    ~scratch() {
        std::error_code ignored;
        if (!dir_.empty())
            fs::remove_all(dir_, ignored);
    }
    scratch(const scratch&) = delete;
    scratch& operator=(const scratch&) = delete;
    const fs::path& dir() const { return dir_; }

private:
    fs::path dir_;
};

/// What every run of the game here is given: the pack (a copy with the changes held, where there
/// are any), settings, saves and mods of its own so that the user's are not read, and one seed so
/// that the same scene gives the same picture.
core::result<std::vector<std::string>> arguments(const project& pack, const scratch& room,
                                                 const preview_of& what, bool own_settings = true) {
    if (room.dir().empty())
        return core::fail(core::errc::io,
                          "The studio could not make a temporary folder, so it cannot run the game "
                          "for a preview. Check that the system's temporary folder can be "
                          "written to.");
    fs::path data = pack.dir();
    if (pack.unsaved() || what.no_particles) {
        data = room.dir() / "pack";
        if (auto ok = pack.copy_to(data); !ok)
            return std::unexpected(ok.error());
    }
    if (what.no_particles) {
        // (In the copy alone, so that it is done for a room another tool makes too.)
        const std::string file = "rooms/" + what.name + ".json";
        const auto text = pack.read(file);
        if (!text)
            return std::unexpected(text.error());
        auto set = parse_json(text->value_or("{}"));
        if (!set)
            return std::unexpected(set.error());
        set->erase("emitters");
        std::ofstream out(data / fs::path(std::u8string(file.begin(), file.end())),
                          std::ios::binary);
        out << set->dump(2);
        if (!out.flush())
            return core::fail(core::errc::io,
                              "The studio could not write a copy of the room to draw it without "
                              "its particles. Check that the system's temporary folder can be "
                              "written to and has room.");
    }
    std::ofstream(room.dir() / "settings.toml").close();
    std::vector<std::string> out{"--data",
                                 utf8(data),
                                 what.encounter ? "--encounter"
                                 : what.room    ? "--room"
                                                : "--scene3d",
                                 what.name,
                                 "--save-dir",
                                 utf8(room.dir() / "saves"),
                                 "--mods",
                                 utf8(room.dir() / "mods"),
                                 "--seed",
                                 "1"};
    if (own_settings)
        out.insert(out.end(), {"--settings", utf8(room.dir() / "settings.toml")});
    if (!what.entry.empty())
        out.insert(out.end(), {"--entry", what.entry});
    if (!what.clicks.empty())
        out.insert(out.end(), {"--clicks", what.clicks});
    if (!what.args.empty())
        out.insert(out.end(), {"--args", what.args});
    if (!what.answers.empty()) {
        std::string list;
        for (const int answer : what.answers)
            list += (list.empty() ? "" : ",") + std::to_string(answer);
        out.insert(out.end(), {"--answers", list});
    }
    if (what.lights == "no-card")
        out.push_back("--renderer=software");
    else if (!what.lights.empty())
        out.insert(out.end(), {"--lights", what.lights});
    return out;
}

/// The end of what a run printed, to say why it failed.
std::string last_words(const std::string& printed) {
    constexpr std::size_t most = 1200;
    return printed.size() > most ? "..." + printed.substr(printed.size() - most) : printed;
}

} // namespace

core::result<std::string> render(const project& pack, const fs::path& game, const preview_of& what,
                                 const std::vector<std::pair<std::int64_t, fs::path>>& ticks,
                                 const std::string& size) {
    const scratch room;
    const auto given = arguments(pack, room, what);
    if (!given)
        return std::unexpected(given.error());
    std::string drawn_by;
    for (const auto& [tick, file] : ticks) {
        auto args = *given;
        const fs::path picture = room.dir() / "picture.png";
        std::error_code error;
        fs::remove(picture, error);
        if (!size.empty())
            args.insert(args.end(), {"--video", utf8(picture), "--video-size", size, "--shot-tick",
                                     std::to_string(tick)});
        else {
            args.insert(args.end(), {"--shot", utf8(picture), "--shot-tick", std::to_string(tick)});
            if (!what.encounter)
                args.insert(args.end(), {"--ticks", std::to_string(tick + 1)});
        }
        const auto ran = run_program(game, args, room.dir() / "printed.txt", longest_run);
        if (!ran)
            return std::unexpected(ran.error());
        if (ran->status != 0 || !fs::is_regular_file(picture, error))
            return core::fail(core::errc::invalid, "The game gave no picture at tick " +
                                                       std::to_string(tick) + ". The game says:\n" +
                                                       last_words(ran->printed));
        fs::copy_file(picture, file, fs::copy_options::overwrite_existing, error);
        if (error)
            return core::fail(core::errc::io,
                              "The studio cannot write " + utf8(file) +
                                  ". Check that its folder exists and can be written to.");
        constexpr std::string_view by = "drawn by ";
        if (const auto at = ran->printed.rfind(by); at != std::string::npos) {
            const auto from = at + by.size(), to = ran->printed.find('\n', from);
            drawn_by = ran->printed.substr(from, to - from);
            if (drawn_by.ends_with(')')) // (the bracket the sentence stands in)
                drawn_by.pop_back();
        }
    }
    return drawn_by;
}

struct video_job::state {
    scratch room;
    fs::path game, out;
    std::vector<std::string> args;
};

video_job::video_job(std::unique_ptr<state> held) : state_(std::move(held)) {}
video_job::~video_job() = default;

namespace {

/// Whether a video may be written to `out`: not into the pack, and not over a file that is no
/// video.
core::result<void> may_film(const project& pack, const fs::path& out) {
    std::error_code error;
    const fs::path real = fs::weakly_canonical(fs::absolute(out, error), error);
    const auto inside = real.lexically_relative(pack.dir());
    if (!error && !inside.empty() && *inside.begin() != "..")
        return core::fail(core::errc::invalid, "The studio does not write a video into the pack.");
    if (!fs::exists(out, error))
        return {};
    // (An MP4 or a MOV names its kind from the fifth byte; a Matroska file has its own start.)
    std::ifstream in(out, std::ios::binary);
    char head[8] = {};
    if (!in.read(head, 8) || (std::string_view(head + 4, 4) != "ftyp" &&
                              std::string_view(head, 4) != "\x1a\x45\xdf\xa3"))
        return core::fail(core::errc::invalid,
                          "The studio did not write " + utf8(out) +
                              ", because a file is already there and it is not a video.");
    return {};
}

/// Takes away the working files of the videos of `out` that this process asked for. A file a
/// program that is ending still holds is tried again for a while.
void take_away_working_files(const fs::path& out) {
    const std::string start =
        utf8(out.stem()) + ".making-" + std::to_string(own_process_id()) + "-";
    for (int tries = 0; tries < 50; ++tries) {
        std::error_code error;
        std::vector<fs::path> found;
        for (fs::directory_iterator at(out.parent_path(), error), end; !error && at != end;
             at.increment(error))
            if (utf8(at->path().filename()).starts_with(start))
                found.push_back(at->path());
        bool held = false;
        for (const auto& file : found)
            if (!fs::remove(file, error) && error)
                held = true;
        if (!held)
            return;
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

} // namespace

core::result<std::unique_ptr<video_job>>
video_job::prepare(const project& pack, const fs::path& game, const preview_of& what,
                   const std::string& size, int fps, const fs::path& out) {
    if (auto ok = may_film(pack, out); !ok)
        return std::unexpected(ok.error());
    auto held = std::make_unique<state>();
    auto args = arguments(pack, held->room, what, false);
    if (!args)
        return std::unexpected(args.error());
    std::error_code error;
    held->game = game;
    held->out = fs::absolute(out, error);
    if (error)
        held->out = out;
    args->insert(args->end(),
                 {"--video", utf8(held->out), "--video-size", size, "--video-fps",
                  std::to_string(fps), "--video-owner", std::to_string(own_process_id())});
    held->args = std::move(*args);
    return std::unique_ptr<video_job>(new video_job(std::move(held)));
}

core::result<std::string> video_job::run(const std::atomic<bool>* stop) {
    state& s = *state_;
    const auto ran = run_program(s.game, s.args, s.room.dir() / "printed.txt", longest_film, stop);
    std::error_code error;
    if (!ran) {
        // (A game killed before it could, or on Windows, leaves the files it was making.)
        take_away_working_files(s.out);
        return std::unexpected(ran.error());
    }
    if (ran->status != 0 || !fs::is_regular_file(s.out, error))
        return core::fail(core::errc::invalid,
                          "The game made no video. The game says:\n" + last_words(ran->printed));
    const auto at = ran->printed.rfind("wrote ");
    return at == std::string::npos ? "wrote " + utf8(s.out)
                                   : ran->printed.substr(at, ran->printed.find('\n', at) - at);
}

int video_job::seconds_made() const {
    std::ifstream in(state_->room.dir() / "printed.txt", std::ios::binary);
    int seconds = 0;
    constexpr std::string_view said = "video: ";
    for (std::string line; std::getline(in, line);)
        if (line.starts_with(said))
            std::from_chars(line.data() + said.size(), line.data() + line.size(), seconds);
    return seconds;
}

core::result<std::vector<std::string>> timeline(const project& pack, const fs::path& game,
                                                const preview_of& what, std::int64_t most_ticks) {
    const scratch room;
    auto args = arguments(pack, room, what);
    if (!args)
        return std::unexpected(args.error());
    args->insert(args->end(), {"--log", "--ticks", std::to_string(most_ticks)});
    const auto ran = run_program(game, *args, room.dir() / "printed.txt", longest_run);
    if (!ran)
        return std::unexpected(ran.error());
    if (ran->status != 0)
        return core::fail(core::errc::invalid,
                          "The game could not play the scene. The game says:\n" +
                              last_words(ran->printed));
    std::vector<std::string> lines;
    for (std::size_t from = 0; from < ran->printed.size();) {
        auto to = ran->printed.find('\n', from);
        if (to == std::string::npos)
            to = ran->printed.size();
        // (The calls, and what went wrong in a script; what else the game says of the run is
        // left out.)
        const std::string line = ran->printed.substr(from, to - from);
        if (line.starts_with("scene3d ") || line.find(": a thread ended: ") != std::string::npos)
            lines.push_back(line);
        from = to + 1;
    }
    return lines;
}

} // namespace starspeed::studio
