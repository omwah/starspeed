#pragma once

#include "audio/cue_map.h"
#include "core/layout.h"
#include "games/common/ui/ui.h"
#include "input/input.h"
#include "render/renderer.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::ui {

class screen;

struct screen_action;

/// What a screen can use while it runs.
struct screen_context {
    render::renderer& renderer;
    const input::input_state& input;
    const content::font& font;
    const theme& colors;
    int line_height = 9;
    audio::cue_player* sound = nullptr;          ///< where a screen starts sounds (null: none)
    const content::font* cockpit_font = nullptr; ///< the small lettering of the cockpit's messages (null: `font`)
    core::layout_space layout{};                 ///< the space of what is on display
    /// The simulation tick the game is at, from 1 and counted for every tick the game runs, whichever screen is on top
    /// (0 where a host or a test does not count: no time is taken to have passed under a screen then). A screen that is
    /// covered by another reads from it how long it was covered.
    std::uint64_t tick = 0;
    /// For a picture: how far it is drawn from the tick before `tick` to `tick`, in 65536ths. The
    /// default, 65536, is `tick` itself; a window that draws at the display's rate gives the part
    /// of the next tick gone by, so that what moves between the ticks (the views from outside the
    /// ship) is drawn that far between the last two, a tick late and as smooth between the ticks as
    /// at them. Updates leave it as it is.
    std::int32_t sub_tick = 65536;

    /// Starts the sound of this name (`games/common/audio/cue_names.h`), if there is a player.
    void play(std::string_view name, double fade_in = 0) const {
        if (sound)
            sound->play(name, fade_in);
    }
    /// Fades the tune playing out over `seconds`.
    void fade_music(double seconds) const {
        if (sound)
            sound->fade_out_music(seconds);
    }
    /// The tune asked for last and not ended since (empty: none, or no player).
    std::string_view tune() const { return sound ? sound->tune() : std::string_view(); }
    /// Reads what the sound of this name would play now, so that starting it takes no time.
    void prepare(std::string_view name) const {
        if (sound)
            sound->prepare(name);
    }
    /// Whether the game has a cue of this name (false with no player: nothing would be heard).
    bool has_cue(std::string_view name) const { return sound && sound->has_cue(name); }
    /// Starts the sound of this name as a voice that can be stopped (see `stop_voice`); 0 when
    /// nothing was started.
    audio::voice_id start_voice(std::string_view name, double fade_in = 0) const {
        return sound ? sound->play_voice(name, fade_in) : 0;
    }
    /// Fades a voice `start_voice` returned out over `fade_seconds` and stops it. (Without a player
    /// there is nothing to stop; a sound switched off has stopped what it played already.)
    void stop_voice(audio::voice_id id, double fade_seconds) const {
        if (sound)
            sound->stop_voice(id, fade_seconds);
    }
    /// Whether a voice `start_voice` returned is still sounding.
    bool voice_playing(audio::voice_id id) const { return sound && sound->voice_playing(id); }
    /// Starts the sound a number of the game's data or of a species means.
    void play_number(int effect) const {
        if (sound)
            sound->play_number(effect);
    }
};

/// What a screen lets a page opened over it draw behind itself: its own picture as it stands. The
/// screen stays under the page for as long as the page is up.
struct screen_backdrop {
    core::layout_space space{}; ///< the space it is laid out in
    std::function<void(screen_context&)> draw;
    std::function<const content::font&(const screen_context&)> font; ///< what its words are in
};

