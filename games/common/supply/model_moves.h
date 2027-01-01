#pragma once
/// What of a 3D model can be moved: its clips and its named parts, read without its meshes and
/// pictures. For looks alone: no rule of a game reads it.

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace starspeed::formats {
struct model_motion;
}

namespace starspeed::games::supply {

/// A moment of a clip that has a name: a foot set down, a door come to its stop.
struct clip_mark {
    std::int64_t at = 0; ///< in the clip, in millionths of a second
    std::string name;
    std::string sound{}; ///< the cue played as it is reached (empty: none)
    friend bool operator==(const clip_mark&, const clip_mark&) = default;
};

/// How a timed motion goes from its start to its end: evenly (`linear`), starting slowly (`in`),
/// ending slowly (`out`), or both (`in_out`).
enum class move_ease { linear, in, out, in_out };
inline constexpr std::array<std::string_view, 4> move_ease_names{"linear", "in", "out", "in_out"};

/// What of a flight starts a movement of a model. Those up to `script` are also states, which last:
/// as the start of a movement each is the moment it comes about.
enum class flight_cue {
    thrust,    ///< its drive burns
    near_port, ///< the ship is near enough to a docking port to be guided in (of both)
    docked,    ///< the ship is held by a port (of both)
    damaged,   ///< its hull has taken more than so much damage
    recalling, ///< a craft it launched is on its way back to it
    fight,     ///< a fight is on
    script,    ///< a script says so
    fire,      ///< it fires a shot
    launch,    ///< it launches a craft, a missile, a probe or the pod
    recalled,  ///< a craft it launched is back in its bay
    hit,       ///< a blow strikes it, whether or not it does harm
    undocked,  ///< the ship leaves a port (of both)
    arrive     ///< the ship has come out of the drive
};
inline constexpr std::array<std::string_view, 13> flight_cue_names{
    "thrust", "near_port", "docked",   "damaged", "recalling", "fight", "script",
    "fire",   "launch",    "recalled", "hit",     "undocked",  "arrive"};
constexpr bool lasts(flight_cue cue) {
    return cue <= flight_cue::script;
}

/// A movement a model makes in flight, as its set gives it: a clip played, or one of its parts
/// turned and slid, or kept turning. Times are in ticks of the game's clock, 70 to the second.
struct flight_move {
    std::string id; ///< what a script calls it by (empty: none does)
    std::string clip;
    bool loop = false;
    int speed = 100;                     ///< per cent; below 0 it goes backwards (never 0)
    std::int64_t blend = 0;              ///< how long it takes to come in, and to go again
    std::string part;                    ///< (empty: it plays `clip`)
    std::array<std::int64_t, 3> turn{};  ///< heading, pitch, roll; whole degrees
    std::array<std::int64_t, 3> slide{}; ///< right, ahead, up; 256 to a unit
    std::array<std::int64_t, 3> spin{};  ///< whole degrees a second (not 0: it does this alone)
    std::int64_t ticks = 0;              ///< how long the turn and the slide take
    move_ease ease = move_ease::linear;

    enum class when {
        always, ///< from the model's first moment on
        on,     ///< each time `cue` comes
        during  ///< for as long as `cue` lasts
    };
    when how = when::always;
    flight_cue cue = flight_cue::script;
    /// (`on`) How long it stays once it is begun, before it goes back (none: it goes back as soon
    /// as it is at its end).
    std::optional<std::int64_t> hold;
    int above = 50; ///< (`damaged`) per cent
    bool spins() const { return spin != std::array<std::int64_t, 3>{}; }
    friend bool operator==(const flight_move&, const flight_move&) = default;
};

struct model_moves {
    struct clip {
        std::string name;
        std::int64_t microseconds = 0;  ///< how long it is
        std::vector<clip_mark> marks{}; ///< by their moments
        std::string file{};             ///< the file it was taken from (empty: the model's own)
    };
    std::vector<clip> clips;
    std::vector<std::string> parts; ///< the names of its parts, each once
    /// What they do (null: nothing of the model can be moved).
    std::shared_ptr<const formats::model_motion> motion;
    double scale = 1; ///< the game's units to one of the file's
    /// Why nothing of it can be moved, in a sentence, where the file's own account of it is
    /// damaged (empty: it is not).
    std::string fault;
    /// Why the clips of a file it shares, or a mark of a clip, could not be used, a sentence each:
    /// it is without them.
    std::vector<std::string> left_out{};
    /// What its shared clips move that the model has no part for, by their file.
    std::vector<std::pair<std::string, std::vector<std::string>>> lacking{};
    /// What its set has it do in flight, of what it can.
    std::vector<flight_move> flight{};

    /// The clip of the name (the first of them), or null.
    const clip* clip_of(std::string_view name) const {
        for (const auto& one : clips)
            if (one.name == name)
                return &one;
        return nullptr;
    }
    bool has_part(std::string_view name) const {
        for (const auto& one : parts)
            if (one == name)
                return true;
        return false;
    }
};

/// Why `moves`, of the model `model`, has nothing called `name`, in words: no clip (`clip`) or no
/// part, and what it has.
std::string not_of_model(const model_moves& moves, const std::string& model,
                         const std::string& name, bool clip);

} // namespace starspeed::games::supply
