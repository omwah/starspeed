#pragma once

#include "content/content.h"
#include "games/common/audio/cue_names.h"
#include "games/common/ui/screen.h"

#include <memory>
#include <optional>
#include <vector>

namespace starspeed::games::screens {

/// Pictures shown one after another, each held for a number of display frames (the original's
/// Hyperspeed starts with three of these: the company's logos). A picture's colours are loaded a
/// frame before its picture is shown, so for that frame the old picture is in the new colours.
/// Any key ends the show; when it is over the screen pops itself.
class slide_screen final : public ui::screen {
public:
    std::string_view name() const override { return "intro"; }
    /// How many display frames the first picture is held, and each of the rest. (The first holds
    /// longer: the original is still loading while it is shown.)
    static constexpr int default_first_hold = 131, hold = 121;

    /// `first_hold` is how long the first picture stays: Hyperspeed's does not hold longer (121).
    explicit slide_screen(std::vector<std::shared_ptr<const content::image>> pictures, int first_hold = default_first_hold);

    /// A sound to start as the show begins (Hyperspeed's opening tune, which goes on after it).
    void play_first(cues::name cue) { first_cue_ = cue; }

    ui::screen_action update(ui::screen_context& ctx) override;
    void draw(ui::screen_context& ctx) override;

    /// The picture that is on the screen now and the one whose colours are loaded.
    const content::image& shown() const { return *pictures_[std::min(picture_, pictures_.size() - 1)]; }
    const content::image& colours() const { return *pictures_[std::min(palette_, pictures_.size() - 1)]; }
    bool finished() const { return finished_; }

private:
    std::vector<std::shared_ptr<const content::image>> pictures_;
    std::size_t picture_ = 0; ///< the picture on the screen
    std::size_t palette_ = 0; ///< the picture whose colours are loaded
    int first_hold_;          ///< display frames the first picture is held
    int frame_ = 0;           ///< display frames since the first picture appeared
    std::optional<cues::name> first_cue_;
    bool finished_ = false;
};

} // namespace starspeed::games::screens
