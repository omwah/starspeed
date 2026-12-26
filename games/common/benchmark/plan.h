#pragma once
// What a benchmark run is made of: the paths a picture is drawn by, the profiles, and the job one
// process is given (one sequence on one path with one group of settings).

#include "core/error.h"

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace starspeed::games::benchmark {

/// How a frame is drawn: by the processor, or by the GPU's executor, which puts the whole picture
/// together on the device.
enum class draw_path { software, executor };

inline constexpr std::array<std::string_view, 2> path_names{"software", "executor"};
/// A path earlier results files hold and nothing is measured on now: the GPU drawing the meshes
/// and the processor finishing the picture.
inline constexpr std::string_view removed_path_name = "readback";
constexpr std::string_view name_of(draw_path p) {
    return path_names[static_cast<std::size_t>(p)];
}
std::optional<draw_path> path_of(std::string_view name);
/// The words a summary names a path by.
std::string_view words_of(draw_path p);

/// The settings a score is made with. `custom` is any other group of them, which has no score.
enum class profile { standard, medium, high, custom };
std::string_view name_of(profile p);

/// The settings of a profile that a run measures.
struct profile_settings {
    int antialias = 0; ///< samples a pixel (0: none)
    bool interpolation = true;
};
constexpr profile_settings settings_of(profile p) {
    return {p == profile::medium ? 4 : p == profile::high ? 8 : 0, true};
}

/// The profiles a run may be asked for.
inline constexpr std::array<profile, 3> scored_profiles{profile::standard, profile::medium,
                                                        profile::high};
std::optional<profile> profile_of(std::string_view name);

/// Whether a sequence's result of `p` is its Standard one: the profile differs from it in
/// anti-aliasing alone, which changes nothing of a sequence that drew nothing smoothable.
constexpr bool reuses_standard(profile p, bool smoothable) {
    return (p == profile::medium || p == profile::high) && !smoothable;
}

/// The picture sizes a benchmark may be asked for; the second is the one without the option.
inline constexpr std::array<std::pair<int, int>, 4> resolutions{
    {{1280, 720}, {1920, 1080}, {2560, 1440}, {3840, 2160}}};
/// One of those, written "1920x1080" (none: not one of them).
std::optional<std::pair<int, int>> resolution_of(std::string_view text);

/// What one process of a run is told to do. The paths are absolute.
struct job {
    std::filesystem::path data;     ///< the game's folder
    std::filesystem::path sequence; ///< the sequence's file
    std::filesystem::path out;      ///< where its result goes
    draw_path path = draw_path::software;
    profile settings_of = profile::standard;
    int width = 1920, height = 1080;
    int antialias = 0;
    bool interpolation = true;
    bool quick = false;
    bool feature = false; ///< measured to tell what a setting costs, not for a score
    int passes = 0;       ///< (`feature`) the timed passes, as many as it is compared with had
    bool window = false;  ///< presented in a window, with VSync off and then on
};

std::string job_text(const job& j);
core::result<job> parse_job(std::string_view text);

} // namespace starspeed::games::benchmark
