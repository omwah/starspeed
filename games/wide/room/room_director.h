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
#include "games/common/screens/sprite_draw.h"
#include "games/common/sequence/front_json.h"
#include "games/common/ui/talk_boxes.h"
#include "games/wide/room/room_figure.h"
#include "games/wide/room/room_set.h"
#include "render/renderer.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::input {
class input_state;
}

namespace starspeed::games::room {

/// Words over the room, for a while or until taken away.
struct caption {
    std::int64_t id = 0;
    std::string text;
    int x = 0, y = 0;
    int colour = 255; ///< as a layout holds one (ui/colour_places.h)
    std::string font; ///< the font of `fonts/` it is in (empty: the room's words')
    sequence::align align = sequence::align::left;
    std::int64_t until = -1; ///< the tick it goes at (-1: until taken away)
};

/// Words said over the room (`r.say`, `r.say_background`, a talk's node): in a box over the object
/// that says them, or at a place.
struct line {
    std::int64_t id = 0;
    int object = -1; ///< the object that says them (its place among the objects; -1: none)
    std::optional<std::pair<int, int>> at; ///< where the box stands over (none: its object)
    std::string text;
    std::string speaker;     ///< a name over the words (empty: no line for it)
    ui::box_record look;     ///< the box's keys, over the room's speech box
    std::int64_t until = -1; ///< the tick the words go at (-1: until taken away)
    /// The tag the object plays while it talks (empty: none), and the tick it stops.
    std::string tag;
    std::int64_t talk_until = 0;
    /// Whether the speech-skip key ends them: a thread that blocks waits on them.
    bool skippable = false;
    /// Whether a thread waits on them (what ended them is then kept for it).
    bool waited = false;
    /// The tick from which the pages of words that go at `until` are turned by themselves, evenly
    /// over the time between (-1: only the player turns them).
    std::int64_t turned_from = -1;
};

/// Answers put up in the strip at the bottom of the room (`r.choice`, a talk's offers).
struct choice_up {
    std::string name;                 ///< as `room_choice` tells it (empty: a talk's)
    std::vector<std::string> answers; ///< the words of those shown, in order
    std::vector<int> numbers;         ///< each shown answer's number in the script's list (from 1)
    /// The number the timeout and a leave key that does not leave take (-1: none).
    int fallback = -1;
    /// The number of the answer lit as it comes up (-1: the fallback's, or else the first).
    int lit = -1;
    std::int64_t until = -1;   ///< the tick its timeout takes the default (-1: none)
    ui::box_record look;       ///< the strip's keys, over the room's strip
    std::int64_t question = 0; ///< the line said with it (0: none), taken away with it
    int serial = 0;            ///< told apart from the choices before it (from 1)
    int number = 0;    ///< a script's: its number among the script's choices (from 1); 0: a talk's
    bool talk = false; ///< a talk's offers (no `room_choice` is told)
    /// The place among those shown of the answer `number` (-1: not shown).
    int shown_as(int number) const;
};

/// A talk a script asked for (`r.talk`): one of those its room was registered with.
struct talk_asked {
    std::string name;
    int species = 0;
    std::string talk{}; ///< the name the conversation belongs to (empty: it is the species')
    int object = -1;    ///< the object that speaks for it
    std::string called{}; ///< the name the script gives that one (empty: the object's own)
    std::uint64_t serial = 0;
};

/// A trade page a script asked for over the room (`r.trade`): with the species `species`, its
/// trader the object `object` (-1: none).
struct trade_asked {
    int species = 0;
    int object = -1;
    std::uint64_t serial = 0;
};

/// What the chosen pilot wears in a room: the costume of the suit, and the colours of every suit's
/// costume (`room_setup::pilot_costume` and `dyes`).
struct pilot_worn {
    std::string costume;
    std::map<std::string, screens::sprite_dye, std::less<>> dyes;
};

/// The ticks words of `letters` letters are said for (and their sayer talks): 70, and 4 for each
/// letter, at most 1400.
std::int64_t speaking_ticks(int letters);

/// A sound the room asks for: started, stopped, or a tune.
struct sound_order {
    enum class kind { start, stop, music };
    kind what = kind::start;
    std::int64_t handle = 0;
    std::string cue;
    std::int64_t fade_ticks = 0;
};

/// How a walk ended: at the place asked for, short of it (the place was outside the walkable area
/// or out of reach: at the nearest place it could reach), or stopped (another walk, `stop`, a
/// place given).
enum class walk_end { arrived, short_of, stopped };

/// A thing drawn in a room: an object (its place among the objects) or a walk-behind (its place
/// among the walk-behinds), the other -1.
struct drawn {
    int object = -1;
    int behind = -1;
};

/// The tags an actor's costume must have: standing and walking each of the four straight ways.
inline constexpr std::string_view costume_needs[] = {"stand_s", "stand_n", "stand_e", "stand_w",
                                                     "walk_s",  "walk_n",  "walk_e",  "walk_w"};
/// What an actor's costume lacks of those, as words ("has not the tags walk_n, walk_w (...)"), or
/// empty.
std::string costume_fault(const animation::sprite_sheet& sheet);

/// The way to face for going `dx` across and `dy` down: of the four straight ways, or, with
/// `eight`, of the eight (a way between two straight ones where it is within 22.5 degrees of it, in
/// whole numbers); `now` where both are 0.
facing facing_toward(std::int64_t dx, std::int64_t dy, bool eight, facing now);

/// Where a room goes as it is left: back to what it was entered from, or on to another room (an
/// exit, `r.go_to`), which takes its place over the same screen.
struct going_on {
    std::string room;  ///< empty: back
    std::string entry; ///< the other room's entry (empty: none)
    std::string args;  ///< its arguments, as JSON (empty: an empty table)
};

/// A room a script asked to visit (`r.visit`): it opens over this one, which waits under it.
struct visit_asked {
    going_on to;
    std::uint64_t serial = 0;
};

/// What a room keeps in a saved game (rooms.md, saving): its tick, where its random numbers stand,
/// the entry it was entered by and, by id, each object's state, whether it shows, its place, its
/// name and (an actor's) the way it faces. Read back, each is applied to the object of that id as
/// it is made (by the set file, or later by the script).
struct kept_object {
    std::string state; ///< empty: none kept (an actor)
    bool shown = true;
    int x = 0, y = 0;
    std::optional<std::string> name;
    std::optional<facing> faces;
    // ---- of a 3D model
    std::optional<int> turned{};                       ///< in degrees
    std::vector<std::pair<std::string, int>> shapes{}; ///< of its face, in per cent
    std::optional<scene3d::hold_order> held{};
};
struct kept_room {
    std::int64_t tick = 0;
    std::uint32_t random = 1;
    std::string entry;
    std::map<std::string, kept_object, std::less<>> objects;
};

/// What a room is made with.
struct room_setup {
    core::layout_space space{};
    std::int64_t seed = 1; ///< its own random numbers'
    /// The sprite `name` (`sprites/<name>.json` or `.ase`), read, or why not.
    std::function<core::result<std::shared_ptr<const animation::sprite_sheet>>(const std::string&)>
        sprite;
    /// The 3D model `name` ("ships:marine") as a room that asks for it so has it, or why not
    /// (none: the game has no models).
    std::function<core::result<std::shared_ptr<const model_figure>>(const std::string& name,
                                                                    const figure_ask& ask)>
        model;
    /// How the room's 3D models are seen and lit (as its set file says: `take_set`).
    camera_record camera;
    figure_light light;
    /// The costume the chosen pilot wears, which an actor with 'pilot' takes in place of its own
    /// (empty: the game has no pilot, and it wears its own).
    std::string pilot_costume;
    /// Sprites drawn in other colours, by name: each entry of a frame is put through the table, and
    /// a frame in full colour is dyed by its mask (the pilot's suits, each in its chosen colours).
    std::map<std::string, screens::sprite_dye, std::less<>> dyes;
    /// Whether a cue of `cues.json` plays until it is stopped (none: none does).
    std::function<bool(std::string_view)> cue_loops;
    /// The pack's boxes (`layouts/boxes.json`): `speech` and `strip` lie over the room's.
    ui::boxes_layout boxes;
    /// Whether the game has a font of that name, for a box that names one (none: it has none).
    std::function<bool(std::string_view)> has_font;
    /// The colours the pack gives names to (null: not known, and any name is taken unseen).
    std::shared_ptr<const ui::colour_names> colour_names;
    /// The edge tests the ways found in one tick may take all together (the ceiling; a test may
    /// ask for less).
    std::uint64_t walk_work = walk_ceilings::tick_work;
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
        /// The words it talks for (0: none), the tag it plays while it does, and the tick it
        /// stops.
        std::int64_t talk_line = 0;
        std::string talk_tag;
        std::int64_t talk_until = 0;
        // ---- an actor's
        facing faces = facing::s;
        /// The way it is seen to face: `faces`, but while it turns the way it has come round to.
        facing seen = facing::s;
        std::vector<facing> turning;  ///< the quarter turns it makes, by the way each ends (none)
        std::int64_t turned_at = 0;   ///< the tick the first of them ends at
        bool eight = false;           ///< its costume walks the ways between the straight ones
        std::int64_t fx = 0, fy = 0;  ///< its place, in 256ths of a unit
        std::vector<walk_point> path; ///< the walk's points, to go through in turn
        std::size_t leg = 0;          ///< the point it walks to now
        std::int64_t walk = 0;        ///< the walk it is on (0: none)
        bool walk_reaches = false;    ///< whether the walk ends at the place asked for
        bool steered = false;         ///< the walk is one the keys steer (`steer`)
        walk_point walk_goal{0, 0};   ///< the place asked for
        /// The ground about its feet that other actors' walks go round, half its size across and
        /// down at a scale of 100 percent (0: none).
        int ground_x = 0, ground_y = 0;
        int raised = 0; ///< how far above its feet's place it is drawn (`raise`)
        /// The tick it jumped at (-1: it stands on the floor), and the tag it has shown since.
        std::int64_t jumped = -1;
        std::string jump_tag;
        /// What it has beside that where it is a 3D model and not a sprite (its `sheet` then has
        /// no pictures).
        std::optional<live_state> live;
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

