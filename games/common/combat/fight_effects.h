#pragma once
/// What a fight of the wide world shows where a blow strikes: a flash and sparks at the place
/// (for each weapon and what the blow did), and marks on the cockpit's window when the ship's own
/// hull is struck. A game gives them in `rules/fight_effects.json`; a game that gives none shows
/// nothing, as it always did. The colours are entries of the picture's palette, so a pack needs no
/// new art; a look may also name a `picture` (a strip of the file's `sheet`), drawn frame by frame
/// at the place over the flash. The file may also say what a destroyed body shows in place of the
/// models of a blast (`destroyed`, a burst for each size of body). Every number is a whole number.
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
    /// Whether the flash's discs are drawn under the `picture`. False: the picture is the whole of
    /// the flash, so that it can fade out at its edge; the discs are drawn all the same where the
    /// picture is not at hand.
    bool disc = true;
    /// The kinds of particles (`content/particles.json`) a burst of each of which flies from the
    /// place, away from the hull. Where particles are drawn they take the place of `sparks`.
    std::vector<std::string> particles;
    bool shown() const { return life > 0 && !colours.empty(); }
    friend bool operator==(const hit_look&, const hit_look&) = default;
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
    friend bool operator==(const viewport_look&, const viewport_look&) = default;
};

/// What a destroyed body shows where it was, in place of the models of a blast: a short flash, a
/// thin shell of gas running out, pieces of the hull and glowing pieces flying off in straight
/// lines at the speed they left with, sparks, and small flashes among them. It goes on with the
/// velocity the blast has (the body's own, where the fight's numbers keep it). Lengths and speeds
/// are thousandths of the body's radius, so a larger body gives a larger burst; a time is frames.
/// A part with a count, or frames, of 0 is not drawn.
struct burst_look {
    /// The largest radius of a body (units) the look is for; 0: any. A body takes the first look
    /// of the list that holds it.
    int radius_to = 0;
    int life = 0; ///< frames from the body's end to the last of the burst
    /// Frames before the flash in which only small flashes show where the hull was, and how many.
    int before = 0, pops_before = 0;

    /// The flash: discs of the colours, the first in the middle, thinner toward the rim; its
    /// radius at the start, the frames it shrinks away in, and the least radius it has in pixels
    /// (so that a burst far off is still seen).
    std::vector<int> flash_colours;
    int flash_size = 0, flash_frames = 0, flash_least = 0;

    /// The shell of gas: a ring of `shell_dots` short strokes that begins at `shell_start` and
    /// grows by `shell_speed` a frame, in the colours one after another, thinning to nothing over
    /// `shell_frames`.
    std::vector<int> shell_colours;
    int shell_start = 0, shell_speed = 0, shell_frames = 0, shell_dots = 0;

    /// The pieces of hull: each a strip of the sheet that turns round (one of `pieces`), about
    /// `piece_size` across, flying at about `piece_speed` a frame; one too small to draw is a dot
    /// of `piece_colour`.
    std::vector<std::string> pieces;
    int piece_count = 0, piece_speed = 0, piece_size = 0, piece_colour = 0;

    /// The glowing pieces: a strip whose frames run from the hottest to the coolest over
    /// `ember_frames` (it keeps its last after), or a dot of the colours in turn when it is small.
    std::string embers;
    std::vector<int> ember_colours;
    int ember_count = 0, ember_speed = 0, ember_size = 0, ember_frames = 0;

    /// The sparks: thin streaks along their flight, in the colours in turn, each gone within
    /// `spark_frames`.
    std::vector<int> spark_colours;
    int spark_count = 0, spark_speed = 0, spark_frames = 0;

    /// Small flashes (in the flash's colours) at pieces of the hull on their way, within
    /// `pop_frames` after the flash.
    int pop_count = 0, pop_size = 0, pop_frames = 0;

    /// The kinds of particles (`content/particles.json`) a burst of each of which flies from the
    /// middle at the flash. Where particles are drawn they take the place of the shell, the sparks
    /// and the pieces too small for their pictures.
    std::vector<std::string> particles;

    bool shown() const { return life > 0; }
    friend bool operator==(const burst_look&, const burst_look&) = default;
};

struct fight_effects {
    static constexpr int weapons = 5; ///< bolt, missile, ram, beam, ray
    static constexpr int results = 3; ///< hull, shield, turned
    using table = std::array<std::array<hit_look, results>, weapons>;
    table dealt; ///< blows the player's side does (its lance, missiles, craft; on the enemy)
    table taken; ///< blows done to the player's ship and its craft
    viewport_look viewport;
    /// What a destroyed body shows, by its size (empty: the models of a blast, as it always was).
    std::vector<burst_look> destroyed;
    /// The picture (`pictures/<sheet>.png`, with `<sheet>.cuts.json` beside it) the looks' and the
    /// viewport's `picture` are cut from; empty: the pack has none.
    std::string sheet;
    bool given = false; ///< the pack gave the file

    const hit_look& look(int weapon, int result, bool ours) const {
        return (ours ? taken
                     : dealt)[static_cast<std::size_t>(weapon)][static_cast<std::size_t>(result)];
    }
    /// The burst for a destroyed body of `radius` (null: none is given for it).
    const burst_look* burst_for(int radius) const {
        for (const auto& look : destroyed)
            if (look.radius_to == 0 || radius <= look.radius_to)
                return look.shown() ? &look : nullptr;
        return nullptr;
    }
    friend bool operator==(const fight_effects&, const fight_effects&) = default;
};

/// Puts what `entry_of` gives for each colour of `effects` in its place.
template <typename Entry> void replace_colours(fight_effects& effects, const Entry& entry_of) {
    const auto each = [&](std::vector<int>& colours) {
        for (int& colour : colours)
            colour = entry_of(colour);
    };
    for (auto* const side : {&effects.dealt, &effects.taken})
        for (auto& by_result : *side)
            for (auto& look : by_result)
                each(look.colours);
    for (auto& look : effects.destroyed) {
        for (auto* const colours :
             {&look.flash_colours, &look.shell_colours, &look.ember_colours, &look.spark_colours})
            each(*colours);
        look.piece_colour = entry_of(look.piece_colour);
    }
    for (int* const colour : {&effects.viewport.flash_colour, &effects.viewport.scorch_colour,
                              &effects.viewport.crack_colour})
        *colour = entry_of(*colour);
}

} // namespace starspeed::games::combat
