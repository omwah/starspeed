#pragma once
// What the readers of a game's front-end files share: the names of the file and of the place in
// it that an error is told with, and the checks of keys, numbers and words.

#include "core/error.h"
#include "core/layout.h"
#include "games/common/ui/colour_places.h"

#include <initializer_list>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace starspeed::games::sequence {

/// Where a piece of text is put against its x.
enum class align { left, centre, right };

/// Reads values out of one file's JSON, remembering the first thing that is wrong: every error
/// names the file and the place in it.
class json_reader {
public:
    /// `names` are the colours the pack names. (Null where they are not at hand: a name is then
    /// taken for one of them, unseen.)
    explicit json_reader(std::string file, const ui::colour_names* names = nullptr)
        : file_(std::move(file)), names_(names) {}

    /// Notes what is wrong at `where` (the first one only is kept); returns false.
    bool fail(std::string_view where, std::string_view why, core::errc code = core::errc::invalid);
    /// The first thing that was wrong (`ok` must be false).
    core::error error() const { return *error_; }

    /// Whether `in` is an object with no keys but `known`.
    bool keys(const nlohmann::json& in, std::initializer_list<std::string_view> known,
              std::string_view where);
    /// Reads a whole number from `low` to `high` at `key` into `out` (left as it is when the key is
    /// not there; then false only if it is `needed`).
    bool number(const nlohmann::json& in, std::string_view key, int low, int high, int& out,
                std::string_view where, bool needed = false);
    /// Reads words at `key` into `out` (at most 1000 bytes; `plain` asks for a name of letters,
    /// digits, '.', '-' and '_').
    bool words(const nlohmann::json& in, std::string_view key, std::string& out,
               std::string_view where, bool needed = false, bool plain = false);
    /// Reads a colour at `key` into `out`, as a layout holds one (ui/colour_places.h): an entry of
    /// the palette (from `low`, which is -1 where the colour may be none), `[red, green, blue]` or
    /// a name of the pack's. (Where it is not there `out` is left as it is; then false only if it
    /// is `needed`.)
    bool colour(const nlohmann::json& in, std::string_view key, int& out, std::string_view where,
                int low = 0, bool needed = false);
    const ui::colour_names* colour_names() const { return names_; }
    /// Reads `true` or `false` at `key`.
    bool flag(const nlohmann::json& in, std::string_view key, bool& out, std::string_view where);
    /// Reads "left", "centre" or "right" at `key`.
    bool alignment(const nlohmann::json& in, std::string_view key, align& out,
                   std::string_view where);
    /// Reads the space a page is laid out in: `space` (two whole numbers, across and down, each
    /// from 16 to 4096) and `shape` ("tall", the default, or "square").
    bool space(const nlohmann::json& in, core::layout_space& out, std::string_view where);

private:
    std::string file_;
    const ui::colour_names* names_ = nullptr;
    std::optional<core::error> error_;
};

/// Whether `value` is a whole number from `low` to `high` (one too large for any integer type
/// is not).
bool whole_between(const nlohmann::json& value, long long low, long long high);

/// The colour `value` is, as a layout holds one: an entry from `low` to 255, `[red, green, blue]`,
/// or one of `names` (null: any name is taken, unseen). None if it is not a colour: `why` says, for
/// the key `key`, what is.
std::optional<int> colour_of(const nlohmann::json& value, std::string_view key, int low,
                             const ui::colour_names* names, std::string& why);

/// Whether `name` is a plain name: 1 to 64 letters, digits, '.', '-' and '_', not starting with
/// '.'.
bool plain_name(std::string_view name);

} // namespace starspeed::games::sequence