    /// The objects in the order they are drawn: by layer, then by their baseline (their place's
    /// `y`, where they have none), then as made.
    std::vector<int> draw_order() const;
    /// The objects and the walk-behinds in the order they are drawn: a walk-behind among those of
    /// layer 0 by its baseline, over an object of the same.
    std::vector<drawn> draw_list() const;
    const std::vector<walk_behind_record>& walk_behinds() const { return walk_behinds_; }
    /// The room's lamps as they burn, in the set file's order.
    const std::vector<lamp>& lamps() const { return lamps_; }
    /// Turns the lamp `id` to `level` per cent of its light (false: the room has no such lamp). A
    /// saved game does not keep it.
    bool turn_lamp(std::string_view id, int level);
    /// The scale an object is drawn at, in percent: an actor's by the room's scale line for where
    /// it stands (100 for one not scaled, and for every other object).
    int scale_of(int index) const;

    // ---- actors and walking ---------------------------------------------------------------------
    bool is_actor(int index) const { return at(index).record.actor.has_value(); }
    /// The player's actor's place among the objects, or -1.
    int player() const;
    /// Where actors walk (null: the room has no walkable areas).
    const walk_map* walks() const { return walks_.get(); }
    /// Sends the actor at `index` walking to (`x`, `y`) by the shortest way in its walkable area
    /// (the walk it was on, if any, stopped): the walk's number, never given again in the room. A
    /// walk with nowhere to go ends at once. With `waited`, how it ends is kept for whoever asks
    /// (`take_walk_end`). Why not (the walk it was on going on): not an actor, no walkable areas,
    /// or past the ceilings of ways found in a tick and of their work.
    core::result<std::int64_t> walk(int index, int x, int y, bool waited);
    /// The keys walk the actor a way: `across` and `down` each -1, 0 or 1. Asked at every tick they
    /// are held, it goes on that way, along a wall it comes to and no farther where there is no way
    /// on; it stops as both are 0 (a walk the keys do not steer then goes on). Nothing, in a room
    /// with no walkable areas, and past the ceiling of the work of the ways found in a tick.
    void steer(int index, int across, int down);
    /// The actor keeps the ground about its feet, `across` and `down` to each side of them (0 and
    /// 0: none, as it is made): the walks of the others go round it. A saved game does not keep it.
    void keep_ground(int index, int across, int down);
    /// Draws the actor `up` units above its place (under it: less than 0), as large, and in the
    /// same order among what is drawn, as it is at its place.
    void raise(int index, int up) { objects_[static_cast<std::size_t>(index)].raised = up; }
    /// The actor jumps: it is drawn in the air for `jump_ticks`, in its costume's tag `jump_<way>`
    /// (without one, as it stands), a fifth of its height at the top. That alone: where it is, its
    /// walk, and what is drawn before it stay as they would be. Nothing, while it is in the air or
    /// hidden. A saved game does not keep it.
    void jump(int index);
    static constexpr int jump_ticks = 36;
    bool in_the_air(int index) const { return at(index).jumped >= 0; }
    /// How far above its place the object is drawn: as `raise` has it, and its jump.
    int up_of(int index) const;
    /// How tall the actor stands where it is, in the room's units (at least 1).
    int height_of(int index) const;
    /// How far a place is from the object's, in 256ths of a unit: on the picture, or, for a model
    /// that walks on the floor as the room's camera sees it, there.
    std::int64_t distance_to(int index, int x, int y) const;
    /// Stops the actor where it is (its walk ends, stopped).
    void stop(int index);
    bool moving(int index) const { return at(index).walk != 0; }
    /// Whether the walk of that number goes on.
    bool walk_up(std::int64_t id) const;
    /// How a walk that was waited on ended, where it has (taken: asked again, none).
    std::optional<walk_end> take_walk_end(std::int64_t id);
    /// Turns the actor at once: to a way, or toward a place (of the four ways, or the eight where
    /// its costume walks them).
    void face(int index, facing way);
    /// Puts the actor in another costume (a sprite's name): it goes on standing, walking or talking
    /// in it where it is, at the tag's start. Why not, its costume as it was: not an actor, no such
    /// sprite, or one that lacks a tag a costume needs. A saved game does not keep it.
    core::result<void> dress(int index, std::string_view costume);
    void face_toward(int index, int x, int y);
    /// The tag of the actor's costume for `action` the way it faces: `action_<way>`, or for a way
    /// between two straight ones, the one across then the one up or down (empty: none).
    std::string costume_tag(int index, std::string_view action) const;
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

