#pragma once
// The window's preview: a 3D scene of a pack played by the game itself, in this program, and
// shown at any tick. It is set up as `starspeed --scene3d` sets one up, with settings, saved games
// and mods of its own, so that the user's are not read, and with the seed the studio's `render`
// uses, so that both draw the same picture.

#include "content/content.h"
#include "core/error.h"
#include "engine/render/gpu_surface.h"
#include "studio/core/project.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace starspeed::games::host {
class game_host;
} // namespace starspeed::games::host
namespace starspeed::games::common {
class campaign;
} // namespace starspeed::games::common
namespace starspeed::games::ui {
class screen;
} // namespace starspeed::games::ui

namespace starspeed::studio {

/// The samples of a second of the preview's sound, each a left and a right one.
inline constexpr int preview_rate = 48000;

/// What takes the preview's sound: stereo 16-bit samples at `preview_rate`.
using audio_sink = std::function<void(std::span<const std::int16_t>)>;

/// The game, loaded once for a pack as it is (changes held and not saved included).
class stage {
public:
    /// `gpu` draws the pictures (null: software).
    static core::result<std::unique_ptr<stage>> open(const project& pack,
                                                     std::shared_ptr<render::gpu_surface> gpu);
    ~stage();
    stage(const stage&) = delete;
    stage& operator=(const stage&) = delete;

    /// The pack's game as it is loaded here.
    games::host::game_host& host();

    /// Puts the scene `name` at its start. The game's session, and so what its renderer has made
    /// ready, is kept from the scene before.
    core::result<void> play(const std::string& name, const std::string& args = {},
                            const std::vector<int>& answers = {});

    /// Makes a screen of the game (a talk) from the game as it is at its start.
    using screen_maker = std::function<core::result<std::unique_ptr<games::ui::screen>>(
        games::common::campaign&)>;
    /// Puts the screen `make` gives on the stage in a scene's place.
    core::result<void> show(screen_maker make);
    /// The screen on top (null: none), and a key pressed and let go (`key:return`).
    games::ui::screen* screen();
    void tap(const std::string& key);

    /// Runs to after the tick `tick` of the scene (0: its first), from the start again where that
    /// is behind. A scene that ends sooner stops at its end.
    core::result<void> seek(std::int64_t tick);

    /// Hands the sound of every tick run from here on to `sink` (none: it is not heard). The
    /// sounds and the tune go on as the scene runs whether they are heard or not, so that what is
    /// heard from a moment reached is what the game would sound there.
    void listen(audio_sink sink);

    /// The picture at the tick reached; the last one drawn, where the scene has ended (null: none
    /// has been drawn). Good until the next call.
    const content::image* picture();

    std::int64_t at() const; ///< the tick reached (-1: none)
    bool ended() const;

private:
    struct state;
    explicit stage(std::unique_ptr<state> held);
    std::unique_ptr<state> state_;
};

} // namespace starspeed::studio