/// One screen of the game (title, chart, conversation, ...). Screens are small state machines:
/// `update` runs once per simulation tick with that tick's input, `draw` renders the current state.
class screen {
public:
    virtual ~screen() = default;
    /// Whether what is held now is to count as not held until it has been let go, as when the
    /// screen changes (a screen that changes what its keys do, without leaving the display); told
    /// once.
    virtual bool take_input_break() { return false; }
    /// Which screen of the game this is: a name that stays the same from run to run. (A screen that only plays
    /// another in its place answers with that one's.)
    virtual std::string_view name() const = 0;
    /// A number no other screen has had: of this screen, or of the one it is showing in its place.
    virtual std::uint64_t screen_serial() const { return serial_; }
    /// The screen that is shown: this one, or the one it shows in its place.
    virtual screen* shown_screen() { return this; }
    /// A hash of what the screen holds that decides how the game goes on and that the game's saved
    /// state does not (a cockpit's fight): 0 for a screen with none. A recording's checks hold it.
    virtual std::uint64_t run_hash() const { return 0; }
    /// The space the screen lays itself out in.
    virtual core::layout_space layout() const { return {}; }
    /// Whether the screen is drawn over the one under it, in that one's space.
    virtual bool keeps_layout() const { return false; }
    /// Told, before it opens, that `under` may be drawn behind it (a page over a room). A screen
    /// that has the display to itself does nothing with it.
    virtual void opens_over(screen_backdrop under) { (void)under; }
    virtual screen_action update(screen_context& ctx) = 0;
    virtual void draw(screen_context& ctx) = 0;
    /// Whether the window should keep the mouse to itself while this screen is up (the pointer
    /// hidden and held, so steering with it cannot run out of room or leave the window).
    virtual bool captures_mouse() const { return false; }
    /// Whether Escape does something here. On a screen that holds the mouse and has no use for Escape,
    /// Escape lets the mouse go.
    virtual bool uses_escape() const { return true; }
    /// Whether a mod's page may be opened over the screen by a key now.
    virtual bool takes_pages() const { return false; }
    /// Whether what the screen draws changes between the ticks (it is then drawn at the display's
    /// rate, with `screen_context::sub_tick`). Otherwise a picture is only drawn again when a tick
    /// has run or input has come.
    virtual bool moves_between_ticks() const { return false; }
    /// Whether what goes on here waits for the player to choose or to press a key.
    virtual bool asks_player() const { return false; }
    /// For a screen drawn a frame at a time at a fight's pace, as the original games' cockpit is
    /// (their fight world, not the wide one): the frames it has made so far, each a new picture.
    /// None for any other screen. The window may hold each frame's picture for the same number of
    /// refreshes (`sim::frame_cadence`); what is drawn is not changed.
    virtual std::optional<std::uint64_t> frames_made() const { return std::nullopt; }
    /// Opens such a page over the screen, which waits until it is left.
    virtual screen_action open_page(screen_context& ctx, std::unique_ptr<screen> page);
    /// Whether what a script asked to be opened (hooks/script_requests.h) may be opened over the
    /// screen now, with `open_page`: a safe point (the star chart; a cockpit with no fight on).
    virtual bool takes_requests() const { return false; }
    /// Asks for a save of the game as the screen stands, as its save key does, where the screen is
    /// at rest (what the key opens its dialog with is called, and no dialog comes of it while the
    /// campaign makes its automatic save). A screen that has no such key does nothing.
    virtual void ask_to_save() {}
    /// Whether a fight is on in the screen: from the first shot, or from the moment the attack is
    /// decided (a fleet's warning has started its countdown, or a meeting's fleet will engage),
    /// until it has ended or is called off (a practice fight from its start; ships that
    /// keep the peace are none). While the topmost cockpit on the stack holds one, the scripts'
    /// handlers draw no random number and nothing they ask for is opened.
    virtual bool holds_a_fight() const { return false; }
    /// Whether the screen is a cockpit (where a fight is held or not). A cockpit under a later one
    /// is one the ship has left: only the topmost says whether a fight is on.
    virtual bool is_a_cockpit() const { return false; }
    /// Whether the screen is the one a saved game being loaded resumes at (told `resumed` as it
    /// opens).
    virtual bool opened_by_load() const { return opened_by_load_; }
    /// Marks the screen as the one a load resumes at.
    void mark_opened_by_load() { opened_by_load_ = true; }
    /// Takes the mark away (it is for the load that made the screen alone).
    virtual void forget_opened_by_load() { opened_by_load_ = false; }

