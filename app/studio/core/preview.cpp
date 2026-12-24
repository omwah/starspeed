#include "studio/core/preview.h"

#include "studio/core/run_program.h"

#include <chrono>
#include <fstream>
#include <random>
#include <system_error>

namespace starspeed::studio {

namespace fs = std::filesystem;

namespace {

/// The longest a run of the game is waited for.
constexpr std::chrono::seconds longest_run{600};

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

/// What every run of the game here is given: the pack (a copy with `changes`, where there are
/// any), settings, saves and mods of its own so that the user's are not read, and one seed so
/// that the same scene gives the same picture.
core::result<std::vector<std::string>> arguments(const project& pack, const scratch& room,
                                                 const preview_of& what,
                                                 const std::vector<file_change>& changes) {
    if (room.dir().empty())
        return core::fail(core::errc::io, "no temporary folder can be made");
    fs::path data = pack.dir();
    if (pack.unsaved() || !changes.empty()) {
        data = room.dir() / "pack";
        if (auto ok = pack.copy_to(data); !ok)
            return std::unexpected(ok.error());
        for (const auto& change : changes) {
            if (!change.after)
                continue;
            const fs::path at =
                data / fs::path(std::u8string(change.path.begin(), change.path.end()));
            std::error_code error;
            fs::create_directories(at.parent_path(), error);
            std::ofstream out(at, std::ios::binary | std::ios::trunc);
            out << *change.after;
            if (!out)
                return core::fail(core::errc::io, "cannot write the copy of the pack");
        }
    }
    std::ofstream(room.dir() / "settings.toml").close();
    std::vector<std::string> out{"--data",
                                 utf8(data),
                                 what.room ? "--room" : "--scene3d",
                                 what.name,
                                 "--settings",
                                 utf8(room.dir() / "settings.toml"),
                                 "--save-dir",
                                 utf8(room.dir() / "saves"),
                                 "--mods",
                                 utf8(room.dir() / "mods"),
                                 "--seed",
                                 "1"};
    if (!what.args.empty())
        out.insert(out.end(), {"--args", what.args});
    if (!what.answers.empty()) {
        std::string list;
        for (const int answer : what.answers)
            list += (list.empty() ? "" : ",") + std::to_string(answer);
        out.insert(out.end(), {"--answers", list});
    }
    return out;
}

/// The end of what a run printed, to say why it failed.
std::string last_words(const std::string& printed) {
    constexpr std::size_t most = 1200;
    return printed.size() > most ? "..." + printed.substr(printed.size() - most) : printed;
}

} // namespace

core::result<void> render(const project& pack, const fs::path& game, const preview_of& what,
                          const std::vector<std::pair<std::int64_t, fs::path>>& ticks,
                          const std::vector<file_change>& changes) {
    const scratch room;
    const auto given = arguments(pack, room, what, changes);
    if (!given)
        return std::unexpected(given.error());
    for (const auto& [tick, file] : ticks) {
        auto args = *given;
        const fs::path picture = room.dir() / "picture.png";
        std::error_code error;
        fs::remove(picture, error);
        args.insert(args.end(), {"--shot", utf8(picture), "--shot-tick", std::to_string(tick),
                                 "--ticks", std::to_string(tick + 1)});
        const auto ran = run_program(game, args, room.dir() / "printed.txt", longest_run);
        if (!ran)
            return std::unexpected(ran.error());
        if (ran->status != 0 || !fs::is_regular_file(picture, error))
            return core::fail(core::errc::invalid, "the game gave no picture at tick " +
                                                       std::to_string(tick) + ":\n" +
                                                       last_words(ran->printed));
        fs::copy_file(picture, file, fs::copy_options::overwrite_existing, error);
        if (error)
            return core::fail(core::errc::io, utf8(file) + ": cannot be written");
    }
    return {};
}

core::result<std::vector<std::string>> timeline(const project& pack, const fs::path& game,
                                                const preview_of& what, std::int64_t most_ticks,
                                                const std::vector<file_change>& changes) {
    const scratch room;
    auto args = arguments(pack, room, what, changes);
    if (!args)
        return std::unexpected(args.error());
    args->insert(args->end(), {"--log", "--ticks", std::to_string(most_ticks)});
    const auto ran = run_program(game, *args, room.dir() / "printed.txt", longest_run);
    if (!ran)
        return std::unexpected(ran.error());
    if (ran->status != 0)
        return core::fail(core::errc::invalid,
                          "the game could not play it:\n" + last_words(ran->printed));
    std::vector<std::string> lines;
    for (std::size_t from = 0; from < ran->printed.size();) {
        auto to = ran->printed.find('\n', from);
        if (to == std::string::npos)
            to = ran->printed.size();
        // (The calls only: what else the game says of the run is left out.)
        if (ran->printed.compare(from, 8, "scene3d ") == 0)
            lines.push_back(ran->printed.substr(from, to - from));
        from = to + 1;
    }
    return lines;
}

} // namespace starspeed::studio
