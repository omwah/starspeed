#include "studio/window/map_scene.h"

#include "formats/modern/png.h"
#include "games/common/campaign/campaign.h"
#include "games/common/host/game_host.h"
#include "games/common/screens/chart_screen.h"
#include "games/common/trade/trade.h"
#include "games/common/world/components.h"
#include "studio/core/held_game.h"
#include "studio/core/resources.h"
#include "studio/window/resource_picture.h"
#include "studio/window/stage.h"
#include "studio/window/strings.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

namespace starspeed::studio {

namespace {

namespace star = games::screens::star_map;

/// How wide and tall the picture of a sun is, in pixels.
constexpr int sun_size = 128;

/// A camera's numbers, to tell whether it is another.
using camera_seen = std::array<double, 6>;
camera_seen told(const star::camera& eye) {
    return {eye.target.x, eye.target.y, eye.target.z, eye.turn, eye.tilt, eye.distance};
}

} // namespace

struct map_scene::state {
    std::unique_ptr<stage> on;
    games::screens::starmap_screen* chart = nullptr;
    std::map<std::string, entt::entity> systems;
    std::optional<star::motion> eye;
    std::optional<camera_seen> shown; ///< what the last picture was drawn from
    bool stale = true;
    int drawn = 0;
};

map_scene::map_scene(std::unique_ptr<state> held) : state_(std::move(held)) {}
map_scene::~map_scene() = default;

core::result<std::unique_ptr<map_scene>> map_scene::open(const project& pack, int cluster,
                                                         std::shared_ptr<render::gpu_surface> gpu) {
    auto held = std::make_unique<state>();
    auto made = stage::open(pack, std::move(gpu));
    if (!made)
        return std::unexpected(made.error());
    held->on = std::move(*made);
    // (How it is looked at is taken as it opens: the game turns it a little in each tick.)
    const auto first = std::make_shared<std::optional<star::motion>>();
    if (auto ok = held->on->show([cluster, first](games::common::campaign& engine)
                                     -> core::result<std::unique_ptr<games::ui::screen>> {
            static_cast<void>(engine.start_new_game(cluster));
            auto chart = engine.make_chart();
            if (!chart)
                return core::fail(core::errc::invalid, tr("systems.map.no_map"));
            if (const auto* const map = dynamic_cast<games::screens::starmap_screen*>(chart.get());
                map && map->space_motion())
                *first = *map->space_motion();
            return chart;
        });
        !ok)
        return std::unexpected(ok.error());
    if (auto ok = held->on->seek(0); !ok)
        return std::unexpected(ok.error());
    held->chart = dynamic_cast<games::screens::starmap_screen*>(held->on->screen());
    if (!held->chart || !held->chart->is_space() || !*first)
        return core::fail(core::errc::invalid, tr("systems.map.no_map"));
    auto& world = held->on->host().campaign()->world();
    for (const auto [entity, info] : world.view<const games::star_system_info>().each())
        held->systems[games::trade::system_key(info.key())] = entity;
    held->eye = std::move(*first);
    held->eye->set_turning(false);
    return std::unique_ptr<map_scene>(new map_scene(std::move(held)));
}

star::motion& map_scene::eye() {
    return *state_->eye;
}

void map_scene::put(const std::string& key, const std::array<int, 3>& to) {
    const auto found = state_->systems.find(key);
    if (found == state_->systems.end())
        return;
    auto& info = state_->on->host().campaign()->world().get<games::star_system_info>(found->second);
    const std::array<std::int16_t, 3> at{static_cast<std::int16_t>(to[0]),
                                         static_cast<std::int16_t>(to[1]),
                                         static_cast<std::int16_t>(to[2])};
    if (info.x == at[0] && info.y == at[1] && info.z == at[2])
        return;
    info.x = at[0], info.y = at[1], info.z = at[2];
    state_->stale = true;
}

void map_scene::choose(const std::string& key) {
    const auto found = state_->systems.find(key);
    if (found == state_->systems.end() || state_->chart->selected() == found->second)
        return;
    state_->chart->select(found->second);
    state_->stale = true;
}

const content::image* map_scene::picture() {
    auto& s = *state_;
    const auto from = told(s.eye->eye());
    if (s.stale || s.shown != from) {
        s.chart->look_from(s.eye->eye());
        s.stale = false;
        s.shown = from;
        ++s.drawn;
    }
    return s.on->picture();
}

int map_scene::drawn() const {
    return state_->drawn;
}

std::array<int, 2> map_scene::page() const {
    const auto space = state_->chart->layout();
    return {space.width, space.height};
}

render::rect map_scene::window() const {
    const auto& v = state_->chart->places().view;
    return {v.x, v.y, v.width, v.height};
}

star::view map_scene::seen() const {
    return state_->eye->seen_now();
}

star::vec3 map_scene::place_of(const std::array<double, 3>& at) const {
    return star::place_of(at[0], at[1], at[2] * height_drawn());
}

double map_scene::height_drawn() const {
    const auto look = state_->on->host().campaign()->content_of_game().star_map();
    return look ? look->turn.height_drawn / 100 : 1;
}

core::result<void> draw_star_map(const project& pack, const star_map_shot& shot,
                                 const std::filesystem::path& out) {
    const auto game = read_game(pack);
    if (!game)
        return std::unexpected(game.error());
    auto made =
        map_scene::open(pack, game->clusters.empty() ? 1 : game->clusters.begin()->first, nullptr);
    if (!made)
        return std::unexpected(made.error());
    auto eye = (*made)->eye().eye();
    eye.turn = shot.yaw.value_or(eye.turn);
    eye.tilt = shot.tilt.value_or(eye.tilt);
    (*made)->eye().look_from(eye);
    const auto* const picture = (*made)->picture();
    if (!picture)
        return core::fail(core::errc::invalid, tr("assets.error.nothing_drawn"));
    return write_picture(shot.size > 0 ? smaller(*picture, shot.size) : *picture, out);
}

core::result<std::string> draw_sun(const project& pack, const std::string& what) {
    resource model;
    model.kind = "model";
    model.name = model.title = what;
    resource_viewer viewer(pack, nullptr);
    resource_look look;
    look.size = 2048;
    const auto drawn = viewer.picture(model, look);
    if (!drawn)
        return std::unexpected(drawn.error());
    // (The ball is in the middle of the picture, over a black sky. How far it goes is where the
    // picture has light: a sun's own glow is dark at its edge.)
    const auto light = [&](int x, int y) {
        const auto* const p =
            &drawn->pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(drawn->width) +
                            static_cast<std::size_t>(x)) *
                           4];
        return std::max({p[0], p[1], p[2]});
    };
    const double cx = (drawn->width - 1) / 2.0, cy = (drawn->height - 1) / 2.0;
    const int most = std::min(drawn->width, drawn->height) / 2;
    int radius = 0;
    for (int far = most - 1; far > 2 && radius == 0; --far) {
        int lit = 0;
        for (int k = 0; k < 64; ++k) {
            const double a = k * 6.283185307179586 / 64;
            lit += light(static_cast<int>(std::lround(cx + std::cos(a) * far)),
                         static_cast<int>(std::lround(cy + std::sin(a) * far))) > 40;
        }
        if (lit > 48)
            radius = far;
    }
    if (radius < 4)
        return core::fail(core::errc::invalid, tr("systems.map.sun_not_seen", {what}));
    content::image made;
    made.width = made.height = sun_size;
    made.format = content::pixel_format::rgba8;
    made.pixels.assign(static_cast<std::size_t>(sun_size) * sun_size * 4, 0);
    constexpr double half = sun_size / 2.0;
    const double step = radius / (half - 1);
    constexpr int parts = 4; // (each pixel is the mean of so many places across and down)
    for (int y = 0; y < sun_size; ++y)
        for (int x = 0; x < sun_size; ++x) {
            std::array<double, 3> sum{};
            int inside = 0;
            for (int i = 0; i < parts * parts; ++i) {
                const double dx = x + (i % parts + .5) / parts - half,
                             dy = y + (i / parts + .5) / parts - half;
                if (std::hypot(dx, dy) > half - 1)
                    continue;
                const int from_x = std::clamp(static_cast<int>(std::lround(cx + dx * step)), 0,
                                              drawn->width - 1),
                          from_y = std::clamp(static_cast<int>(std::lround(cy + dy * step)), 0,
                                              drawn->height - 1);
                const auto* const p = &drawn->pixels[(static_cast<std::size_t>(from_y) *
                                                          static_cast<std::size_t>(drawn->width) +
                                                      static_cast<std::size_t>(from_x)) *
                                                     4];
                for (std::size_t k = 0; k < 3; ++k)
                    sum[k] += p[k];
                ++inside;
            }
            if (inside == 0)
                continue;
            auto* const to = &made.pixels[(static_cast<std::size_t>(y) * sun_size +
                                           static_cast<std::size_t>(x)) *
                                          4];
            for (std::size_t k = 0; k < 3; ++k)
                to[k] = static_cast<std::uint8_t>(std::lround(sum[k] / inside));
            to[3] = static_cast<std::uint8_t>(inside * 255 / (parts * parts));
        }
    const auto png = formats::encode_png(made);
    if (!png)
        return std::unexpected(png.error());
    return std::string(png->begin(), png->end());
}

} // namespace starspeed::studio
