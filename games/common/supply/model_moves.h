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

} // namespace starspeed::games::supply