    // ---- 3D models ------------------------------------------------------------------------------
    /// Gives the face of the object's model a look its list names, or a shape of it (empty: none),
    /// `level` per cent of it, in `ticks`. Why not, where it is no model or has no such look.
    core::result<void> express(int index, const std::string& look, int level, std::int64_t ticks,
                               scene3d::ease how);
    core::result<void> shape(int index, const std::string& shape, int level, std::int64_t ticks,
                             scene3d::ease how);
    /// A part of another object's model holds the object from now on: it is where the other is, is
    /// drawn with it, and is not pointed at. Why not, where either is no model, the other has no
    /// such part, or is held by this one.
    core::result<void> hold(int index, const scene3d::hold_order& order);
    void let_go_of(int index);
    /// The object that holds it (-1: none).
    int holder_of(int index) const;
    /// Turns the object so many degrees from facing the viewer, to the right (an actor then faces
    /// the way nearest to that). Why not, where it is no model.
    core::result<void> turn(int index, int degrees);
    /// How far into the action it plays the object's model is, in ticks.
    int gone_in(int index) const;
    /// The room's units the eye is from the picture, where the room has a perspective (0: none).
    int focal() const { return focal_; }
    /// The way (`dx`, `dy`) on the picture, in 256ths of a unit, from the object's place, as a way
    /// on the floor there: to the right, and toward the viewer, in lengths of which one to the
    /// right is as long as on the picture. So the camera sees the floor, which lies level. A floor
    /// seen nearly along itself is taken as `floor_most` times as deep as it looks at the most.
    std::pair<std::int64_t, std::int64_t> on_floor(const object& o, std::int64_t dx,
                                                   std::int64_t dy) const;
    static constexpr int floor_most = 16;
    /// Whether the camera sees a level floor at the row `y`, and not so nearly along it that
    /// `floor_most` holds it.
    static bool sees_floor(const camera_record& camera, const core::layout_space& space, int y);

