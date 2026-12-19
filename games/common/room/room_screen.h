#pragma once
// The screen of a room, `room.<name>`: a picture the player points into. Each tick it runs the
// room's script where what it waits for has come, takes the player's pointer and keys, and plays
// the objects' sprites on a tick; it draws the backdrop, the objects in their order, the captions,
// and over what is pointed at its name (with a frame about it where the keys chose it).
//
// The pointer points at what is under it, and a click acts on it (its `on_click`); Tab and the
// arrows (a pad's shoulders and its pad) go from one thing pointed at to the next, and Return (a
// pad's South) acts on the one chosen. While a handler that blocks runs, nothing is pointed at
// and nothing acted on: only the leave key (Escape, a pad's East) does anything, and it leaves the
// room however it is (unless the room says it leaves only by its script). However the room is
// left, every sound it started and has not stopped is stopped. It takes no page and no request,
// and is no place to save from: what a script asks to be opened waits until it has gone.
//
// In a room with a player's actor and walkable areas, a click on the floor (on nothing pointed
// at) walks the actor there, and acting on an object that has a `walk_to` (by the pointer or the
// keys) walks the actor there first and acts on it as the actor arrives (another click meanwhile
// goes where it points instead; a hidden player's actor is walked by no click, and a click whose
// walk is refused does nothing). Actors are drawn at the room's scale for where they stand, and the
// backdrop's walk-behinds over what stands behind them.
//
// Words said in the room stand in boxes over the objects that say them (the speech-skip key, the
// act key, ends those a handler waits on), and a choice's answers in a strip at the bottom, taken
// with the pointer, the arrows and Tab, Return or a pad. A talk a script asks for is shown in the
// room the same way, its words over the object that speaks for it and its offers in the strip, or,
// where the player has asked for talks as menus, on the talk's own page over the room.

#include "content/content.h"
#include "games/common/room/room_director.h"
#include "games/common/room/room_script.h"
#include "games/common/screens/talk_presenter.h"
#include "games/common/ui/screen.h"
#include "games/common/ui/talk_boxes.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace starspeed::games::room {

class screen final : public ui::screen {
public:
    struct assets {
        std::unique_ptr<director> room;
        std::shared_ptr<room_script> script;
        /// The picture behind it (null: none, the set's colour under everything).
        std::shared_ptr<const content::image> backdrop;
        int colour = 0; ///< the palette entry under everything
        /// Told once as the room is entered (before its script first runs), as an object is
        /// clicked or chosen (its id), and once as it is left.
        std::function<void()> entered;
        std::function<void(const std::string& object)> clicked;
        std::function<void()> left;
        /// Told last as the room is left, with its screen (none: nothing).
        std::function<void(const screen&)> done;
        /// Told as an answer of a script's choice is taken: the choice's name (or its number in
        /// the room, as words) and the answer's number.
        std::function<void(const std::string& choice, int answer)> chose;
        /// A font of the game's by name, for a box that names one (none, or null: the screen's).
        std::function<std::shared_ptr<const content::font>(std::string_view)> font;
        /// Makes the talk with the species `species` to be shown in the room through `presenter`,
        /// or, with none, on its own page over the room: its screen, or null with `why` (none: the
        /// game has no talks for rooms).
        std::function<std::unique_ptr<ui::screen>(
            int species, std::shared_ptr<screens::talk_presenter> presenter, std::string& why)>
            talk;
        /// Whether the player has asked for talks as menus: on their own page, not in the room.
        std::function<bool()> talks_as_menus;
    };
    explicit screen(assets a);
    ~screen() override;
    screen(const screen&) = delete;
    screen& operator=(const screen&) = delete;

    std::string_view name() const override { return name_; }
    core::layout_space layout() const override { return assets_.room->setup().space; }
    ui::screen_action update(ui::screen_context& ctx) override;
    void draw(ui::screen_context& ctx) override;
    bool uses_escape() const override { return true; }

