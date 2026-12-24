#pragma once
// The arithmetic of a benchmark: what the times of a sequence's frames come to, and the scores.
// Times are in milliseconds. Nothing here reads a clock or a file.

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace starspeed::games::benchmark {

/// The mean of `values` (0 with none).
double mean(std::span<const double> values);

/// The value that `part` of `values` (0 to 1) are at or under: the value at place
/// ceil(part x count), counting from 1, of them sorted. 0 with none.
double percentile(std::span<const double> values, double part);

/// How many of `frames` frames are the slowest 1%: a hundredth of them, rounded up.
constexpr std::size_t low1_count(std::size_t frames) {
    return (frames + 99) / 100;
}

/// Frames over the time they took, in frames a second (0 where there is no time).
double fps_average(std::span<const double> frame_ms);

/// The "1% low": the mean time of the slowest 1% of the frames, as frames a second (0 with none).
double fps_low1(std::span<const double> frame_ms);

/// The harmonic mean of `values`, all above 0 (0 with none, or with one that is not).
double harmonic_mean(std::span<const double> values);

/// The frames that took over twice the median of the same frame in the other passes, and at least
/// 2 ms more than it. None can be told with under three passes (of two, neither is the usual one).
std::optional<std::size_t> hitches(const std::vector<std::vector<double>>& passes);

/// The passes' average frame rates, the fastest less the slowest, in percent of their mean.
double pass_spread_percent(const std::vector<std::vector<double>>& passes);

/// Whether the first and the last pass's average frame rates are over 5% apart.
bool drifting(const std::vector<std::vector<double>>& passes);

/// A sequence that counts toward a score. Those of one `group` (not empty) count as one scene, the
/// harmonic mean of them.
struct scored_scene {
    std::string name, group;
    double fps = 0, low1 = 0;
};

/// One value for each scene that counts: a group's harmonic mean in the place of its first member.
std::vector<scored_scene> as_scenes(std::span<const scored_scene> members);

struct score {
    long long performance = 0; ///< 100 x the harmonic mean of the scenes' average frame rates
    long long smoothness = 0;  ///< the same of their 1% lows
};

/// The scores of the scenes (none with no scene, or with a rate that is not above 0).
std::optional<score> score_of(std::span<const scored_scene> members);

/// The refreshes of a display, `refresh_ms` apart, that showed no new picture while `frames`
/// pictures were presented in `total_ms` with each waiting for a refresh (0 where the refresh is
/// not known). Counted over the whole time, so that pictures handed over early or late count for
/// nothing.
long long missed_refreshes(double total_ms, std::size_t frames, double refresh_ms);

/// Whether presents of one kept picture waited for the display's refresh, as VSync has them do
/// (and as a compositor or a driver may with VSync off): the middle one took a refresh.
bool paced_by_display(std::span<const double> present_ms, double refresh_ms);

/// One path's figures in a window, over all its scenes.
struct window_path {
    /// Frames a second with VSync off, the harmonic mean of the scenes' (none where the display
    /// paced any of them).
    std::optional<double> fps;
    double missed_share = 0; ///< with VSync on, the refreshes missed of those there were (0 to 1)
    double longest_ms = 0;   ///< with VSync on, the longest time between two pictures
};

struct window_ranking {
    std::vector<std::size_t> order; ///< places in the list given, the best first
    /// By the frame rate with VSync off (each path has one), else by the refreshes missed and the
    /// longest gap with VSync on.
    bool by_fps = false;
    /// For each of `order`: whether it is as good as the one before it, as far as can be told.
    std::vector<bool> tied;
};
/// Paths are tied within 3% of the frame rate of the first of them, or within half a refresh in a
/// hundred of its misses.
window_ranking rank_paths(std::span<const window_path> paths);

} // namespace starspeed::games::benchmark