    // ---- time -----------------------------------------------------------------------------------
    std::int64_t tick() const { return tick_; }
    /// One tick: each object's sprite plays on (a state whose tag ends goes to its `next`), the
    /// tick is counted, the captions and words whose time is up go (an object that has talked
    /// long enough plays its state's tag again), and a choice whose timeout is up takes its
    /// default.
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

    // ---- speech --------------------------------------------------------------------------------
    /// Puts words up, in place of what their object says (if it says anything); its talk tag
    /// plays from now until their `talk_until` (where its sprite has the tag). Answers their
    /// number (never given again in the room); why not, past the ceiling.
    core::result<std::int64_t> say(line words);
    /// Takes words away (none of that number: nothing), or all of them.
    void unsay(std::int64_t id);
    void unsay_all();
    /// Whether the words of that number are up.
    bool line_up(std::int64_t id) const;
    /// For words a thread waits on that have gone: whether the speech-skip key ended them (taken:
    /// asked again, none).
    std::optional<bool> take_line_end(std::int64_t id);
    /// The speech-skip key: every line it may end ends. Whether there was one.
    bool skip_lines();
    const std::vector<line>& lines() const { return lines_; }
    /// The place where the object's words stand over: its sprite's point `head` in the frame it
    /// shows, else the middle of the top of its area.
    std::pair<int, int> speaker_place(int index) const;

