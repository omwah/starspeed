#pragma once
// Two results files set against each other (`--benchmark-compare`): the results that are of the
// same files, sequence, path and settings, what each measure changed by, and whether the second run
// was faster or slower than the noise of the two. Reads nothing but the two files' text.

#include "core/error.h"

#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::benchmark {

/// A change of this many percent or less is noise, whatever the passes spread.
inline constexpr double noise_percent = 2.0;

/// The most bytes a results file is read as.
inline constexpr std::size_t max_results_bytes = std::size_t{256} * 1024 * 1024;

/// The second run against the first. `unknown`: it cannot be told (`compared_result::why_unknown`).
enum class verdict { faster, slower, noise, unknown };

/// One measure of a result in both runs.
struct compared_measure {
    std::string name; ///< "avg FPS", "1% low", "P99 ms", "tick ms" or "memory MiB"
    double a = 0, b = 0;
    std::optional<double> percent; ///< of b against a (none: a is 0)
};

struct compared_result {
    std::string title, path, profile;
    std::string purpose; ///< "score", "feature" or "window"
    bool vsync = false;  ///< (`window`)
    std::vector<compared_measure> measures;
    bool drawn = true; ///< (false: the ticks alone)
    /// By the average frame rate; by the mean tick time where nothing is drawn.
    verdict said = verdict::unknown;
    std::string why_unknown; ///< (`unknown`) why there is no verdict
    std::vector<std::string> notes;
};

struct not_compared {
    std::string what, why;
};

struct comparison {
    std::vector<std::string> runs;     ///< what each of the two is, a line each
    std::vector<std::string> warnings; ///< what differs in the machine, the driver or the build
    std::vector<compared_result> results;
    std::vector<not_compared> left_out;
};

/// A results file's text read: an error where it is not one this program reads.
core::result<nlohmann::json> parse_results(std::string_view text);

/// `b` against `a`, both as `parse_results` gave them. Anything else amiss in them leaves a result
/// out, and says why.
comparison compare(const nlohmann::json& a, const nlohmann::json& b);

/// What a person reads.
std::string comparison_text(const comparison& c);

} // namespace starspeed::games::benchmark
