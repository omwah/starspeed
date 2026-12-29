#pragma once

#include "content/content.h"
#include "core/layout.h"
#include "ext/event_bus.h"
#include "games/common/hooks/script_requests.h"
#include "games/common/ui/screen.h"
#include "games/common/ui/ui.h"
#include "input/input.h"
#include "render/frame.h"
#include "render/renderer.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace starspeed::games::present {
class presentation;
}

namespace starspeed::games {

class preferences;

/// The running game as far as input and screens go, independent of any window or device: raw
/// input events go in, a picture comes out. The launcher drives it from SDL; tests drive it
/// directly.
class session {
public:
    /// `cockpit_font` is the small lettering of the cockpit's messages (empty: `font` serves).
    /// `drawing` makes what the screens draw with, and outlives the session (null: the original
    /// games' pictures).
    session(content::font font, input::bindings bindings, content::font cockpit_font = {},
            present::presentation* drawing = nullptr);
    ~session();
    session(const session&) = delete;
    session& operator=(const session&) = delete;

    ui::screen_stack& screens() { return stack_; }
    render::renderer& renderer() { return *renderer_; }
    /// The font the screens are given (`screen_context::font`).
    const content::font& font() const { return font_; }
    input::bindings& bindings() { return bindings_; }
    /// The actions of the run, whose codes the settings are laid over when they change (without
    /// this, the program's own).
    void set_actions(std::shared_ptr<const ui::action_registry> actions) {
        actions_ = std::move(actions);
    }

    /// What Alt-Q puts up, over whatever is on display (told whether that holds the mouse). Without
    /// it, Alt-Q is a key like any other.
    void set_quit_prompt(std::function<std::unique_ptr<ui::screen>(bool holds_mouse)> make) {
        quit_prompt_ = std::move(make);
    }

    /// What this tick's keys open over a screen that takes pages (see `ui::screen::takes_pages`).
    /// Without it, nothing.
    void set_page_keys(std::function<std::unique_ptr<ui::screen>(const input::input_state&)> keys) {
        page_keys_ = std::move(keys);
    }

    /// Where the screens' coming and going is told (`hooks::screen_opened`,
    /// `hooks::screen_closed`), and where a saved game being loaded is heard of (not owned; it must
    /// outlive the session; null: nowhere). Each screen is told once as it comes on the stack and
    /// once as it leaves, from the tick's own code: those the host put there before a tick as that
    /// tick begins, the rest as the tick's screen has done what it asked. As a saved game is
    /// loaded (`game_loaded`), every screen told of so far belongs to the game left: none of them
    /// is told of as it goes, whenever it goes (the load's own dialog included, so that each screen
    /// of the old game is told closed before the load or never). The screen the load resumes at
    /// (`ui::screen::opened_by_load`) is told `resumed` whenever it comes, after any screens on the
    /// way to it (a title the game goes through). Nothing is put together for either event while
    /// nobody listens.
    void set_events(ext::event_bus* events);

    /// Where the scripts' requests wait (hooks/script_requests.h), and what makes the screen one
    /// asks for (null with `why` set where it cannot be made). At the end of each tick the scripts'
    /// own events are delivered, the sounds and tunes asked for are played, and what waits to be
    /// opened is opened over the screen on top for as long as it takes requests. Without `make`,
    /// nothing asked for is opened (a walk reports what was asked).
    using request_maker = std::function<std::unique_ptr<ui::screen>(
        const hooks::script_request& request, std::string& why)>;
    void set_requests(std::shared_ptr<hooks::script_requests> requests, request_maker make);

    /// Where the screens start sounds (not owned; null for silence).
    void set_sound(audio::cue_player* sound) { sound_ = sound; }

    /// Whether sounds play (Alt-V switches them, as in the original, wherever keys are read).
    bool sound_on() const { return sound_on_; }

    /// Takes the sound's being on or off from the player's settings, and has Alt-V change it there, so that it is
    /// remembered.
    void set_preferences(std::shared_ptr<preferences> kept);

    /// Queues an input event for the next tick.
    void feed(const input::input_event& e);
    /// Convenience for tests and scripts: a key press and release ("key:return").
    void tap(const std::string& code);

    /// One simulation tick: the top screen sees this tick's input.
    /// @return false when the game has ended (the last screen closed).
    bool tick();

    /// Whether the window should hold the mouse: the screen on top wants it, and Escape has not let it go.
    /// While it is let go the mouse's movement is not seen, and a click takes it back (and does nothing else).
    bool captures_mouse() const { return !mouse_let_go_ && screen_holds_mouse(); }
    /// Where the window should put the pointer now (in pixels of the picture), if anywhere (a
    /// screen asks as it opens). The pointer then counts as there, without having moved.
    std::optional<std::pair<int, int>> take_pointer_place();

    /// Draws the current screen and returns its picture, as the renderer makes it in place (the
    /// same bytes as `render::execute_software` makes of the frame it describes). `sub_tick` is how
    /// far the picture is from the tick before the last to the last, in 65536ths (see
    /// `ui::screen_context::sub_tick`; 65536, the default: at the last tick).
    const content::image& draw(std::int32_t sub_tick = 65536);
    /// Draws the current screen and returns the frame told in its layers (`render::frame`: the
    /// planes under the meshes, the meshes, the planes over them), for an executor to make the
    /// picture of; good until the renderer draws again. The picture `draw` returns is the one
    /// `render::execute_software` makes of it.
    render::frame draw_frame(std::int32_t sub_tick = 65536);

