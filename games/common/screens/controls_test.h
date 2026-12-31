#pragma once
// A page that shows every control of games/common/ui/controls.h, to try them by pointer, keys and
// pad: opened by `starspeed --data <pack> --ui-test` for a pack that gives
// `layouts/controls_test.json`, its skins (colours of the pack's palette, and pictures cut from the
// pack's own), each in every colour scheme there is.

#include "content/content.h"
#include "core/error.h"
#include "core/layout.h"
#include "games/common/screens/control_skin_json.h"
#include "games/common/screens/page_draw.h"
#include "games/common/sequence/sequence_screen.h"
#include "games/common/ui/control_skin.h"
#include "games/common/ui/controls.h"
#include "games/common/ui/screen.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace starspeed::games::screens {

using controls_test_files = control_files;
using controls_test_skin = controls_look;

/// What the page's file gives.
struct controls_test_setup {
    core::layout_space space{};
    render::rect area{};                           ///< where the controls are laid out
    std::shared_ptr<const content::image> palette; ///< the picture whose palette the page draws in
    std::shared_ptr<const content::image> icon;    ///< the page's one picture
    std::vector<controls_test_skin> skins;         ///< in the scheme the file asks for
    int scheme = 0;                                ///< which that is, of `ui::control_schemes`
    /// Every skin in every scheme, by the scheme (empty where the file names no palette).
    std::vector<std::vector<controls_test_skin>> schemes;
};

/// Reads `layouts/controls_test.json` and the pictures it names. Where its `palette` names a
/// picture in full colour, which has none, the page is in `game`, the game's palette.
/// `in_full_colour`: for a display that draws the colours of the skins and schemes as they are,
/// with none put in the palette.
core::result<controls_test_setup> read_controls_test(const controls_test_files& files,
                                                     const sequence::picture_source& pictures,
                                                     const ui::colour_names* names = nullptr,
                                                     const content::palette& game = {},
                                                     bool in_full_colour = false);

/// The values the page's controls show.
struct controls_test_values {
    int skin = 0, scheme = 0, tab = 0, sail = 40, course = 0;
    bool lamps = false;
    std::string ship = "Test ship";
    std::string last = "nothing yet"; ///< what was last taken
    std::string crate, good;          ///< the line chosen of each list
};

class controls_test_screen final : public ui::screen {
public:
    explicit controls_test_screen(controls_test_setup setup) : setup_(std::move(setup)) {
        values_.scheme = setup_.scheme;
    }

    std::string_view name() const override { return "controls_test"; }
    core::layout_space layout() const override { return setup_.space; }
    ui::screen_action update(ui::screen_context& ctx) override;
    void draw(ui::screen_context& ctx) override;

    const controls_test_values& values() const { return values_; }
    const ui::control_set& controls() const { return set_; }

private:
    ui::control_page describe() const;
    void lay_out(ui::screen_context& ctx);
    const controls_test_skin& skin() const {
        const auto& skins = setup_.schemes.empty()
                                ? setup_.skins
                                : setup_.schemes[static_cast<std::size_t>(values_.scheme)];
        return skins[static_cast<std::size_t>(values_.skin)];
    }

    controls_test_setup setup_;
    controls_test_values values_;
    mutable kept_pictures kept_; ///< the skins' pictures in full colour, at the size they are drawn
    ui::control_set set_;
};

} // namespace starspeed::games::screens
