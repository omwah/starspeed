#include "studio/window/layout_scene.h"

#include "games/common/campaign/campaign.h"
#include "games/common/combat/placed_ship.h"
#include "games/common/hooks/fight_rules.h"
#include "games/common/hooks/game_data.h"
#include "games/common/host/game_host.h"
#include "games/common/screens/cinematic_layout.h"
#include "games/common/supply/content_source.h"
#include "games/common/ui/screen.h"
#include "games/wide/combat/wide_fight.h"
#include "games/wide/combat/wide_species.h"
#include "games/wide/scene3d/scene3d_script.h"
#include "studio/window/stage.h"
#include "studio/window/strings.h"

#include <chrono>
#include <map>
#include <optional>
#include <span>
#include <utility>

namespace starspeed::studio {

namespace {

namespace s3d = games::scene3d;

/// What the game is asked for and what it says, shared with the scene being played.
struct shared {
    layout_shot shot;
    std::string system;
    games::supply::body_places moved;
    /// `<species>/<kind>` to the set and number of its model.
    std::map<std::string, std::pair<std::string, std::string>> models;
    std::vector<layout_body> bodies;
    std::string trouble;
    games::host::game_host* host = nullptr;
};

/// The model each kind of each species is placed with: its script places one ship of the kind in a
/// world of its own, which is then looked at.
void find_models(shared& on, const s3d::director& d) {
    auto& host = *on.host;
    const auto& known = host.data();
    auto& services = host.services();
    if (!services.has<games::hooks::fight_rules>())
        return;
    const auto rules = ext::service_ref<games::hooks::fight_rules>(services);
    const std::map<std::string, core::byte_vector> no_files;
    for (const auto& traits : known.species_list) {
        const auto made = rules->species(
            traits.number,
            {host.species_maker_catalog().stats(), no_files,
             [&known](games::hooks::species_number n) { return known.traits(n); }});
        const auto* const wide = made ? made->wide() : nullptr;
        if (!wide || !wide->places())
            continue;
        for (const auto& kind : wide->kinds()) {
            s3d::world scratch(d.setup().env, d.setup().ticks_per_second);
            auto& w = scratch.fight().world_ref();
            const games::combat::placed_ship one{kind.name, {0, 5000, 0}, 0, 0};
            wide->place_wide(w, std::span(&one, 1));
            for (int i = 0; i < w.count; ++i) {
                const auto object = scratch.fight().at(i);
                if (object.category != 5 || object.owner != traits.number)
                    continue;
                const auto& files = traits.presentation.fleet_files;
                const bool fleet = (object.model >> 8) != 0 && !files.empty();
                on.models[traits.name + "/" + kind.name] = {
                    fleet ? "fleet." + files.front() : std::string("ships"),
                    std::to_string(object.model & 0x7F)};
                break;
            }
        }
    }
}

class arranging final : public s3d::scene_script {
public:
    explicit arranging(std::shared_ptr<shared> on) : on_(std::move(on)) {
        options_.skip = s3d::scene_options::skip_by::none;
    }
    const std::string& name() const override { return name_; }
    const s3d::scene_options& options() const override { return options_; }
    state resume(s3d::director& d) override {
        if (!begun_) {
            begun_ = true;
            begin(d);
        }
        sync(d);
        d.wait_ticks(1);
        return state::waiting;
    }
    void skipped(s3d::director&) override {}
    void ended(s3d::director&) override {}
    void drop() override {}

private:
    int add(s3d::director& d, const std::string& id, const std::string& set,
            const std::string& entry, const std::string& owner, bool shown) {
        s3d::body_record b;
        b.id = id;
        b.set = set;
        b.entry = entry;
        b.owner = owner;
        b.shown = shown;
        const auto made = d.bodies().add(b, d.setup().models, d.tick());
        if (!made) {
            on_->trouble = made.error().message;
            return -1;
        }
        return *made;
    }