    /// Whether the renderer keeps a frame's layer of meshes apart for an executor to read the
    /// frame's description (`render::two_plane_renderer::set_layers_kept`; a renderer that keeps
    /// no planes has nothing to keep). The pictures are the same either way.
    void describe_frames(bool on);
    /// Draws from here on with a new renderer of the presentation's, which now draws another way
    /// (the original games' models drawn by the GPU, or not): the palette and what is on the
    /// screen are taken over, a pixel a unit. Called between the ticks, before a picture.
    void renew_renderer();

    /// Whether the screen on top changes between the ticks (`ui::screen::moves_between_ticks`).
    bool moves_between_ticks() const { return stack_.top() && stack_.top()->moves_between_ticks(); }
    /// The frames the screen on top has made, where it is drawn a frame at a time at a fight's
    /// pace (`ui::screen::frames_made`).
    std::optional<std::uint64_t> frames_made() const {
        return stack_.top() ? stack_.top()->frames_made() : std::nullopt;
    }
    /// The screen on display (see `ui::screen::screen_serial`; 0 with none).
    std::uint64_t on_display() const { return stack_.top() ? stack_.top()->screen_serial() : 0; }

private:
    content::font font_;
    content::font cockpit_font_;
    input::bindings bindings_;
    std::shared_ptr<const ui::action_registry> actions_ = std::make_shared<ui::action_registry>();
    input::input_state state_;
    ui::theme theme_;
    present::presentation* drawing_ = nullptr;
    std::unique_ptr<render::renderer> renderer_;
    core::layout_space layout_; ///< of what is on display, as last fitted
    std::uint64_t ticks_ = 0;   ///< the ticks the game has run (see `ui::screen_context::tick`)
    int per_unit_ = 1;          ///< pixels of the picture to a unit of it
    ui::screen_stack stack_;
    audio::cue_player* sound_ = nullptr;
    bool sound_on_ = true;
    std::shared_ptr<preferences> preferences_;
    std::function<std::unique_ptr<ui::screen>(bool holds_mouse)> quit_prompt_;
    std::function<std::unique_ptr<ui::screen>(const input::input_state&)> page_keys_;

    void switch_sound(bool on);
    /// Has the background sound that the screens shown call for heard (cues.json, "places"): the
    /// topmost screen that has a say chooses, and a screen with none leaves it to the one under it.
    void sound_the_place();

    ext::event_bus* events_ = nullptr;
    ext::event_bus::token loaded_token_ = 0, started_token_ = 0;
    std::shared_ptr<hooks::script_requests> requests_;
    request_maker make_requested_;
    /// A screen on the stack as it was last told of.
    struct shown {
        std::uint64_t serial = 0;
        std::string name;
        bool resumed = false;
        bool old = false; ///< of a game a load has left: its leaving is not told
        std::vector<std::function<void()>> closed; ///< what its leaving tells besides
    };
    std::vector<shown> shown_;
    bool loading_ = false; ///< a game was loaded and the screen it resumes at has not come yet
    std::uint64_t restarts_seen_ = 0; ///< the stack's restarts as last looked at
    /// Tells of the screens that left the stack and came on it since the last time, and ends a
    /// load whose screen has come.
    void tell_screens();
    void tell_changes();
    /// The screens on the stack as a saved game was loaded: they are of the game left, and a fight
    /// one of them holds is not the loaded game's.
    std::vector<std::uint64_t> left_by_load_;
    /// The end of a tick: the scripts' events delivered, their sounds played, what they asked for
    /// opened.
    void settle(ui::screen_context& ctx);
    /// A 3D scene placed `before` (or `instead`) at a moment, made and put in place of the screen
    /// on top while that has only just come and has been told of nothing: that screen is held back
    /// until the scene has ended. Only one asked on `this_tick` (the requests' count of ticks).
    void hold_for_placed_scene(std::uint64_t this_tick);
    /// Makes what is asked (null where it cannot be, said on the error stream).
    std::unique_ptr<ui::screen> make_asked(const hooks::script_request& asked);
    /// Has the save a script asked for made (hooks/script_requests.h), where the screen on top can
    /// be saved as it stands.
    void make_save_asked();
    std::uint64_t settled_top_ = 0;            ///< the screen on top as the last tick ended
    std::uint64_t save_tried_ = 0, saved_ = 0; ///< the ticks it was last tried and made (0: never)
    /// The last 3D scene a moment placed that was opened: another placed waits while it is on top.
    std::uint64_t placed_serial_ = 0;

    bool mouse_let_go_ = false;
    input::input_code taking_back_; ///< the button whose click took the mouse back, until it is let up

    /// A key or button held as the screen changes from `before` does nothing on the new one until pressed again.
    void note_screen(std::uint64_t before);
    /// Tells the renderer and the pointer the space of what is on display.
    void fit_space();
    /// Has the screens draw the frame.
    void draw_screens(std::int32_t sub_tick);

    bool screen_holds_mouse() const { return stack_.top() && stack_.top()->captures_mouse(); }
};

} // namespace starspeed::games
