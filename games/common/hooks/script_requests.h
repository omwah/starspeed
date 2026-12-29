#pragma once
/// What scripts ask the game for from their handlers: a screen opened, a talk begun, the flow told
/// of an event of the game's own, a 3D scene played, a room entered, a sound or a tune. Nothing is
/// done as it is asked: each is queued, in the order asked, and done later.
///
/// - What opens a screen (a screen, a talk, a flow's event, a 3D scene, a room, a page of the mod's
///   own, the question before the main menu) is done at the next
///   safe point: when the screen on top of the session's stack takes requests
///   (`ui::screen::takes_requests`: the star chart, a cockpit that holds no fight: an empty one,
///   one whose ships keep the peace, or one whose fight has ended), over it, one after another for
///   as long as the screen then on top takes them. While a fight is on (from the first shot, or
///   from the attack being decided: a fleet's warning starting its countdown, a meeting's fleet
///   that will engage; until its end; a practice fight throughout) nothing is opened, whatever is
///   on top. One that cannot be made is said on the error stream and the next is tried. What waits
///   belongs to the game it was asked in: a game started or loaded drops what was asked before it,
///   and the screens starting afresh (back to the title, a game over) drop what was asked in
///   earlier ticks, but not on the way to a loaded game's screen.
/// - A sound or a tune is presentation only: it is played at the end of the tick it was asked in,
///   fight or not, and nothing the game keeps depends on it (with the sound off it is not played).
/// - A 3D scene a moment's handler placed (`place`: before, after or instead of what the moment
///   leads to; hooks/events.h `scene_placing`) goes ahead of what else waits, and is opened over
///   whatever screen is on top then (not only a safe point), never while a fight is on, one at a
///   time: one placed while another is up waits for that one to go. `before` (and `instead`)
///   holds back the screen the moment leads to, where it has only just come and has been told of
///   nothing, until the scene has ended; otherwise, as `after`, the scene is that screen's first
///   page. Only on the tick it was asked in: one that waited (for a fight's end, or for another
///   scene) holds nothing back and replaces nothing, and is opened over whatever is on top.
///
/// - A save (`ss.autosave`) is no screen and has a place of its own beside the queue: one waits at
///   the most. It is made at the end of the first tick at which the screen on top can be saved as
///   it stands, with no fight on, ahead of what waits to be opened.
///
/// The queue is also where the end of a tick is told (`end_tick`), so that what the scripts queued
/// among themselves (`ss.emit`) is delivered by then, and where it is asked whether a fight is on.
#include "core/words.h"
#include "games/common/hooks/events.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::ui {
class screen;
}

namespace starspeed::games::hooks {

class campaign_view;

struct script_request {
    enum class kind {
        screen, ///< a screen of the game's catalogue, by name, with `numbers`, `texts` and `system`
        talk,   ///< a talk with `species`, at the system the ship is at
        flow,   ///< the game's flow told of the event `name` (a `named` flow event); it may name a
                ///< screen to open
        sound,  ///< the cue `name`
        music,  ///< the cue `name`; `"stop"` ends the tune playing
        scene3d, ///< the 3D scene `name`, given `texts["arguments"]` (JSON; none: nothing), and
                 ///< not again in a game that has seen it where `numbers["once"]` is not 0
        room,    ///< the room `name`, given `texts["arguments"]` (JSON; none: nothing)
        page,    ///< a page of the mod's own, `name`, made by `page`
        move,    ///< the ship put at `system`, as if it had arrived there
        menu,    ///< the game left for its main menu, asked first where `numbers["ask"]` is not 0
        save,    ///< the game's automatic save, of the screen `over`
    };
    kind what = kind::screen;
    std::string name;
    int species = 0;
    std::map<std::string, int, std::less<>> numbers;
    std::map<std::string, std::string, std::less<>> texts;
    int system = -1; ///< a system by its place in the cluster's file (-1: none given)
    std::string mod; ///< who asked
    std::uint64_t tick = 0; ///< the queue's count of ticks when it was asked
    /// For a 3D scene a moment's handler placed: "before", "after" or "instead" (empty: none).
    std::string place{};
    /// For one placed `instead`: what puts it in place of the moment's own part, done once it has
    /// been made on the tick it was asked in (later, the moment's part has been shown).
    std::function<void()> replaced{};
    /// For one that is only wanted where it was asked (a room's `here`): whether the ship is still
    /// there. It is dropped, and not kept waiting, once this says no or a fight is on.
    std::function<bool()> still{};
    /// For a page of the mod's own: what makes it (null: the mod is off, or gone).
    std::function<std::unique_ptr<ui::screen>(campaign_view&)> page{};
    /// For a save: the screen on display, and whether it was no place or time to save (set by who
    /// is asked: the save then goes on waiting).
    ui::screen* over = nullptr;
    std::shared_ptr<bool> not_here{};
};

inline const char* request_kind_name(script_request::kind what);

class script_requests {
public:
    /// A technical ceiling: a script that asks each frame of a long fight, or in a loop, does not
    /// run the program out of memory.
    static constexpr std::size_t most_waiting = 1000;

