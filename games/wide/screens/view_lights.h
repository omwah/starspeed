#pragma once
// What lights a view of the wide world where a pack asks for lighting (`content/lighting.json`):
// the sun shown and the worlds that hide it, the lamps of the models, of shots, blows and blasts,
// and the beads drawn at lamps. The 3D scenes and the flight both draw by it. It reads the world
// and changes nothing of it.

#include "engine/settings/settings.h"
#include "games/common/present/presentation.h"
#include "games/common/screens/scenery_bodies.h"
#include "games/common/supply/lighting.h"
#include "games/wide/combat/wide_world.h"
#include "games/wide/present/mesh_painter.h"
#include "games/wide/present/mesh_pose.h"
#include "games/wide/screens/fight_view_wide.h"

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace starspeed::games::screens {

/// The level a view is lit at: off where the pack asks for no lighting (`asked`) or the player has
/// it off; `chosen` is the player's choice (null: none was made).
settings::lights_choice lights_level(bool asked, const settings::lights_choice* chosen,
                                     const present::presentation* drawing);

/// The most particles in a picture lit at `level` (not off).
constexpr int most_particles(settings::lights_choice level) {
    return level == settings::lights_choice::high ? 4000 : 1000;
}
/// How many times the particles a pack's kinds give a picture lit at `level` has: High has twice as
/// many as Medium, and the pack turns all of them up or down.
double particle_density(const supply::pack_lighting& lighting, settings::lights_choice level);

/// Gives `view` its lamps and how it is lit by them and by what shines, at `level` (not off).
void light_view(present::view3d& view, const supply::pack_lighting& lighting,
                settings::lights_choice level, std::vector<render::lamp> lamps);

/// Gathers the lamps of a view seen from a place, in the painter's axes (the world's z up is its y,
/// and the world's y its -z).
class lamp_gatherer {
public:
    /// Seen from `eye` (fine units), each lamp at `percent` of its strength.
    lamp_gatherer(const combat::wide::vec& eye, int percent)
        : eye_(eye), share_(percent / 100.0f) {}

    /// A lamp at `at` (fine units, the world's axes) that shines all round; null where it gives no
    /// light. Good until the next is added.
    render::lamp* add(const std::array<std::int64_t, 3>& at, std::array<std::uint8_t, 3> colour,
                      float reach, float strength);
    /// The lamps `lamps` of the model of `b`, each at the per cent `level_of` says (null: all lit).
    void add_model(const combat::wide::body& b, const std::vector<supply::model_light>& lamps,
                   const std::function<int(const std::string& id)>& level_of = {});
    /// The flash of the blast `b`, which fades over its last eight frames.
    void add_blast(const combat::wide::body& b);
    /// The light of the shot `b`, the player's or another's.
    void add_shot(const combat::wide::body& b);
    /// The flash of a blow struck `age` frames ago at `at`: gone in a few frames.
    void add_blow(const std::array<std::int32_t, 3>& at, int age);

    std::vector<render::lamp> take() { return std::move(lamps_); }

private:
    combat::wide::vec eye_;
    float share_;
    std::vector<render::lamp> lamps_;
};

/// A point of `b` (x to its right, y ahead, z up, in its units) in the world, in fine units.
std::array<std::int64_t, 3> point_of(const combat::wide::body& b, double x, double y, double z);

/// The lamps `own` of the model of `b`, a body of scenery, seen from `eye` (fine units), each at
/// `percent` of its strength: a body far off is drawn nearer and smaller, and its lamps with it.
std::vector<render::lamp> lamps_of_scenery(const combat::wide::body& b,
                                           const std::vector<supply::model_light>& own,
                                           const combat::wide::vec& eye, int percent);

/// The bodies of a star system as they were placed, for `view_sun` (null: the view has none).
struct placed_bodies {
    const wide_scenery_bodies* bodies = nullptr;
    const wide_sky_bodies* sky = nullptr;
    const std::vector<int>* scenery_index = nullptr; ///< the body of each of `bodies`, or -1
    const std::vector<int>* sky_index = nullptr;     ///< the place in the sky of each of `sky`
};

/// The sun of a view: one way for everything, from the middle of the system's map to where the map
/// has the sun, and the worlds that hide it.
class view_sun {
public:
    /// Finds the sun of `placed`, or the one `lighting` gives where it shows none, and the worlds
    /// among the things `seen`. Returns whether there is one.
    bool find(const placed_bodies& placed, const supply::pack_lighting& lighting,
              std::span<const seen_wide> seen);
    /// The sun as found, seen from `eye`, its shade as dark as `lighting` says for a 3D scene.
    render::sun_light light(const supply::pack_lighting& lighting, settings::lights_choice level,
                            const combat::wide::vec& eye) const;
    /// How much of it reaches `item`, 0 to 1: less behind a world.
    float reaching(const seen_wide& item) const;

private:
    std::array<double, 3> way_{}; ///< along the world's axes, of length 1
    /// The worlds: their middles from the eye and their radii, in units.
    std::vector<std::array<double, 4>> worlds_;
};

/// The glowing beads drawn at the lamps that have a `halo`, as meshes in the model's space, each
/// made once.
class lamp_beads {
public:
    /// Those of `lamps` that are on, each at the per cent `level_of` says (null: all lit).
    std::vector<const present::mesh_model*>
    of(const std::vector<supply::model_light>& lamps,
       const std::function<int(const std::string& id)>& level_of = {});

    /// The bead of one lamp at `level` per cent, or null where it has none or is off. (`lamp` is to
    /// stay where it is: the bead is kept by its place.)
    const present::mesh_model* bead(const supply::model_light& lamp, int level);

private:
    /// (Its brightness in steps: a lamp fading goes through meshes already on the device.)
    static constexpr int steps = 8;
    std::map<std::pair<const supply::model_light*, int>, std::unique_ptr<present::mesh_model>>
        made_;
};

/// Draws `mesh`, a part of the body just drawn as `drawn`, in the body's place in its own colours,
/// `moved` units of the model from there (right, ahead and up).
void draw_with(present::model_painter& painter, const present::draw_object& drawn,
               const present::mesh_model& mesh, const std::array<float, 3>& moved = {});

/// How the flight is lit: what its views, the cockpit's, those from outside and the pictures rooms
/// show of it, are drawn with. Off (`level`) it lights nothing.
class flight_lights {
public:
    struct source {
        /// The lighting the pack asks for (null: none) and the player's choice of it (null: none
        /// was made).
        std::shared_ptr<const supply::pack_lighting> lighting;
        std::shared_ptr<const settings::lights_choice> chosen;
        const present::presentation* drawing = nullptr;
        /// The model catalogues, as `wide_view_assets::catalogs` has them, and the names of the
        /// models of a set in their order.
        std::vector<const formats::model_catalog*> catalogs;
        std::function<std::vector<std::string>(const std::string& set)> names;
        /// Where the parts of the model of a body are now, for the lamps fixed to them (not given,
        /// or null: where the model's file leaves them).
        std::function<std::unique_ptr<present::carried_parts>(int body)> carried;
    };
    void set_source(source from);
    settings::lights_choice level() const;
    /// The emitters of the model numbered `model` (null: it has none).
    const std::vector<supply::model_emitter>* emitters_of(std::uint16_t model) const;

    /// What a picture is lit with besides the bodies' own lamps.
    struct moment {
        int eye = 0;
        std::int64_t held_back = 0; ///< how far along the world's y the bodies are drawn, in units
        /// The blows shown: where each struck (fine units), and how many frames ago.
        std::vector<std::pair<std::array<std::int32_t, 3>, int>> blows;
        bool blasts = true; ///< whether the view shows blasts (else they light nothing in it)
    };
    /// Lights `view`, of `fight` with the things `seen`: its sun, lamps and shine. Returns whether
    /// it is lit (or its lamps have beads).
    bool light(present::view3d& view, const combat::wide_fight& fight, const placed_bodies& placed,
               std::span<const seen_wide> seen, const moment& now);
    /// How much of the sun reaches `item` in the view just lit (none: it keeps its own light).
    std::optional<float> reaching(const combat::wide_fight& fight, const seen_wide& item) const;
    /// Draws the beads of the lamps of `item`, just drawn as `drawn`.
    void draw_beads(const seen_wide& item, const present::draw_object& drawn,
                    present::model_painter& painter);

private:
    /// What the pack says of a model, by its number.
    struct model_look {
        const std::vector<supply::model_light>* lamps = nullptr;
        const std::vector<supply::model_emitter>* emitters = nullptr;
        bool own_light = false;
    };
    const model_look& look_of(std::uint16_t model) const;
    /// The lamps `own` of the model of the body, those fixed to its parts with them.
    std::vector<supply::model_light> placed_lamps(const std::vector<supply::model_light>& own,
                                                  int body) const;
    /// Adds the lamps of the system's second body, seen from `eye`, to `lamps`.
    void add_scenery(std::vector<render::lamp>& lamps, const placed_bodies& placed,
                     const combat::wide::wide_world& world, const combat::wide::vec& eye) const;

    source from_;
    mutable std::map<std::uint16_t, model_look> looks_;
    std::map<std::string, std::vector<std::string>> names_;
    view_sun sun_;
    bool lit_ = false, sun_shines_ = false; ///< of the view lit last
    lamp_beads beads_;
};

/// Whether `b` is a shot in flight, which is light itself: not a missile or a craft, which are
/// hulls, nor a spark.
bool is_bolt(const combat::wide::body& b);

/// The shade of a flight lit at `flight_shade` per cent (`supply::pack_lighting::flight_shade`):
/// lighter than a 3D scene's, with a weak light from the eye, so that a ship in it keeps its form
/// and is easy to see.
void shade_flight(render::sun_light& sun, int flight_shade);

} // namespace starspeed::games::screens