    void begin(s3d::director& d) {
        find_models(*on_, d);
        if (!on_->system.empty()) {
            s3d::system_record at;
            at.at = s3d::system_record::at_kind::name;
            at.name = on_->system;
            at.frozen = true;
            at.moved = on_->moved;
            if (const auto ok = d.set_system(at); ok)
                for (const char* id : {"sys.world", "sys.second", "sys.sun"}) {
                    layout_body body{id, {}, 0};
                    if (const int slot = d.bodies().slot_of(id); slot >= 0) {
                        const auto p = d.bodies().at(slot);
                        body.at = {static_cast<double>(p.x) / 256,
                                   static_cast<double>(p.y) / 256,
                                   static_cast<double>(p.z) / 256};
                        body.radius = d.bodies().radius(slot);
                    } else if (const int away = d.bodies().sky_of(id); away >= 0) {
                        const auto p = d.bodies().sky_at(away);
                        body.at = {static_cast<double>(p[0]), static_cast<double>(p[1]),
                                   static_cast<double>(p[2])};
                    } else {
                        continue;
                    }
                    on_->bodies.push_back(body);
                }
        }
        // (The player's ship is model 1 of the ship's own set, as in a fight.)
        add(d, "player", "ships", "1", "player", true);
        eye_ = add(d, "studio.eye", "ships", "1", "none", false);
        aim_ = add(d, "studio.aim", "ships", "1", "none", false);
        s3d::cockpit_record seat;
        seat.id = "studio.seat";
        seat.of = "player";
        seat.layout = s3d::cockpit_record::layout_kind::ship;
        seat.new_ship = true;
        auto made = d.add_cockpit(seat);
        if (!made) {
            // (A pack without a cockpit of its own shows the plain view in its fights.)
            seat.layout = s3d::cockpit_record::layout_kind::none;
            seat.hud = s3d::cockpit_record::hud_kind::plain;
            made = d.add_cockpit(seat);
        }
        if (made)
            seat_ = *made;
        else
            on_->trouble = made.error().message;
    }

    /// The camera of `fov` degrees across: each width of view has one, made as it is asked for.
    int camera_of(s3d::director& d, int fov) {
        if (const auto found = cameras_.find(fov); found != cameras_.end())
            return found->second;
        s3d::camera_record camera;
        camera.id = "studio." + std::to_string(fov);
        camera.of = "studio.eye";
        camera.look = "studio.aim";
        camera.view.fov = fov;
        camera.view.avoid_hulls = false;
        camera.view.shake = 0;
        camera.view.at = {0, 0, 0};
        const auto made = d.add_camera(camera);
        if (!made)
            on_->trouble = made.error().message;
        return cameras_[fov] = made ? *made : -1;
    }

    /// `heading` and `pitch` as an encounter has them: 65536 is a full turn.
    static void put(s3d::director& d, int slot, const std::array<int, 3>& at, int heading,
                    int pitch) {
        if (slot < 0)
            return;
        const auto fine = [](int turn) { return static_cast<s3d::angle>(turn) << 16; };
        d.bodies().place(slot, s3d::fine_place({at[0], at[1], at[2]}),
                         std::array<s3d::angle, 3>{fine(heading), fine(pitch), 0}, d.tick());
    }

    void sync(s3d::director& d) {
        const auto& shot = on_->shot;
        put(d, eye_, shot.eye, 0, 0);
        put(d, aim_, shot.aim, 0, 0);
        if (const int seen = shot.cockpit ? -1 : camera_of(d, shot.fov);
            shot.cockpit ? seat_ >= 0 && viewed_ != seat_view : seen >= 0 && viewed_ != seen) {
            viewed_ = shot.cockpit ? seat_view : seen;
            if (shot.cockpit)
                d.view_cockpit(seat_);
            else
                d.view(seen);
        }
        const std::size_t others = shot.ships.empty() ? 0 : shot.ships.size() - 1;
        for (std::size_t i = others; i < placed_.size(); ++i)
            if (const int slot = d.bodies().slot_of("ship." + std::to_string(i + 1)); slot >= 0)
                d.bodies().remove(slot);
        placed_.resize(others);
        for (std::size_t i = 0; i < shot.ships.size(); ++i) {
            const auto& ship = shot.ships[i];
            const std::string id = i == 0 ? "player" : "ship." + std::to_string(i);
            int slot = d.bodies().slot_of(id);
            if (i > 0) {
                const auto found = on_->models.find(ship.species + "/" + ship.kind);
                const std::string now = found == on_->models.end()
                                            ? std::string()
                                            : found->second.first + ":" + found->second.second;
                if (slot >= 0 && placed_[i - 1] != now) {
                    d.bodies().remove(slot);
                    slot = -1;
                }
                if (slot < 0 && !now.empty())
                    slot = add(d, id, found->second.first, found->second.second, ship.species,
                               true);
                placed_[i - 1] = now;
            }
            if (slot >= 0) {
                d.bodies().show(slot, ship.shown);
                put(d, slot, ship.place, ship.heading, ship.pitch);
            }
        }
    }

