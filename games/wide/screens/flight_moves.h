#pragma once
// How the models of a flight in the wide world move: the clips and parts their sets have them move
// all the time, while something lasts or as something happens (`moves` of a mesh, see
// docs/modding/experimental/ship-content.md), and what the scripts have them do. It reads the fight
// at each of its frames and changes nothing of it, and nothing of a fight reads it: hit boxes,
// docking and the rules know the models as their files leave them. The named moments of the clips
// are found from whole numbers alone, so they come at the same frame in every playing of a fight.

#include "core/sim_clock.h"
#include "games/common/present/model_pose.h"
#include "games/common/screens/model_order.h"
#include "games/common/supply/model_moves.h"
#include "games/wide/combat/wide_world.h"
#include "games/wide/scene3d/scene3d_track.h"
#include "games/wide/screens/render_clock.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::screens {

class flight_moves {
public:
    /// The time all of it is kept in: so many to a second, a tick of the game's clock and a frame
    /// of the fight both whole.
    static constexpr int a_tick = 3;
    static constexpr int a_second = static_cast<int>(core::sim_clock::default_rate_hz) * a_tick;
    static constexpr int a_frame = a_tick * render_clock::fight_ticks / render_clock::fight_frames;
    static_assert(a_frame * render_clock::fight_frames == a_tick * render_clock::fight_ticks);

    using moves = std::shared_ptr<const supply::model_moves>;
    /// What the model of the body of the number has to move (null: nothing its set says anything
    /// of, or nothing at all).
    using moves_of = std::function<moves(int body)>;

    /// The fight at one of its frames.
    struct moment {
        const combat::wide::wide_world& world;
        std::int64_t frame = 0;
        int ship_damage = 0; ///< the hull damage of the player's ship, in per cent
        bool fight = false;  ///< a fight is on
    };
    /// A named moment of a clip that a model came to.
    struct reached {
        int body = 0;
        std::string clip;
        std::string id; ///< of the movement that plays it (empty: a script does, or it has none)
        supply::clip_mark mark;
    };

    /// Forgets all of them: the next frame is the first.
    void clear();
    /// `cue` has come to the body, which the world does not show: heard at the next frame.
    void tell(int body, supply::flight_cue cue) { told_.emplace_back(body, cue); }
    /// Goes on to a frame, one after the other, and says which named moments were come to in it. At
    /// the first frame a model stands as if what lasts had lasted for long.
    std::vector<reached> step(const moment& now, const moves_of& of);
    /// Has the model of a body do what `order` says, from the frame last gone to. `own` is what it
    /// has to move, and `model` what a message calls it.
    model_answer take(const model_order& order, const combat::wide::wide_world& world, int body,
                      const moves& own, const std::string& model);
    /// How the model of `b`, the body of the number, stands at `frames`, which may lie between two
    /// (none: as its file leaves it).
    std::optional<present::model_pose> pose(int body, const combat::wide::body& b,
                                            double frames) const;
    /// What it has to move (null: nothing that was ever asked of it).
    moves of_body(int body, const combat::wide::body& b) const;
    /// Whether no model moves.
    bool empty() const { return bodies_.empty(); }

private:
    /// Clips laid one over the other, the last over the rest. One that has come in whole sends
    /// those under it away.
    struct playing {
        scene3d::clip_track clip;
        std::int64_t leaves = -1; ///< since when it goes (-1: it does not)
        std::int64_t leaving = 0; ///< and for how long
        double share(double now) const;
    };
    struct clip_stack {
        std::vector<playing> clips;
        void begin(scene3d::clip_track clip);
        void end(std::int64_t blend, std::int64_t now);
        /// Lets go of what has left; whether anything changed.
        bool tidy(std::int64_t now);
    };
    /// One movement of the set's, as far as it has got.
    struct running {
        bool active = false;
        std::int64_t until = 0; ///< (begun by something that happened) when it goes back
        clip_stack clips;       ///< a clip that loops, or plays once and is over
        /// A clip that goes to its end and stays, and comes back the way it went.
        scene3d::clip_track there_and_back;
        /// A part's way: where it was at `begun`, of `flight_move::ticks`, and which way it goes.
        std::int64_t begun = 0, from = 0;
        int way = 0;
        scene3d::turn_track spin;
    };
    struct state {
        std::vector<running> runs; ///< in the order of `supply::model_moves::flight`
        clip_stack script;
        std::vector<scene3d::part_track> parts; ///< the script's
    };
    /// What was last seen of a body.
    struct seen {
        bool thrust = false, near_port = false, docked = false, recalling = false, fight = false;
        int damage = 0;
        std::uint32_t shots = 0, launches = 0, blows = 0;
    };
    struct entry {
        std::uint32_t made = 0;
        std::uint16_t model = 0;
        moves own;
        seen last;
        std::vector<bool> ordered; ///< of each of `runs`: a script has it go on
        /// How it stands from the frame `changed` on, and how it stood before.
        state now, before;
        std::int64_t changed = -1;
    };

    static bool same(const entry& e, const combat::wide::body& b) {
        return e.made == b.made && e.model == b.model;
    }
    entry* entry_of(int body, const combat::wide::body& b, const moves& own, const seen& at,
                    bool settled);
    static bool lasting(const supply::flight_move& move, const seen& at);
    void settle_lasting(entry& e, const seen& at) const;
    /// The state to change at `frame_`, with the one before it kept.
    state& changing(entry& e) const;
    void set_going(const supply::flight_move& move, running& run, bool going, std::int64_t now,
                   const supply::model_moves& own) const;
    void settle(const supply::flight_move& move, running& run, bool going, std::int64_t now,
                const supply::model_moves& own) const;
    void trigger(const supply::flight_move& move, running& run, std::int64_t now,
                 const supply::model_moves& own) const;
    void follow(entry& e, const seen& at, const std::vector<supply::flight_cue>& told);
    void marks(int body, entry& e, std::vector<reached>& out);

    std::map<int, entry> bodies_;
    std::vector<std::pair<int, supply::flight_cue>> told_;
    std::int64_t frame_ = 0;
    bool begun_ = false; ///< it has been told of a frame
};

} // namespace starspeed::games::screens
