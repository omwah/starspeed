#pragma once
/// What a fight of the wide world shows where a blow strikes: a flash and sparks at the place
/// (for each weapon and what the blow did), and marks on the cockpit's window when the ship's own
/// hull is struck. A game gives them in `rules/fight_effects.json`; a game that gives none shows
/// nothing, as it always did. The colours are entries of the picture's palette, so a pack needs no
/// new art; a look may also name a `picture` (a strip of the file's `sheet`), drawn frame by frame
/// at the place over the flash. Every number is a whole number.
#include <array>
#include <string>
#include <vector>

namespace starspeed::games::combat {

/// One effect: a flash at the place of a strike and the sparks it throws off.
struct hit_look {
    /// Palette entries, from the brightest (the flash's core, and the sparks as they leave) to the
    /// dimmest (the flash's edge and the sparks as they die).
    std::vector<int> colours;
    int size = 0;   ///< the flash's radius at its start, in the fight's units
    int life = 0;   ///< frames the effect lasts; 0: this effect is none
    int sparks = 0; ///< pieces thrown off
    int reach = 0;  ///< how far a spark flies in its life, in the fight's units
    /// A strip of the file's `sheet` (as the sheet's cuts file names it) that is drawn at the place
    /// over the flash and sparks, one frame after another through the look's life, the frame's
    /// centre on the blow. With a `size` it is drawn as wide as the flash is across (so it grows
    /// small with distance); with none, as the picture has it. Empty: nothing more is drawn.
    std::string picture;
    bool shown() const { return life > 0 && !colours.empty(); }
};

/// What a blow on the ship's hull does to the cockpit's window: a flash, and marks that stay.
struct viewport_look {
    /// The box of the ship's model whose blows count in full (the cabin's); -1: none does.
    int cabin_box = -1;
    /// The share (per mille) of a blow's damage that counts when it struck another box.
    int other_per_mille = 0;
    int flash_colour = 0;    ///< the window's flash
    int flash_frames = 0;    ///< how long the flash lasts for the heaviest blow (0: no flash)
    int scorch_colour = 0;   ///< the soot
    int crack_colour = 0;    ///< the cracks
    int damage_per_mark = 0; ///< damage that makes one more mark (0: the window shows nothing)
    int most_marks = 0;      ///< the marks the window holds at most (0: it only flashes)
    int life_frames = 0;     ///< how long a mark stays in full
    int fade_frames = 0;     ///< how long it then takes to go
    /// Non-empty: each mark also lays a scorch and a crack of the sheet's `marks` over the window
    /// (over the drawn ones); the name is the cuts file's `marks`.
    std::string picture;
    bool holds_marks() const { return most_marks > 0 && life_frames > 0; }
    bool shown() const { return damage_per_mark > 0 && (holds_marks() || flash_frames > 0); }
};

struct fight_effects {
    static constexpr int weapons = 5; ///< bolt, missile, ram, beam, ray
    static constexpr int results = 3; ///< hull, shield, turned
    using table = std::array<std::array<hit_look, results>, weapons>;
    table dealt; ///< blows the player's side does (its lance, missiles, craft; on the enemy)
    table taken; ///< blows done to the player's ship and its craft
    viewport_look viewport;
    /// The picture (`pictures/<sheet>.png`, with `<sheet>.cuts.json` beside it) the looks' and the
    /// viewport's `picture` are cut from; empty: the pack has none.
    std::string sheet;
    bool given = false; ///< the pack gave the file

    const hit_look& look(int weapon, int result, bool ours) const {
        return (ours ? taken
                     : dealt)[static_cast<std::size_t>(weapon)][static_cast<std::size_t>(result)];
    }
    friend bool operator==(const fight_effects&, const fight_effects&) = default;
};

} // namespace starspeed::games::combat