    // ---- choices --------------------------------------------------------------------------------
    /// Puts answers up in the strip (in place of any up), and with them `question` where given.
    /// Answers its serial; why not, past the ceiling of lines.
    core::result<int> put_choice(choice_up choice, std::optional<line> question);
    const std::optional<choice_up>& choice() const { return choice_; }
    /// The choice up is answered with `number` (of the script's list): it goes, its question with
    /// it, and the answer is kept for whoever waits on it.
    void answer(int number);
    /// The choice up goes unanswered (its question with it).
    void drop_choice();
    /// The answer of the choice `serial`, where it has been answered (taken: asked again, none).
    std::optional<int> take_answer(int serial);
    /// The answers the room's scripts' choices took since the last time (a choice's name, or its
    /// number in the room as words; the answer's number), taken.
    std::vector<std::pair<std::string, int>> take_answers_told();

    // ---- talks ----------------------------------------------------------------------------------
    /// A script asks for a talk: answers its serial (the screen takes it at the tick's end).
    std::uint64_t ask_talk(std::string name, int species, std::string talk, int object,
                           std::string called = {});
    /// The talk asked for and not yet taken, taken.
    std::optional<talk_asked> take_talk();
    /// The talk `serial` has ended (or was never had).
    void talk_ended(std::uint64_t serial) { talks_ended_ = std::max(talks_ended_, serial); }
    bool talk_over(std::uint64_t serial) const { return talks_ended_ >= serial; }
    /// Whether a talk asked for has not ended yet.
    bool talking() const { return talks_asked_ > talks_ended_; }