    director& room() { return *assets_.room; }
    const director& room() const { return *assets_.room; }
    /// The object pointed at (-1: none), and whether the keys chose it (it then has a frame).
    int pointed() const { return pointed_; }
    bool chosen_by_keys() const { return by_keys_; }
    /// Whether a handler that blocks runs: the player's pointer and keys do nothing meanwhile.
    bool blocked() const { return assets_.script->blocking(); }
    /// Whether the room has been left (its screen goes at the update it was left in), and why it
    /// was, where its script failed (empty: it did not).
    bool over() const { return over_; }
    const std::string& failure() const { return failure_; }
    /// The voices the screen has playing for the room's sounds (for tests).
    std::size_t voices() const { return voices_.size(); }
    /// The talk shown in the room (null: none), and whether one is on its own page over it.
    const ui::screen* talk() const { return talk_.get(); }
    bool talk_on_page() const { return talk_page_; }
    /// The look and the place of the words `said`, and of the strip of the choice up, as they are
    /// drawn with `font` (for tests).
    ui::words_box_look speech_look(const render::renderer& r, const content::font& font,
                                   const ui::theme& colours, const line& said) const;
    ui::answer_list_look strip_look(const content::font& font, const ui::theme& colours,
                                    const choice_up& up) const;
    /// The object to be acted on as the player's actor arrives (-1: none).
    int pending_act() const { return pending_act_; }
    /// The answer chosen in the strip (from 0).
    int strip_chosen() const { return strip_.selected(); }
    /// The page the words of that number show (from 0; for tests).
    int words_page(std::int64_t id) const {
        const auto at = pages_.find(id);
        return at == pages_.end() ? 0 : at->second.page();
    }

private:
    ui::screen_action finish(ui::screen_context& ctx);
    void play_sounds(ui::screen_context& ctx);
    void stop_voices(audio::cue_player* sound);
    /// The player's pointer and keys, with no handler blocking.
    void point(ui::screen_context& ctx);
    /// Acts on the object `index`: where the player's actor walks to it first, it is sent there
    /// (and the object acted on as it arrives); else its `on_click` runs.
    void act(int index);
    /// The object `index` is acted on: its `on_click` runs.
    void act_now(int index);
    /// The player's actor that clicks walk: shown, in a room with walkable areas (-1: none).
    int walking_player() const;
    /// The player's actor is sent to (`x`, `y`) of the room, where the room has one that walks.
    void walk_player(int x, int y);
    /// The walk to an object to act on has ended: it is acted on, unless the walk was stopped.
    void arrive();
    /// A walk to act on an object is let go (its end, kept for it, taken).
    void drop_pending();
    bool failed(room_script::state s);
    /// The player at a choice: the pointer, the keys and a pad.
    void answer_choice(ui::screen_context& ctx);
    /// The answers of the choice up in the strip, put afresh as a new one comes up.
    void show_choice();
    /// Starts the talk a script asked for: in the room, or on its own page (put in `page`).
    bool start_talk(ui::screen_context& ctx, const talk_asked& asked,
                    std::unique_ptr<ui::screen>& page);
    /// The talk shown in the room has ended (or is dropped): what it said goes, and its thread
    /// goes on.
    void end_talk();
    const content::font& font_of(const ui::screen_context& ctx, const std::string& name);
    /// The measures of the boxes for `font`, from the default talk page's.
    struct box_base {
        int text = 9, row = 10, margin = 6, pad = 4, button_h = 14, step = 16;
    };
    box_base base_of(const content::font& font) const;

    assets assets_;
    std::string name_;
    bool begun_ = false, over_ = false;
    std::string failure_;
    int pending_act_ = -1;          ///< the object acted on as the player's actor arrives
    std::int64_t pending_walk_ = 0; ///< and the walk there
    /// The backdrop's pixels of each walk-behind, and where they are drawn.
    struct cut {
        content::image picture;
        int x = 0, y = 0;
    };
    std::vector<cut> behinds_;
    int pointed_ = -1;
    bool by_keys_ = false;
    std::map<std::int64_t, audio::voice_id> voices_;
    audio::cue_player* sound_ = nullptr;
    std::optional<content::palette> found_palette_;
    std::map<std::int64_t, ui::words_box> pages_; ///< the page each line of words shows
    /// A line of words as measured and wrapped, once: its box's look (but its place), its size,
    /// its lines and its pages.
    struct shaped {
        ui::words_box_look look;
        int w = 1, h = 1, pages = 1;
        std::vector<std::string> lines;
    };
    mutable std::map<std::int64_t, shaped> shapes_;
    const shaped& shape_of(const render::renderer& r, const content::font& font,
                           const ui::theme& colours, const line& said) const;
    ui::answer_list strip_;
    int strip_shown_ = 0; ///< the serial of the choice whose answers are in the strip
    std::map<std::string, std::shared_ptr<const content::font>, std::less<>> fonts_;
    class presenter;
    std::shared_ptr<presenter> presenter_;
    std::unique_ptr<ui::screen> talk_;
    ui::screen::shown_tells talk_tells_;
    std::uint64_t talk_serial_ = 0;
    bool talk_page_ = false; ///< a talk is on its own page over the room
};

} // namespace starspeed::games::room
