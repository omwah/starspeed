#pragma once
// A room as it is played: its objects (each a sprite at a place, played in a named state, with an
// area a pointer finds it by), its captions, the sounds it asks for and its own random numbers, a
// tick at a time in whole numbers only, so that a room plays the same on every machine and in every
// replay. The screen (room_screen.h) draws it and takes the player's pointer and keys; the script
// (room_script.h) says what happens. What the files say is told in
// docs/modding/experimental/rooms.md.

#include "core/error.h"
#include "core/layout.h"
#include "core/rng.h"
#include "games/common/animation/sprite.h"
#include "games/common/room/room_set.h"
#include "games/common/screens/sprite_draw.h"
#include "games/common/sequence/front_json.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::games::room {

/// Words over the room, for a while or until taken away.
struct caption {
    std::int64_t id = 0;
    std::string text;
    int x = 0, y = 0;
    int colour = 255;
    sequence::align align = sequence::align::left;
    std::int64_t until = -1; ///< the tick it goes at (-1: until taken away)
};

/// A sound the room asks for: started, stopped, or a tune.
struct sound_order {
    enum class kind { start, stop, music };
    kind what = kind::start;
    std::int64_t handle = 0;
    std::string cue;
    std::int64_t fade_ticks = 0;
};

/// What a room is made with.
struct room_setup {
    core::layout_space space{};
    std::int64_t seed = 1; ///< its own random numbers'
    /// The sprite `name` (`sprites/<name>.json` or `.ase`), read, or why not.
    std::function<core::result<std::shared_ptr<const animation::sprite_sheet>>(const std::string&)>
        sprite;
    /// Whether a cue of `cues.json` plays until it is stopped (none: none does).
    std::function<bool(std::string_view)> cue_loops;
};

class director {
public:
    explicit director(room_setup setup);

    /// Makes the set file's objects, in its order.
    core::result<void> take_set(const room_set& set);
    /// Makes an object (its sprite read, its states' tags found in it): its place among the
    /// objects, or why not.
    core::result<int> add(const object_record& record);

    // ---- the objects ----------------------------------------------------------------------------
    struct object {
        object_record record;
        std::shared_ptr<const animation::sprite_sheet> sheet;
        std::optional<screens::sprite_figure> figure;
        std::string state;
        int order = 0;          ///< the order it was made in
        std::uint64_t ends = 0; ///< how many times its tag has ended (or been played over)
    };
    int count() const { return static_cast<int>(objects_.size()); }
    const object& at(int index) const { return objects_[static_cast<std::size_t>(index)]; }
    /// The object of id `id`'s place, or -1.
    int find(std::string_view id) const;
    /// Puts the object in a state: its tag from the start. Why not, where it has no such state.
    core::result<void> set_state(int index, std::string_view state);
    /// Plays a tag of the object's sprite from its start (its state stays as it is). Why not,
    /// where it has no sprite or the sprite no such tag.
    core::result<void> play(int index, std::string_view tag);
    void show(int index, bool shown);
    void place(int index, int x, int y);
    void rename(int index, std::optional<std::string> name);

    /// The objects in the order they are drawn: by layer, then by `y` (their sprite's origin), then
    /// as made.
    std::vector<int> draw_order() const;
    /// Whether the object is pointed at: shown, with a name, and an area or a sprite.
    bool pointable(int index) const;
    /// The topmost object pointed at that (`x`, `y`) of the room is in (the last drawn first), or
    /// -1.
    int hit(int x, int y) const;
    /// Whether (`x`, `y`) is in the object's area.
    bool hits(int index, int x, int y) const;
    /// The rectangle about the object's area (none: it has none to show).
    std::optional<render::rect> bounds(int index) const;
    /// The objects pointed at, in the order the keys go through them: by the middle of their
    /// bounds from left to right, then from top to bottom, then as made.
    std::vector<int> key_order() const;

    // ---- time -----------------------------------------------------------------------------------
    std::int64_t tick() const { return tick_; }
    /// One tick: each object's sprite plays on (a state whose tag ends goes to its `next`), the
    /// captions whose time is up go, and the tick is counted.
    void step();
    /// The names the objects' frames fired since they were last taken: the object's place and
    /// the name. Past `ceilings::events` in one tick the rest are dropped, and `fault` says so.
    std::vector<std::pair<int, std::string>> take_events();
    /// What went wrong in the room's own stepping that ends it (empty: nothing).
    const std::string& fault() const { return fault_; }
    /// The room's own random number below `below` (1 to 32767).
    int random(int below);

    // ---- captions -------------------------------------------------------------------------------
    /// Puts words up; answers their number (never given again in the room). Why not, past the
    /// ceiling.
    core::result<std::int64_t> add_caption(caption words);
    void clear_caption(std::int64_t id);
    void clear_captions();
    const std::vector<caption>& captions() const { return captions_; }

    // ---- sounds ---------------------------------------------------------------------------------
    /// Starts a sound (its number, never given again in the room), stops one, or plays a tune. Why
    /// not, past the ceilings (sounds that loop at once; orders in one tick).
    core::result<std::int64_t> sound(std::string cue);
    core::result<void> stop_sound(std::int64_t handle, std::int64_t fade_ticks);
    core::result<void> music(std::string cue);
    std::vector<sound_order> take_sounds();

    // ---- leaving --------------------------------------------------------------------------------
    /// The script asks to leave the room (it is left at the end of the tick).
    void leave() { leaving_ = true; }
    bool leaving() const { return leaving_; }

    const room_setup& setup() const { return setup_; }

private:
    room_setup setup_;
    std::vector<object> objects_;
    std::int64_t tick_ = 0;
    std::vector<std::pair<int, std::string>> events_;
    std::int64_t events_tick_ = 0; ///< the tick `events_counted_` counts in
    int events_counted_ = 0;       ///< names fired in that tick
    std::string fault_;
    /// Plays the tag `tag` (which its sprite has) of the object at `index` from its start, telling
    /// the names its first frame fires.
    void show(int index, std::string_view tag);
    /// Notes a name the object at `index`'s frame fired (past the ceiling: dropped, and a fault).
    void fire(int index, const std::string& name);
    /// Why not, where a tag played now would pass the ceiling of names in a tick.
    core::result<void> room_for_events() const;
    /// Why not, where another sound order would pass the ceiling of orders in a tick.
    core::result<void> room_for_order() const;
    core::msc_lcg rng_;
    std::vector<caption> captions_;
    std::int64_t next_caption_ = 1;
    std::vector<sound_order> sound_orders_;
    std::vector<std::int64_t> playing_; ///< sounds that loop, started and not stopped
    std::int64_t next_sound_ = 1;
    bool leaving_ = false;
    int made_ = 0;
};

} // namespace starspeed::games::room