    // ---- the pilot's looks ----------------------------------------------------------------------
    /// A script asks for the page that changes the pilot's looks over the room (`r.pilot_looks`):
    /// answers its serial.
    std::uint64_t ask_looks();
    /// Whether that page has been asked for and not yet taken; taken.
    std::optional<std::uint64_t> take_looks();
    /// The page `serial` has closed; `changed`: the player kept a choice.
    void looks_ended(std::uint64_t serial, bool changed);
    bool looks_over(std::uint64_t serial) const { return looks_ended_ >= serial; }
    bool looks_changed(std::uint64_t serial) const {
        return serial == looks_ended_ && looks_changed_;
    }
    /// The pilot wears `worn` from now on: every actor with 'pilot' that wears the costume of the
    /// pilot until now is dressed anew, facing as it did.
    core::result<void> wear(pilot_worn worn);

    // ---- trade ----------------------------------------------------------------------------------
    /// A script asks for the trade page over the room: answers its serial (the screen takes it at
    /// the tick's end).
    std::uint64_t ask_trade(int species, int object);
    /// The trade asked for and not yet taken, taken.
    std::optional<trade_asked> take_trade();
    /// The trade page `serial` has closed, `deals` deals made on it (or it never opened: none).
    void trade_ended(std::uint64_t serial, int deals);
    bool trade_over(std::uint64_t serial) const { return trades_ended_ >= serial; }
    /// The deals made on the trade page `serial` (0 where it is not over).
    int deals_of(std::uint64_t serial) const { return serial == trades_ended_ ? last_deals_ : 0; }

    // ---- visits ---------------------------------------------------------------------------------
    /// A script asks for another room over this one: answers its serial (the screen takes it at
    /// the tick's end).
    std::uint64_t ask_visit(going_on to);
    /// The visit asked for and not yet taken, taken.
    std::optional<visit_asked> take_visit() { return std::exchange(visit_, std::nullopt); }
    /// The room visited as `serial` has been left.
    void visit_ended(std::uint64_t serial) { visits_ended_ = std::max(visits_ended_, serial); }
    bool visit_over(std::uint64_t serial) const { return visits_ended_ >= serial; }

    // ---- sounds ---------------------------------------------------------------------------------
    /// Starts a sound (its number, never given again in the room), stops one, or plays a tune. Why
    /// not, past the ceilings (sounds that loop at once; orders in one tick).
    core::result<std::int64_t> sound(std::string cue);
    core::result<void> stop_sound(std::int64_t handle, std::int64_t fade_ticks);
    core::result<void> music(std::string cue);
    std::vector<sound_order> take_sounds();

    // ---- entries, leaving and going on ----------------------------------------------------------
    /// The room is entered by the entry `id` of `set`: its player's actor (where it has one) is
    /// put there, facing that way. Why not, where the set has no such entry.
    core::result<void> enter_by(const room_set& set, std::string_view id);
    /// The entry the room was entered by (empty: none).
    const std::string& entry() const { return entry_; }
    /// The script asks to leave the room (it is left at the end of the tick).
    void leave() { leaving_ = true; }
    /// The room is left, at the end of the tick, for another (its name, its entry and its
    /// arguments as JSON): it takes its place.
    void go_to(going_on next) {
        going_ = std::move(next);
        leaving_ = true;
    }
    bool leaving() const { return leaving_; }
    /// Where the room goes as it is left (none: back).
    const std::optional<going_on>& going() const { return going_; }

