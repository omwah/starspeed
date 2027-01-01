#pragma once
/// What of a 3D model can be moved: its clips, its named parts and the shapes of its face, read
/// without its meshes and pictures. For looks alone: no rule of a game reads it.

#include <algorithm>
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

/// A look of a face, by its name: how much of each of the model's shapes it has, in per cent.
struct face_expression {
    std::string name;
    std::vector<std::pair<std::string, int>> shapes;
    friend bool operator==(const face_expression&, const face_expression&) = default;
};

/// What of a model is its mouth: the shapes it takes to speak, or the part that is its jaw, or
/// both.
struct model_mouth {
    std::string open, wide, round; ///< shapes: for "ah", "ee" and "oh" (empty: it has none)
    std::string jaw;               ///< a part (empty: it has none)
    /// How the jaw is turned when the mouth is wide open: heading, pitch and roll in whole degrees,
    /// as `b:turn_part` has them.
    std::array<int, 3> turn{0, -15, 0};
    int level = 100; ///< how far it opens, in per cent
    /// Whether it has anything to speak with.
    bool any() const { return !open.empty() || !wide.empty() || !round.empty() || !jaw.empty(); }
    friend bool operator==(const model_mouth&, const model_mouth&) = default;
};

/// The kinds of names a model has for what of it can be moved.
enum class moved_kind { clip, part, shape, expression };

/// What a model does for one of the names a room's sprites have for it ("stand", "walk", "talk", or
/// one of the game's own): the clip it plays, and how.
struct model_action {
    std::string name;
    std::string clip;
    int speed = 100;            ///< per cent of the clip's own; below 0 backwards (never 0)
    std::optional<bool> loop{}; ///< (none: as the name has it)
    std::optional<int>
        blend{}; ///< ticks it takes to come to it (none: as the one who plays it has it)
    /// The fastest it may go either way.
    static constexpr int most_speed = 100000;
    friend bool operator==(const model_action&, const model_action&) = default;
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

/// What of a 3D model can be moved.
struct model_moves {
    struct clip {
        std::string name;
        std::int64_t microseconds = 0;  ///< how long it is
        std::vector<clip_mark> marks{}; ///< by their moments
        std::string file{};             ///< the file it was taken from (empty: the model's own)
    };
    std::vector<clip> clips;
    std::vector<std::string> parts;  ///< the names of its parts, each once
    std::vector<std::string> shapes; ///< the names of the shapes its meshes can take, each once
    std::vector<face_expression> expressions; ///< those its list gives it, of shapes it has
    model_mouth mouth;                        ///< of shapes and a part it has
    std::vector<model_action> actions{};      ///< those its list gives it, of clips it has
    /// What they do (null: nothing of the model can be moved).
    std::shared_ptr<const formats::model_motion> motion;
    double scale = 1; ///< the game's units to one of the file's
    /// Why nothing of it can be moved, in a sentence, where the file's own account of it is
    /// damaged (empty: it is not).
    std::string fault;
    /// Why the clips of a file it shares, a mark of a clip, or a shape or a part that an expression
    /// or its mouth names, could not be used, a sentence each: it is without them.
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
        return std::ranges::find(parts, name) != parts.end();
    }
    bool has_shape(std::string_view name) const {
        return std::ranges::find(shapes, name) != shapes.end();
    }
    /// Whether it has one of the kind and the name (an expression may be a shape alone).
    bool has(moved_kind kind, std::string_view name) const {
        switch (kind) {
        case moved_kind::clip:
            return clip_of(name) != nullptr;
        case moved_kind::part:
            return has_part(name);
        case moved_kind::shape:
            return has_shape(name);
        case moved_kind::expression:
            return has_shape(name) ||
                   std::ranges::contains(expressions, name, &face_expression::name);
        }
        return false;
    }
    /// The expression of the name: one its list gives it, or else a shape alone, the whole of it
    /// (none: it has neither).
    std::optional<face_expression> expression(std::string_view name) const {
        if (const auto at = std::ranges::find(expressions, name, &face_expression::name);
            at != expressions.end())
            return *at;
        if (!has_shape(name))
            return std::nullopt;
        return face_expression{std::string(name), {{std::string(name), 100}}};
    }
    /// The names of them all: the list's, and then the shapes that are none of those.
    std::vector<std::string> expression_names() const {
        std::vector<std::string> out;
        for (const auto& one : expressions)
            out.push_back(one.name);
        for (const auto& shape : shapes)
            if (std::ranges::find(out, shape) == out.end())
                out.push_back(shape);
        return out;
    }
};

/// Why `moves`, of the model `model`, has no clip, part, shape or expression called `name`, in
/// words that list those it has; or why nothing of it can be moved.
std::string not_of_model(const model_moves& moves, const std::string& model,
                         const std::string& name, moved_kind kind);

} // namespace starspeed::games::supply
