#pragma once
// A talk held over a live cockpit: a call. It begins on the view screen, which the cockpit goes on
// flying under, its words two lines at a time and turning by themselves; the player takes it full
// screen, where the talk is the page it always is, to answer. This holds the talk and its state and
// is its presenter; it knows nothing of fights, ships or the campaign. The cockpit gives it its
// ticks and its keys and does what it asks.

#include "games/common/screens/talk_host.h"
#include "games/common/screens/talk_layout.h"
#include "games/common/ui/screen.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::screens {

class conversation_screen;

class live_call {
public:
    /// Where a call is.
    enum class state {
        connecting, ///< the picture opens on the view screen
        speaking,   ///< the words turn by themselves
        waiting,    ///< an answer is wanted
        growing,    ///< it goes to full screen
        full,       ///< the whole screen, and the keys, are the talk's
        closing,    ///< hung up or run out: the picture goes away
        ended,
    };
    /// How a call was hung up: by the player's key, by the caller after waiting too long, or by
    /// the drive taking the tug away.
    enum class hang_up { key, dropped, drive };
    /// What the cockpit knows of the fight, for the strip over the call.
    struct alert {
        std::optional<int> hull; ///< what the hull has left (none: the ship wears none)
        bool fight = false, hit = false, collision = false;
    };
    /// What the call asked for at a tick.
    struct step {
        std::unique_ptr<ui::screen> page; ///< a page it opens over the cockpit
        bool pause = false;               ///< the pause is asked for (at full screen)
        ui::screen_action through;        ///< a game loaded or the program left
        std::string notice;               ///< a line for the console
    };
    /// What the maker of a call gives it.
    struct handlers {
        /// Asked once after a talk that ran to its end or was hung up: what leaves the cockpit
        /// for what the talk led to (empty: the cockpit stays).
        std::function<std::function<std::unique_ptr<ui::screen>()>()> conclude;
        /// Told of a call hung up (not of one talked to its end, nor of one cut by the tug's loss).
        std::function<void(hang_up how)> hung_up;
        /// Told of a call cut short, before the talk is ended.
        std::function<void()> cutting;
        /// Told of a call cut short, after the talk is ended.
        std::function<void()> dropped;
        /// A page the call opened has gone: the ship is taken back.
        std::function<void()> page_closed;
        /// The speaker's name.
        std::string speaker;
        /// And their species' number.
        int species = 0;
    };

    /// `talk` is a conversation of the translator display with captions; its opening has been made
    /// and nothing of it has been shown.
    live_call(std::unique_ptr<ui::screen> talk, talk_layout::live_call_look look, handlers told);
    ~live_call();
    live_call(const live_call&) = delete;
    live_call& operator=(const live_call&) = delete;

    state where() const { return state_; }
    int species() const { return told_.species; }
    /// A call a saved game held: it goes on at its speech with no connecting, and at full screen
    /// where it was saved so (a save is no way back to the view screen).
    void reopen(bool full);
    /// Whether the keys and the pointer are the call's, and the cockpit flies with none.
    bool holds_input() const {
        return state_ == state::growing || state_ == state::full || state_ == state::closing;
    }
    bool full_screen() const {
        return state_ == state::full ||
               (state_ == state::closing && from_full_ && ticks_ < words_fade_ticks);
    }
    /// Whether the talk is still being had (not on its way out or gone).
    bool talking() const { return state_ != state::closing && state_ != state::ended; }
    bool over() const { return state_ == state::ended; }
    /// The talk (null once it has ended).
    const conversation_screen* talk() const;
    conversation_screen* talk();

    const talk_layout::live_call_look& look() const { return look_; }

    /// The key that called is pressed again, from the pilot's seat: the call is taken full screen.
    void answer();
    /// A tick, with the player's input.
    step update(ui::screen_context& ctx);
    /// The call is cut short: the tug is lost, or in the drive, or a fight begins. `ctx`, where
    /// the cockpit goes on, stops the talk's tune (null: every sound is stopped as it is left).
    /// With `drive` the drive takes the tug away, which counts as hanging up.
    void cut(ui::screen_context* ctx, bool drive = false);
    /// What the cockpit does after a talk that ended of itself or was hung up (see
    /// `handlers::conclude`); empty where it was cut, and where it has been asked already.
    std::function<std::unique_ptr<ui::screen>()> conclude();
    bool hung_up() const { return hung_up_; }
    /// What the strip over the call shows.
    void set_alert(const alert& now) { alert_ = now; }
    const alert& shown_alert() const { return alert_; }
    /// The ticks the caller has waited for an answer (0: none is wanted). For tests.
    int waited() const { return state_ == state::waiting ? ticks_ : 0; }
    /// Whether a page the call opened is over the cockpit: the ship is taken back as it goes.
    bool page_out() const { return page_out_; }
    /// A page has gone from over the cockpit (one of the call's, or any other).
    void uncovered();
    /// Whether what is held now is to count as not held, as the call goes full screen and as it
    /// leaves it; told once.
    bool take_input_break() { return std::exchange(input_break_, false); }

    /// Draws the call on the view screen: `window` is the cockpit's window, `screen` the whole of
    /// the cockpit's space (the picture grows from the one to the other, and shrinks back).
    void draw_over(ui::screen_context& ctx, const render::rect& window, const render::rect& screen);
    /// Draws the call at full screen, in the talk's own space.
    void draw_full(ui::screen_context& ctx);

    // (For tests.)
    int page() const { return page_; }
    const std::vector<std::string>& lines() const { return lines_; }

private:
    class presenter;
    void shown(const std::string& words);
    void wrap(const render::renderer& r);
    void end(ui::screen_context* silence);
    /// Begins the going of the picture, after which the call has ended.
    void close();
    /// The picture coming up on the view screen (`tick` from 0 to `connect_ticks`), and going.
    void draw_coming(render::renderer& r, const render::rect& window, const render::rect& screen,
                     int tick);
    /// The ticks the replies and the keys take to come up on the full screen, and to go.
    static constexpr int words_fade_ticks = 12;
    void go_full(const render::renderer& r);
    /// The sounds and lines of an answer waited for; hangs the call up when it has waited long
    /// enough.
    void wait_tick(ui::screen_context& ctx, step& out);
    void hang_up_now(ui::screen_context& ctx, hang_up how);
    void draw_alert(ui::screen_context& ctx, int x, int y);
    std::string named(const std::string& words) const;
    int pages() const;
    int page_time() const;
    void take_full_keys(ui::screen_context& ctx, step& out);
    step talk_step(ui::screen_context& ctx, step out, bool just_full);

    talk_host talk_;
    talk_layout::live_call_look look_;
    handlers told_;
    std::shared_ptr<presenter> presenter_;
    state state_ = state::connecting;
    int ticks_ = 0;     ///< since the state began
    int age_ = 0;       ///< since the call began
    std::string words_; ///< what is said now
    std::vector<std::string> lines_;
    bool wrap_due_ = false;
    int page_ = 0, page_ticks_ = 0;
    bool go_on_ = false;     ///< the only answer is to go on, and it is given
    bool from_full_ = false; ///< the call is closing from the full screen
    // Hanging up by the held key.
    bool holding_ = false;
    int held_ = 0, tapped_ = 0;
    bool hung_up_ = false, concluded_ = false, page_out_ = false, input_break_ = false;
    alert alert_;
};

} // namespace starspeed::games::screens