    std::shared_ptr<shared> on_;
    std::string name_ = "studio_layout";
    s3d::scene_options options_;
    bool begun_ = false;
    static constexpr int seat_view = -2;
    int eye_ = -1, aim_ = -1, seat_ = -1, viewed_ = -1;
    std::map<int, int> cameras_;      ///< by their width of view
    std::vector<std::string> placed_; ///< the model each ship's body was made with
};

} // namespace

struct layout_scene::state {
    std::unique_ptr<stage> on;
    std::shared_ptr<shared> with = std::make_shared<shared>();
    struct view {
        std::optional<layout_shot> last;
        content::image picture;
        bool there = false;
        int drawn = 0;
    };
    std::array<view, layout_scene::most_views> views;
    std::optional<layout_cockpit> cockpit;
    bool cockpit_asked = false;
    double squash = 1, took = 0;
};

layout_scene::layout_scene(std::unique_ptr<state> held) : state_(std::move(held)) {}
layout_scene::~layout_scene() = default;

core::result<std::unique_ptr<layout_scene>>
layout_scene::open(const project& pack, const std::string& system,
                   const games::supply::body_places& moved,
                   std::shared_ptr<render::gpu_surface> gpu) {
    auto on = stage::open(pack, std::move(gpu));
    if (!on)
        return std::unexpected(on.error());
    auto held = std::make_unique<state>();
    held->on = std::move(*on);
    held->with->system = system;
    held->with->moved = moved;
    held->with->host = &held->on->host();
    const auto layout = pack.read("layouts/cockpit.json");
    held->squash =
        layout && *layout && (**layout).find("\"square\"") != std::string::npos ? 1.0 : 0.75;
    auto with = held->with;
    const auto shown = held->on->show(
        [with](games::common::campaign& game)
            -> core::result<std::unique_ptr<games::ui::screen>> {
            std::string why;
            auto screen = game.make_scene3d(std::make_shared<arranging>(with), why);
            if (!screen)
                return core::fail(core::errc::invalid, tr("error.cannot_show_layout", {why}));
            return screen;
        });
    if (!shown)
        return std::unexpected(shown.error());
    return std::unique_ptr<layout_scene>(new layout_scene(std::move(held)));
}

const content::image* layout_scene::picture(const layout_shot& shot, int view) {
    state& s = *state_;
    auto& mine = s.views[static_cast<std::size_t>(view)];
    if (mine.last && *mine.last == shot)
        return mine.there ? &mine.picture : nullptr;
    mine.last = shot;
    mine.there = false;
    s.with->shot = shot;
    const auto began = std::chrono::steady_clock::now();
    if (const auto ran = s.on->seek(s.on->at() + 1); !ran) {
        s.with->trouble = ran.error().message;
        return nullptr;
    }
    const auto* const drawn = s.on->picture();
    s.took =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
    if (!drawn)
        return nullptr;
    ++mine.drawn;
    mine.picture = *drawn;
    mine.there = true;
    return &mine.picture;
}

int layout_scene::drawn(int view) const {
    return state_->views[static_cast<std::size_t>(view)].drawn;
}
double layout_scene::took() const {
    return state_->took;
}

const std::optional<layout_cockpit>& layout_scene::cockpit() {
    state& s = *state_;
    if (std::exchange(s.cockpit_asked, true))
        return s.cockpit;
    // (From a ship in the middle that faces ahead: where the eye is then is how far it is from the
    // ship's middle.)
    layout_shot alone;
    alone.ships.emplace_back();
    alone.cockpit = true;
    if (picture(alone, most_views - 1)) {
        const auto eye = s.on->eye();
        const auto through = s.on->seen_through();
        if (eye && through)
            s.cockpit = layout_cockpit{eye->origin, *through};
    }
    return s.cockpit;
}

layout_behind layout_scene::behind(int size) const {
    if (const auto& views = state_->with->host->campaign()->content_of_game().cinematic_layout())
        if (const auto* const chase = views->find("chase"))
            return {{static_cast<double>(chase->at.x), static_cast<double>(chase->at.y),
                     static_cast<double>(chase->at.z)},
                    {static_cast<double>(chase->look_at.x), static_cast<double>(chase->look_at.y),
                     static_cast<double>(chase->look_at.z)},
                    chase->fov};
    const double r = size;
    return {{0, -6.4 * r, 1.44 * r}, {0, 2.4 * r, 0}, 45};
}

const std::string& layout_scene::trouble() const {
    return state_->with->trouble;
}
const std::vector<layout_body>& layout_scene::bodies() const {
    return state_->with->bodies;
}
double layout_scene::squash() const {
    return state_->squash;
}
std::string layout_scene::model(const std::string& species, const std::string& kind) const {
    const auto found = state_->with->models.find(species + "/" + kind);
    return found == state_->with->models.end() ? std::string()
                                               : found->second.first + ":" + found->second.second;
}

} // namespace starspeed::studio
