#pragma once
// A page that shows every control of games/common/ui/controls.h, to try them by pointer, keys and
// pad: opened by `starspeed --data <pack> --ui-test` for a pack that gives
// `layouts/controls_test.json`, its skins (colours of the pack's palette, and pictures cut from the
// pack's own).

#include "content/content.h"
#include "core/error.h"
#include "core/layout.h"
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

/// The bytes of a file of the game by its path ("pictures/frame.png"), or nothing.
using controls_test_files =
    std::function<std::optional<std::vector<std::uint8_t>>(const std::string&)>;

struct controls_test_skin {
    std::string name;
    int clear = 0;                                  ///< the page's ground
    std::shared_ptr<const content::image> backdrop; ///< over it, if any
    ui::control_skin looks;
};

/// What the page's file gives.
struct controls_test_setup {
    core::layout_space space{};
    render::rect area{};                           ///< where the controls are laid out
    std::shared_ptr<const content::image> palette; ///< the picture whose palette the page draws in
    std::shared_ptr<const content::image> icon;    ///< the page's one picture
    std::vector<controls_test_skin> skins;
};

/// Reads `layouts/controls_test.json` and the pictures it names.
core::result<controls_test_setup> read_controls_test(const controls_test_files& files,
                                                     const sequence::picture_source& pictures);

/// The values the page's controls show.
struct controls_test_values {
    int skin = 0, tab = 0, sail = 40, course = 0;
    bool lamps = false;
    std::string ship = "Test ship";
    std::string last = "nothing yet"; ///< what was last taken
};

class controls_test_screen final : public ui::screen {
public:
    explicit controls_test_screen(controls_test_setup setup) : setup_(std::move(setup)) {}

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
        return setup_.skins[static_cast<std::size_t>(values_.skin)];
    }

    controls_test_setup setup_;
    controls_test_values values_;
    ui::control_set set_;
};

} // namespace starspeed::games::screens
