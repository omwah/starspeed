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

#include "content/content.h"
#include "games/common/room/room_director.h"
#include "games/common/room/room_script.h"
#include "games/common/ui/screen.h"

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

private:
    ui::screen_action finish(ui::screen_context& ctx);
    void play_sounds(ui::screen_context& ctx);
    void stop_voices(audio::cue_player* sound);
    /// The player's pointer and keys, with no handler blocking.
    void point(ui::screen_context& ctx);
    /// Acts on the object `index`: its `on_click` runs.
    void act(int index);
    bool failed(room_script::state s);

    assets assets_;
    std::string name_;
    bool begun_ = false, over_ = false;
    std::string failure_;
    int pointed_ = -1;
    bool by_keys_ = false;
    std::map<std::int64_t, audio::voice_id> voices_;
    audio::cue_player* sound_ = nullptr;
    std::optional<content::palette> found_palette_;
};

} // namespace starspeed::games::room