    /// The player is held in the room (`r.hold`): the leave key does not leave it. With a
    /// `skip_hint` there is something to skip: the leave key and the act key skip it, and the hint
    /// is at the foot of the picture; with none, the leave key opens the Pause menu. (Not kept in
    /// a saved game: the room's function holds again as it is loaded.)
    void hold(std::string skip_hint) {
        held_ = true, skipped_ = false;
        skip_hint_ = std::move(skip_hint);
    }
    void let_go() { held_ = false, skipped_ = false, skip_hint_.clear(); }
    bool held() const { return held_; }
    const std::string& held_skip_hint() const { return skip_hint_; }
    /// Whether what is played may be skipped now, that it is, and whether it has been.
    bool may_skip() const { return held_ && !skip_hint_.empty() && !skipped_; }
    void skip_held() { skipped_ = true; }
    bool skipped() const { return skipped_; }

    // ---- the player's keys ----------------------------------------------------------------------
    /// The player's input while a tick is run, as the room's own keys read it (null: nobody's, and
    /// no key is down). The screen gives it as its tick begins and takes it back as that ends.
    void hear(const input::input_state* keys) { keys_ = keys; }
    /// Whether a key of `action` is held, or went down within this tick (`r.down`). None is while a
    /// choice or a talk is up, whose the keys then are; and none of a script's own action
    /// (`mod.<id>.`) while Alt is held, as its press is not heard then.
    bool down(const std::string& action) const;
    /// The arrows are the script's (`r.arrows("script")`): the room does nothing with them. (Not
    /// kept in a saved game: the room's function says it again as it is loaded.)
    void give_arrows(bool to_script) { arrows_of_script_ = to_script; }
    bool arrows_of_script() const { return arrows_of_script_; }
    /// The script points at the object at `index`, as the keys do (-1: at nothing); taken by the
    /// screen.
    void point_at(int index) { point_at_ = index; }
    std::optional<int> take_point() { return std::exchange(point_at_, std::nullopt); }

