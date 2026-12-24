#include "games/common/benchmark/stats.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <numeric>

namespace starspeed::games::benchmark {

double mean(std::span<const double> values) {
    if (values.empty())
        return 0;
    return std::accumulate(values.begin(), values.end(), 0.0) / static_cast<double>(values.size());
}

double percentile(std::span<const double> values, double part) {
    if (values.empty())
        return 0;
    std::vector<double> sorted(values.begin(), values.end());
    std::ranges::sort(sorted);
    // (A hair under, so that 0.99 of 100 is place 99 and not 100.)
    const double place = std::ceil(part * static_cast<double>(sorted.size()) - 1e-9);
    const auto at = static_cast<std::size_t>(std::max(1.0, place)) - 1;
    return sorted[std::min(at, sorted.size() - 1)];
}

double fps_average(std::span<const double> frame_ms) {
    const double total = std::accumulate(frame_ms.begin(), frame_ms.end(), 0.0);
    return total > 0 ? static_cast<double>(frame_ms.size()) * 1000.0 / total : 0;
}

double fps_low1(std::span<const double> frame_ms) {
    if (frame_ms.empty())
        return 0;
    std::vector<double> sorted(frame_ms.begin(), frame_ms.end());
    std::ranges::sort(sorted, std::greater<>{});
    sorted.resize(low1_count(sorted.size()));
    const double slow = mean(sorted);
    return slow > 0 ? 1000.0 / slow : 0;
}

double harmonic_mean(std::span<const double> values) {
    double sum = 0;
    for (const double v : values) {
        if (!(v > 0))
            return 0;
        sum += 1.0 / v;
    }
    return sum > 0 ? static_cast<double>(values.size()) / sum : 0;
}

std::optional<std::size_t> hitches(const std::vector<std::vector<double>>& passes) {
    if (passes.size() < 3)
        return std::nullopt;
    std::size_t frames = passes.front().size();
    for (const auto& pass : passes)
        frames = std::min(frames, pass.size());
    std::size_t found = 0;
    std::vector<double> others;
    for (std::size_t i = 0; i < frames; ++i)
        for (std::size_t p = 0; p < passes.size(); ++p) {
            others.clear();
            for (std::size_t q = 0; q < passes.size(); ++q)
                if (q != p)
                    others.push_back(passes[q][i]);
            std::ranges::sort(others);
            const std::size_t half = others.size() / 2;
            const double median =
                others.size() % 2 != 0 ? others[half] : (others[half - 1] + others[half]) / 2.0;
            const double ms = passes[p][i];
            if (ms > 2 * median && ms >= median + 2.0)
                ++found;
        }
    return found;
}

double pass_spread_percent(const std::vector<std::vector<double>>& passes) {
    std::vector<double> rates;
    for (const auto& pass : passes)
        rates.push_back(fps_average(pass));
    const double middle = mean(rates);
    if (!(middle > 0))
        return 0;
    const auto [low, high] = std::ranges::minmax(rates);
    return (high - low) * 100.0 / middle;
}

long long missed_refreshes(double total_ms, std::size_t frames, double refresh_ms) {
    if (!(refresh_ms > 0))
        return 0;
    return std::max(0LL, std::llround(total_ms / refresh_ms) - static_cast<long long>(frames));
}

bool paced_by_display(std::span<const double> present_ms, double refresh_ms) {
    return refresh_ms > 0 && percentile(present_ms, 0.5) >= 0.9 * refresh_ms;
}

window_ranking rank_paths(std::span<const window_path> paths) {
    window_ranking out;
    out.by_fps = std::ranges::all_of(paths, [](const window_path& p) { return p.fps.has_value(); });
    out.order.resize(paths.size());
    std::iota(out.order.begin(), out.order.end(), std::size_t{0});
    std::ranges::stable_sort(out.order, [&](std::size_t a, std::size_t b) {
        const auto &x = paths[a], &y = paths[b];
        if (out.by_fps)
            return *x.fps > *y.fps;
        return std::pair{x.missed_share, x.longest_ms} < std::pair{y.missed_share, y.longest_ms};
    });
    out.tied.resize(paths.size(), false);
    for (std::size_t n = 1, first = 0; n < paths.size(); ++n) {
        const auto &lead = paths[out.order[first]], &each = paths[out.order[n]];
        out.tied[n] = out.by_fps ? *each.fps >= 0.97 * *lead.fps
                                 : each.missed_share - lead.missed_share <= 0.005;
        if (!out.tied[n])
            first = n;
    }
    return out;
}

bool drifting(const std::vector<std::vector<double>>& passes) {
    if (passes.size() < 2)
        return false;
    const double first = fps_average(passes.front());
    const double last = fps_average(passes.back());
    return first > 0 && std::abs(last - first) > 0.05 * first;
}

std::vector<scored_scene> as_scenes(std::span<const scored_scene> members) {
    std::vector<scored_scene> out;
    std::vector<bool> taken(members.size(), false);
    for (std::size_t i = 0; i < members.size(); ++i) {
        if (taken[i])
            continue;
        if (members[i].group.empty()) {
            out.push_back(members[i]);
            continue;
        }
        std::vector<double> fps, low1;
        for (std::size_t j = i; j < members.size(); ++j)
            if (members[j].group == members[i].group) {
                taken[j] = true;
                fps.push_back(members[j].fps);
                low1.push_back(members[j].low1);
            }
        out.push_back(
            {members[i].group, members[i].group, harmonic_mean(fps), harmonic_mean(low1)});
    }
    return out;
}

std::optional<score> score_of(std::span<const scored_scene> members) {
    std::vector<double> fps, low1;
    for (const auto& scene : as_scenes(members)) {
        fps.push_back(scene.fps);
        low1.push_back(scene.low1);
    }
    const double average = harmonic_mean(fps);
    const double smooth = harmonic_mean(low1);
    if (!(average > 0) || !(smooth > 0))
        return std::nullopt;
    return score{std::llround(100.0 * average), std::llround(100.0 * smooth)};
}

} // namespace starspeed::games::benchmark
