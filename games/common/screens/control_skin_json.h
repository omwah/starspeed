#pragma once
// Reading the looks of the controls (ui/control_skin.h) from JSON: a skin's measures, colours and
// pictures, and the colour scheme it is drawn in (ui/control_schemes.h). The page that shows the
// controls and the pages scripts open read them alike.

#include "content/content.h"
#include "core/error.h"
#include "games/common/sequence/sequence_screen.h"
#include "games/common/ui/colour_places.h"
#include "games/common/ui/control_skin.h"
#include "render/renderer.h"

#include <bitset>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::sequence {
class json_reader;
}

namespace starspeed::games::screens {

/// The bytes of a file of the game by its path ("pictures/frame.png"), or nothing.
using control_files = std::function<std::optional<std::vector<std::uint8_t>>(const std::string&)>;

/// How a page of controls looks.
struct controls_look {
    std::string name;
    std::string scheme;                             ///< the colour scheme it is in
    int clear = 0;                                  ///< the page's ground
    std::shared_ptr<const content::image> backdrop; ///< over it, if any
    /// A picture in full colour over the backdrop, as large as the page (null: none).
    std::shared_ptr<const content::image> view;
    ui::control_skin looks;
};

/// Where the colours of a look are put that are no entries of the page's palette. The look is read
/// once to find out what it is drawn in; where that has such colours (`any`), `put` gives each an
/// entry nothing else is drawn in, and the look is read again, in the palette of `found`.
/// On a display in full colour (`draw_as_they_are`) nothing is put anywhere: the look is read once,
/// with each such colour, and those of its scheme, as they are.
struct look_places {
    std::vector<int> wanted;                ///< the colours, as a layout holds them
    std::bitset<256> used;                  ///< the entries that are drawn in
    std::optional<ui::colour_places> found; ///< (none while it is read the first time)
    /// The colours the page's entries are seen in, where the others are drawn as they are.
    std::optional<content::palette> seen;

    bool any() const { return !wanted.empty(); }
    void draw_as_they_are(const content::image& palette);
    void put(const content::image& palette);
    /// The entry of `colour` (0 while it is read the first time), or itself where it is drawn as it
    /// is; a number is its own.
    int entry(int colour);
};

/// What a skin's colours are taken from, beside its own.
struct look_colours {
    /// The palette the page is drawn in, in whose entries a scheme is found (null: no scheme but
    /// the default can be asked for).
    const content::palette* palette = nullptr;
    /// The scheme asked for (empty: the skin's own, or else the default).
    std::string scheme;
    /// Whether the default's colours are found in the palette too, not taken by their entries.
    bool find_default = false;
    /// The file whose `theme` goes over the skin's and the scheme's (null: none), and its name.
    const nlohmann::json* over = nullptr;
    std::string over_name = "the file";
    /// Where the colours go that are no entries (null: they cannot be asked for).
    look_places* places = nullptr;
};

/// Where a skin of its own file is: `layouts/control_skins/<name>.json`.
std::string control_skin_path(std::string_view name);
/// Reads that file.
core::result<nlohmann::json> read_control_skin_file(const control_files& files,
                                                    std::string_view name);

/// Reads a skin: the default's colours, the skin's `theme` over them, the scheme's over those
/// (unless it is the default, which leaves a skin its own) and `over`'s `theme` over all.
/// `in` says what is wrong.
bool read_controls_look(sequence::json_reader& in, const sequence::picture_source& from,
                        const nlohmann::json& at, const look_colours& colours, controls_look& out,
                        const std::string& where, bool named);

/// `from`, each picture read once however often it is asked for (a skin cuts most of its parts from
/// a few).
sequence::picture_source once_each(sequence::picture_source from);

/// The number of a key a script's table gives an entry with no name ("#2": "2"), or nothing.
std::string_view entry_number(std::string_view key);

/// Whether `in` is an object with no keys but `known`; else says so, and which there are.
bool known_keys(sequence::json_reader& reader, const nlohmann::json& in,
                std::initializer_list<std::string_view> known, const std::string& where);

/// Which pictures a key can name.
enum class picture_wanted {
    palette,     ///< one with a palette
    full_colour, ///< an RGB or RGBA one
    any          ///< either
};
/// The error of a key that names a picture which is not there or is not of the kind wanted, so that
/// a page can tell it from what a script got wrong.
inline constexpr core::errc picture_fault = core::errc::unsupported;
/// Reads the picture `key` names, if it is there.
bool read_control_picture(sequence::json_reader& in, const sequence::picture_source& from,
                          const nlohmann::json& at, std::string_view key,
                          std::shared_ptr<const content::image>& out, const std::string& where,
                          picture_wanted wanted = picture_wanted::palette);
/// Reads the four numbers of `cut`.
bool read_control_cut(sequence::json_reader& in, const nlohmann::json& at, render::rect& out,
                      const std::string& where);
/// Whether `cut` is wholly inside `sheet`, and has something in it.
bool inside(const content::image& sheet, const render::rect& cut);
/// The part `cut` of `sheet` (a palette picture) by itself, or null where it is not wholly inside
/// it.
std::shared_ptr<const content::image> cut_out(const content::image& sheet, const render::rect& cut);

} // namespace starspeed::games::screens
