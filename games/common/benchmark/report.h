#pragma once
// The results of a benchmark: what one process found of a sequence, the file of a whole run, its
// scores and the summary a person reads. Times are in milliseconds and memory in MiB. Nothing
// written names the machine, its user or a file's place.

#include "games/common/benchmark/plan.h"
#include "games/common/benchmark/run.h"
#include "games/common/benchmark/sequence_json.h"

#include <cstdint>
#include <nlohmann/json.hpp>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::benchmark {

/// The version of the results file. A changed meaning raises it.
inline constexpr int results_format = 1;

/// What a result says of the sequence, whether it ran or not.
nlohmann::json result_head(const sequence& seq, std::string_view set, const job& j);

/// The result of one sequence: `result_head` with what was measured, or with why it failed
/// ("error").
nlohmann::json result_of(const sequence& seq, std::string_view set, const job& j, const measured& m,
                         std::uint64_t peak_memory_mib);

/// The result of one pass in a window ("purpose": "window"); `window` tells what the window and
/// its display were.
nlohmann::json window_result(const sequence& seq, std::string_view set, const job& j,
                             const window_pass& pass, const nlohmann::json& window,
                             std::uint64_t peak_memory_mib);

/// The build that runs: its version, commit, compiler, configuration and whether it has
/// assertions.
nlohmann::json build_info();

/// What each of the file's measures means.
nlohmann::json definitions();

/// Marks the content of a sequence's results as differing where the game's state at its end was
/// not the same on every path.
void mark_differing_states(nlohmann::json& results);

/// The result of a sequence on a profile whose settings change nothing of it: `standard`'s taken
/// again, under `j`'s profile.
nlohmann::json reused_result(const nlohmann::json& standard, const job& j);

/// The scores of `set`'s results, one for each path in `paths` and profile in `profiles` at `j`'s
/// size.
/// `unmeasured` says why no run of this kind has a score (empty: it may have one); `unavailable`
/// names the paths the machine cannot draw by.
nlohmann::json scores_of(const nlohmann::json& results, std::string_view set,
                         std::span<const draw_path> paths, std::span<const profile> profiles,
                         const job& j, const std::string& unmeasured,
                         std::span<const draw_path> unavailable = {});

/// The one-screen summary of a results file.
std::string summary(const nlohmann::json& file, std::string_view set_title);

/// A whole number with its thousands set apart by commas.
std::string with_thousands(long long n);

/// `text` with each of `places` (folders that must not be told) replaced by a stand-in.
std::string without_places(std::string text,
                           std::span<const std::pair<std::string, std::string>> places);

} // namespace starspeed::games::benchmark