    // ---- saving ---------------------------------------------------------------------------------
    /// What the room keeps in a saved game, as it stands now.
    kept_room kept() const;
    /// What a saved game kept of the room: its tick and random numbers now, and each object's as
    /// it is made (those made already, at once).
    void restore(kept_room saved);
    /// Whether the room stands as a saved game kept it (`r.loaded`).
    bool restored() const { return restored_; }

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
    /// An actor shows the tag of what it does (talks, walks or stands) the way it faces, where it
    /// shows another.
    void pose(int index);
    /// The quarter turns from one straight way to another that the actor's costume has the tags
    /// of (`turn_<from>_<to>`), by the way each ends; none: it turns at once.
    std::vector<facing> turns_between(int index, facing from, facing to) const;
    /// Plays the first of the actor's turns.
    void begin_turn(int index);
    /// The turn under way has ended: the next, or what the actor does, the way it now faces.
    void end_turn(int index);
    /// Turns the actor with no turning seen (as the room is entered).
    void face_at_once(int index, facing way);
    /// The actor's walk ends, as `how` says.
    /// (`goes_on`: another walk follows at once, and the actor does not stand between the two.)
    void end_walk(int index, walk_end how, bool goes_on = false);
    /// The ground the other actors shown keep (with `standing`, those that stand still alone), each
    /// an eight-cornered ring; one the actor at `index` is inside is made smaller until it is not.
    std::vector<std::vector<walk_point>> grounds_about(int index, bool standing) const;
    /// Finds the actor's way again where another's ground has come into it: whether it may step
    /// on (no: it waits this tick).
    bool way_clear(int index);
    /// The ways found in this tick, and their work, counted from none as a tick begins.
    void count_ways();
    /// The actors walk on, a tick's worth.
    void walk_on();
    /// Reads the sprite or the model `name`, and puts `o` in it.
    core::result<void> take_looks(object& o, const std::string& name);
    /// The model of `o` turns the way it goes, or looks: `dx` across and `dy` down the picture.
    void turn_along(object& o, std::int64_t dx, std::int64_t dy, bool at_once = false);
    /// The actor faces along its walk, which goes on `dx` across and `dy` down.
    void face_along(object& o, std::int64_t dx, std::int64_t dy);
    /// The sounds of the frame that has come up of a model's action.
    void hear_marks(int index);
    int focal_ = 0;
    std::shared_ptr<const walk_map> walks_;
    std::vector<walk_behind_record> walk_behinds_;
    std::vector<lamp> lamps_;
    std::optional<scale_line> scale_;
    std::int64_t next_walk_ = 1;
    std::map<std::int64_t, walk_end> walk_ends_; ///< waited walks ended
    std::set<std::int64_t> waited_walks_;        ///< waited walks going on
    std::int64_t paths_tick_ = -1;               ///< the tick `paths_found_` counts in
    int paths_found_ = 0;
    std::uint64_t paths_work_ = 0; ///< edge tests the ways found in that tick took
    /// Notes a name the object at `index`'s frame fired (past the ceiling: dropped, and a fault).
    void fire(int index, const std::string& name);
    /// Why not, where a tag played now would pass the ceiling of names in a tick.
    core::result<void> room_for_events() const;
    /// Why not, where another sound order would pass the ceiling of orders in a tick.
    core::result<void> room_for_order() const;
    /// Ends the object's talking where it plays its talk tag still: its state's tag again.
    void stop_talking(int index);
    /// Takes the words at `at` away, keeping what ended them for a thread that waits on them.
    void end_line(std::size_t at, bool skipped);
    core::msc_lcg rng_;
    std::vector<line> lines_;
    std::int64_t next_line_ = 1;
    std::map<std::int64_t, bool> line_ends_; ///< waited words gone: whether skipped
    std::optional<choice_up> choice_;
    int choices_made_ = 0, script_choices_ = 0;
    std::size_t said_bytes_ = 0;                  ///< of the words said up at once
    std::optional<std::pair<int, int>> answered_; ///< the serial, the answer
    std::vector<std::pair<std::string, int>> answers_told_;
    std::optional<talk_asked> talk_;
    std::uint64_t talks_asked_ = 0, talks_ended_ = 0;
    std::optional<std::uint64_t> looks_;
    std::uint64_t looks_asked_ = 0, looks_ended_ = 0;
    bool looks_changed_ = false;
    std::optional<trade_asked> trade_;
    std::uint64_t trades_asked_ = 0, trades_ended_ = 0;
    int last_deals_ = 0;
    std::optional<visit_asked> visit_;
    std::uint64_t visits_asked_ = 0, visits_ended_ = 0;
    std::vector<caption> captions_;
    std::int64_t next_caption_ = 1;
    std::vector<sound_order> sound_orders_;
    std::vector<std::int64_t> playing_; ///< sounds that loop, started and not stopped
    std::int64_t next_sound_ = 1;
    bool leaving_ = false;
    bool held_ = false, skipped_ = false;
    std::string skip_hint_;
    const input::input_state* keys_ = nullptr;
    bool arrows_of_script_ = false;
    std::optional<int> point_at_;
    std::optional<going_on> going_;
    std::string entry_;
    bool restored_ = false;
    /// What a saved game kept of objects not yet made, by id: applied as each is made.
    std::map<std::string, kept_object, std::less<>> restoring_;
    void apply(int index, const kept_object& saved);
    int made_ = 0;
};

/// A room's kept state as JSON (an object's name that is not UTF-8 written empty, which reading it
/// back refuses), and read back from JSON (a saved game's, which may be damaged or
/// hostile: everything is checked, and the technical ceilings held; why not, naming the place).
nlohmann::json kept_json(const kept_room& kept);
core::result<kept_room> kept_from_json(const nlohmann::json& in);

} // namespace starspeed::games::room
