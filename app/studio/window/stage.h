#pragma once
// The window's preview: a 3D scene of a pack played by the game itself, in this program, and
// shown at any tick. It is set up as `starspeed --scene3d` sets one up, with settings, saved games
// and mods of its own, so that the user's are not read, and with the seed the studio's `render`
// uses, so that both draw the same picture.

#include "content/content.h"
#include "core/error.h"
#include "engine/render/gpu_surface.h"
#include "studio/core/project.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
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

/// A place of the scene's world: right, ahead, up, in whole units.
using stage_point = std::array<double, 3>;

/// Where a body is and the way its right, ahead and up point.
struct stage_frame {
    stage_point origin{}, right{1, 0, 0}, ahead{0, 1, 0}, up{0, 0, 1};
};

/// A viewpoint outside the scene's cameras: where from, what it aims at and its field of view.
struct stage_viewpoint {
    stage_point eye{}, aim{};
    int fov = 50;
    friend bool operator==(const stage_viewpoint&, const stage_viewpoint&) = default;
};

/// The game, loaded once for a pack as it is (changes held and not saved included).
class stage {
public:
    /// `gpu` draws the pictures (null: software), with the lighting at `lights`: off, medium or
    /// high (empty: as the game chooses).
    static core::result<std::unique_ptr<stage>> open(const project& pack,
                                                     std::shared_ptr<render::gpu_surface> gpu,
                                                     const std::string& lights = {});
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
    using screen_maker =
        std::function<core::result<std::unique_ptr<games::ui::screen>>(games::common::campaign&)>;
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

    /// Draws the scene's pictures from `from` in place of its own cameras and cockpits (none:
    /// as the scene has them). What happens in the scene is the same either way.
    void look_from(const std::optional<stage_viewpoint>& from);
    const std::optional<stage_viewpoint>& looking_from() const;
    /// The body `id` of the scene at the tick reached (none: there is none).
    std::optional<stage_frame> body(const std::string& id);
    /// Where a place of a set file (a point, or one found from a body or a dock) is at the tick
    /// reached (none: the scene has no such place).
    std::optional<stage_point> where(const std::string& place);
    /// Where a place falls in the last picture, as shares of its width and height (none: behind
    /// the eye, or no scene is shown).
    std::optional<std::array<double, 2>> on_picture(const stage_point& at);
    /// Where the pictures are drawn from, and the way it looks (none: no scene is shown).
    std::optional<stage_frame> eye();
    /// Where the scene's own camera is at the tick reached.
    std::optional<stage_point> own_eye();

    /// The part of the last picture that shows the world, in units of the picture's space
    /// (`width` by `height`): a camera's fills it, a cockpit's is its window.
    struct window {
        double left = 0, top = 0, wide = 0, high = 0;
        double cx = 0, cy = 0; ///< where the way it looks meets the picture
        double focal = 0;      ///< units of the picture for a unit of the world a unit away
        double width = 0, height = 0;
    };
    /// (None: no scene is shown, or none has been drawn.)
    std::optional<window> seen_through();

    std::int64_t at() const; ///< the tick reached (-1: none)
    bool ended() const;

private:
    struct state;
    explicit stage(std::unique_ptr<state> held);
    std::unique_ptr<state> state_;
};

} // namespace starspeed::studio
