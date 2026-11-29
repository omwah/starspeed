#pragma once

#include "content/content.h"
#include "games/common/screens/dissolve.h"
#include "games/common/ui/screen.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace starspeed::games::screens {

/// The first screens of the original: pictures that dissolve in one over another (a scatter of
/// pixels, the same order every time), each held for a moment, and then dissolved away to black.
/// Any key cuts the holds short (not the dissolves). When it is over the screen pops itself.
class intro_screen final : public ui::screen {
public:
    std::string_view name() const override { return "intro"; }
    /// How many pixels a dissolve puts in with each frame (the display's refresh).
    static constexpr int pixels_per_frame = 0x1C9;
    /// How long a picture is held, in ticks of the game's 60 Hz clock.
    static constexpr int hold_ticks = 100;

    explicit intro_screen(std::vector<std::shared_ptr<const content::image>> pictures);

    ui::screen_action update(ui::screen_context& ctx) override;
    void draw(ui::screen_context& ctx) override;

    /// What the screen shows now (320 x 200).
    const content::image& shown() const { return shown_; }
    bool finished() const { return phase_ == phase::done; }
    /// Whether a picture is being held (between dissolves).
    bool holding() const { return phase_ == phase::holding; }

private:
    enum class phase { dissolving, holding, done };
    void begin_dissolve();
    void dissolve_frame();

    std::vector<std::shared_ptr<const content::image>> pictures_;
    content::image shown_;
    content::image black_;
    std::size_t next_ = 0; ///< the picture that comes next (one past the last: the black)
    const content::image* target_ = nullptr;
    phase phase_ = phase::dissolving;
    dissolve dissolve_;
    int clock_ = 0;        ///< ticks of the game's clock in the hold
    int skip_ = 0;         ///< the game's clock misses one simulation tick in seven
    bool key_seen_ = false;
    bool palettes_set_ = false;
};

} // namespace starspeed::games::screens