    /// Queues a request (one placed at a moment goes after those placed before it, ahead of the
    /// rest).
    /// With `most_waiting` waiting already it is dropped, which is said once.
    void ask(script_request request) {
        if ((opens_screen(request.what) ? openings_ : presentation_).size() >= most_waiting) {
            if (!std::exchange(full_told_, true))
                std::fputs(core::tr("script_requests.too_many_wait",
                                    {request.mod, request_kind_name(request.what), request.name,
                                     std::to_string(most_waiting)})
                               .c_str(),
                           stderr);
            return;
        }
        request.tick = ticks_;
        if (!request.place.empty() && opens_screen(request.what)) {
            const auto first_unplaced = std::ranges::find_if(
                openings_, [](const script_request& r) { return r.place.empty(); });
            openings_.insert(first_unplaced, std::move(request));
            return;
        }
        auto& queue = opens_screen(request.what) ? openings_ : presentation_;
        queue.push_back(std::move(request));
    }
    /// Whether the first of what waits to be opened is a scene placed at a moment.
    bool placed_waiting() const { return !openings_.empty() && !openings_.front().place.empty(); }

    /// The moment whose handlers are being run (where `play_scene3d` may place a scene), or null:
    /// set by the scripts' loader around each handler of a moment.
    scene_placing* moment() const { return moment_; }
    /// Whether the moment being told has a part of its own a scene may be put in place of.
    bool moment_replaceable() const { return moment_replaceable_; }
    /// Sets the moment being told (null: none); answers the one that was, to be set back.
    std::pair<scene_placing*, bool> set_moment(scene_placing* moment, bool replaceable) {
        return {std::exchange(moment_, moment), std::exchange(moment_replaceable_, replaceable)};
    }
    /// The queue's count of ticks (a request's `tick` is this as it is asked).
    std::uint64_t now() const { return ticks_; }
    /// Whether a 3D scene called `name` waits to be opened, asked to be played once a game.
    bool waits_once(std::string_view name) const {
        return std::ranges::any_of(openings_, [name](const script_request& r) {
            const auto once = r.numbers.find("once");
            return r.what == script_request::kind::scene3d && r.name == name &&
                   once != r.numbers.end() && once->second != 0;
        });
    }
    /// Whether a screen, a talk or a flow's event waits.
    bool openings_waiting() const { return !openings_.empty(); }
    /// The first of those, taken off the queue.
    std::optional<script_request> next_opening() {
        if (openings_.empty())
            return std::nullopt;
        auto next = std::move(openings_.front());
        openings_.pop_front();
        return next;
    }
    /// The sounds and tunes asked for, in order, taken off the queue.
    std::vector<script_request> take_presentation() {
        std::vector<script_request> out(std::make_move_iterator(presentation_.begin()),
                                        std::make_move_iterator(presentation_.end()));
        presentation_.clear();
        return out;
    }
    /// Drops what was only wanted where it was asked and is not wanted any more (`still`).
    void drop_unwanted() {
        std::erase_if(openings_, [this](const script_request& r) {
            return r.still && (fight_on() || !r.still());
        });
    }
    /// Asks for the automatic save. One waits at the most: asked again meanwhile, it is the same
    /// one. What is asked while a save is being made (by a handler of its events) is not taken.
    void ask_save(std::string mod) {
        if (saving_ || save_)
            return;
        save_.emplace();
        save_->what = script_request::kind::save;
        save_->name = "autosave";
        save_->mod = std::move(mod);
        save_->tick = ticks_;
    }
    /// The save that waits (null: none).
    const script_request* save_waiting() const { return save_ ? &*save_ : nullptr; }
    /// Has `make` make the save that waits. It goes on waiting where that answers false.
    void make_save(const std::function<bool(const script_request&)>& make) {
        if (!save_)
            return;
        saving_ = true;
        const bool done = make(*save_);
        saving_ = false;
        if (done)
            save_.reset();
    }
    /// Drops what waits to be opened, and a save (a saved game is being loaded).
    void drop_openings() {
        openings_.clear();
        save_.reset();
    }
    /// Drops what waits to be opened that was asked before this tick (the screens start afresh).
    void drop_earlier_openings() {
        std::erase_if(openings_, [this](const script_request& r) { return r.tick < ticks_; });
        if (save_ && save_->tick < ticks_)
            save_.reset();
    }