    /// What is told of the game as the screen comes on display, and as it leaves (the events of a
    /// chart opened, a cockpit come to, the ship out of the drive, an arrival). The session tells
    /// each once, on the tick: `opened` as the screen is first on display, after its
    /// `screen_opened`, in the order of their `order` (then as given); `closed` as it leaves, after
    /// its `screen_closed`. A screen a saved game being loaded opens tells none of them, and one
    /// that goes with the game a load left tells no `closed`. A `closed` must not use the screen,
    /// which may be gone by then.
    struct shown_tells {
        std::vector<std::pair<int, std::function<void()>>> opened;
        std::vector<std::function<void()>> closed;
    };
    void tell_when_shown(int order, std::function<void()> told) {
        tells_.opened.emplace_back(order, std::move(told));
    }
    void tell_when_closed(std::function<void()> told) { tells_.closed.push_back(std::move(told)); }
    /// Takes what is to be told of the screen on display (one that shows another in its place
    /// gives that one's).
    virtual shown_tells take_shown_tells() { return std::exchange(tells_, {}); }

private:
    static std::uint64_t next_serial() {
        static std::uint64_t last = 0;
        return ++last;
    }
    std::uint64_t serial_ = next_serial();
    bool opened_by_load_ = false;
    shown_tells tells_;

public:
    /// Where the screen, newly open, wants the freed pointer put (in units of its space); told
    /// once.
    virtual std::optional<std::pair<int, int>> take_pointer_place() { return std::nullopt; }
};

/// What a screen asks the stack to do after an update.
struct screen_action {
    enum class kind { none, push, pop, replace, quit, restart };
    kind what = kind::none;
    std::unique_ptr<screen> next; ///< for push, replace and restart

    static screen_action none() { return {}; }
    static screen_action pop() { return {kind::pop, nullptr}; }
    static screen_action quit() { return {kind::quit, nullptr}; }
    static screen_action push(std::unique_ptr<screen> s) { return {kind::push, std::move(s)}; }
    static screen_action replace(std::unique_ptr<screen> s) {
        return {kind::replace, std::move(s)};
    }
    /// Every screen goes, and `s` alone is on display (back to the title, say). With no screen, as `pop`.
    static screen_action restart(std::unique_ptr<screen> s) {
        return s ? screen_action{kind::restart, std::move(s)} : pop();
    }
};

inline screen_action screen::open_page(screen_context&, std::unique_ptr<screen> page) {
    return screen_action::push(std::move(page));
}

/// The screens on display, topmost first to receive input. Only the top screen is updated and
/// drawn.
class screen_stack {
public:
    void push(std::unique_ptr<screen> s) { screens_.push_back(std::move(s)); }
    /// Takes the top screen off (for a test or a host; screens leave by returning `pop`).
    void pop() { if (!screens_.empty()) screens_.pop_back(); }
    /// Takes the top screen off and hands it over (null with none).
    std::unique_ptr<screen> take_top() {
        if (screens_.empty())
            return nullptr;
        auto top = std::move(screens_.back());
        screens_.pop_back();
        return top;
    }
    bool empty() const { return screens_.empty(); }
    std::size_t size() const { return screens_.size(); }
    screen* top() const { return screens_.empty() ? nullptr : screens_.back().get(); }
    /// How many times the stack was started afresh (`screen_action::restart`).
    std::uint64_t restarts() const { return restarts_; }
    /// The screen at `index` from the bottom (null past the top).
    screen* at(std::size_t index) const {
        return index < screens_.size() ? screens_[index].get() : nullptr;
    }
    /// The names of the screens from the bottom to the top (see `screen::name`).
    std::vector<std::string> names() const {
        std::vector<std::string> out;
        for (const auto& s : screens_)
            out.emplace_back(s->name());
        return out;
    }

    /// Updates the top screen and applies its request. @return false once the game should quit
    /// (a screen asked, or the last screen was popped).
    bool update(screen_context& ctx);
    /// Does what the top screen asked (as `update` does with what its update answers).
    bool apply(screen_action action);
    void draw(screen_context& ctx);
    /// The space of what is on display: the top screen's, or of the one it is drawn over.
    core::layout_space layout() const;

private:
    std::vector<std::unique_ptr<screen>> screens_;
    std::uint64_t restarts_ = 0;
};

} // namespace starspeed::games::ui
