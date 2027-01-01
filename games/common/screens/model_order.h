#pragma once
/// What a script has a model in flight do (`starspeed.flight`), and what came of it.

#include "games/common/supply/model_moves.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>

namespace starspeed::games::screens {

/// Times are in ticks of the game's clock.
struct model_order {
    /// The body whose model it is: by its number in the cockpit's world (the ship's is 0), or a
    /// body of the system by its id.
    std::variant<int, std::string> body;
    enum class what {
        animate, ///< play `clip` over whatever the model does (empty: no clip of a script any more)
        turn,    ///< turn `part` to `to`
        spin,    ///< keep `part` turning at `to` a second
        slide,   ///< slide `part` to `to`
        move     ///< begin the movement called `id` (`on`), or end it
    };
    what does = what::animate;
    std::string clip;
    bool loop = false;
    int speed = 100; ///< per cent
    std::optional<std::int64_t> start;
    std::int64_t blend = 0;
    std::string part;
    /// Whole degrees (heading, pitch, roll), or 256ths of a unit (right, ahead, up).
    std::array<std::int64_t, 3> to{};
    std::int64_t ticks = 0;
    supply::move_ease ease = supply::move_ease::linear;
    std::string id;
    bool on = true;
};

struct model_answer {
    enum class result {
        done,
        not_now, ///< there is no such body now: a script may well ask
        wrong    ///< the model has no such clip, part or movement: the script is to be mended
    };
    result came = result::done;
    std::string why{};
    std::optional<std::int64_t> ticks{}; ///< (a clip that ends) how long it lasts
};

} // namespace starspeed::games::screens