    /// Where it is asked whether a fight is on (the session's topmost cockpit holds one): the
    /// handlers of what is told then draw no random number. Null: none is.
    void set_fight_probe(std::function<bool()> probe) { fight_probe_ = std::move(probe); }
    bool fight_on() const { return fight_probe_ && fight_probe_(); }
    /// What waits, for a host that reports it rather than doing it (a walk).
    const std::deque<script_request>& openings() const { return openings_; }

    /// What is done at the end of every tick: the scripts' own events delivered (set by the
    /// scripts' loader).
    void on_end_tick(std::function<void()> settle) { settle_ = std::move(settle); }
    /// Told by the session at the end of every tick, before it opens anything.
    void end_tick() {
        if (settle_)
            settle_();
        ++ticks_;
    }

    static bool opens_screen(script_request::kind what) {
        return what == script_request::kind::screen || what == script_request::kind::talk ||
               what == script_request::kind::flow || what == script_request::kind::scene3d ||
               what == script_request::kind::room || what == script_request::kind::page ||
               what == script_request::kind::menu || what == script_request::kind::move;
    }

private:
    std::deque<script_request> openings_;
    std::deque<script_request> presentation_;
    std::optional<script_request> save_;
    bool saving_ = false;
    bool full_told_ = false;
    std::function<void()> settle_;
    std::function<bool()> fight_probe_;
    std::uint64_t ticks_ = 0;
    scene_placing* moment_ = nullptr;
    bool moment_replaceable_ = false;
};

/// The name of a request's kind, as the error stream and a walk say it.
inline const char* request_kind_name(script_request::kind what) {
    switch (what) {
    case script_request::kind::screen:
        return "screen";
    case script_request::kind::talk:
        return "talk";
    case script_request::kind::flow:
        return "flow";
    case script_request::kind::sound:
        return "sound";
    case script_request::kind::music:
        return "music";
    case script_request::kind::scene3d:
        return "scene3d";
    case script_request::kind::room:
        return "room";
    case script_request::kind::page:
        return "page";
    case script_request::kind::move:
        return "ship move";
    case script_request::kind::menu:
        return "main menu";
    case script_request::kind::save:
        return "save";
    }
    return "request";
}

} // namespace starspeed::games::hooks
