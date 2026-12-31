// The Systems workspace's star map in three dimensions: the picture is the game's own, drawn off
// the screen, and over it lie the handles that move a system, the distances and the rings. Beside
// it is the form of how the map looks. Each change is one of the `system.` and `starmap.` commands.

#include "studio/window/system_map.h"

#include "games/common/supply/cockpit_content.h"
#include "games/common/trade/trade.h"
#include "studio/core/star_map.h"
#include "studio/window/app.h"
#include "studio/window/fields.h"
#include "studio/window/form_parts.h"
#include "studio/window/resource_picture.h"
#include "studio/window/system_view.h"
#include "studio/window/view_controls.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <numbers>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

namespace star = games::screens::star_map;
using vec3 = system_map::vec3;
using hold = system_map::hold;

constexpr int farthest = 32767;    ///< of a place on the chart
constexpr double nudge_wait = .6;  ///< seconds after the last arrow key until the move is made
constexpr double steep = 75;       ///< degrees from which a height can no longer be judged
constexpr double nearly_level = 8; ///< degrees under which a point of the screen is too far a way
constexpr double low = 4;          ///< degrees of the views from the front and the side
constexpr std::size_t most_rings = 4;

float apart(ImVec2 a, ImVec2 b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

/// How far `p` is from the line between `a` and `b`.
float off_line(ImVec2 p, ImVec2 a, ImVec2 b) {
    const float x = b.x - a.x, y = b.y - a.y, all = x * x + y * y;
    const float t =
        all > 0 ? std::clamp(((p.x - a.x) * x + (p.y - a.y) * y) / all, 0.0f, 1.0f) : 0.0f;
    return apart(p, ImVec2(a.x + x * t, a.y + y * t));
}

/// Words in a box round `middle`.
void sign(ImDrawList* d, ImVec2 middle, const std::string& text, ImU32 back, ImU32 ink) {
    const ImVec2 wide = ImGui::CalcTextSize(text.c_str());
    d->AddRectFilled(ImVec2(middle.x - wide.x / 2 - px(6), middle.y - wide.y / 2 - px(2)),
                     ImVec2(middle.x + wide.x / 2 + px(6), middle.y + wide.y / 2 + px(2)), back,
                     px(6));
    d->AddText(ImVec2(middle.x - wide.x / 2, middle.y - wide.y / 2), ink, text.c_str());
}

/// A journey in words: "114 units, 3 legs, fuel 114, 6 days".
std::string told(const journey_cost& cost) {
    std::string out =
        tr(cost.legs == 1 ? "systems.map.journey_one" : "systems.map.journey",
           {std::to_string(cost.distance), std::to_string(cost.legs), std::to_string(cost.fuel)});
    if (cost.days)
        out += tr(*cost.days == 1 ? "systems.map.day" : "systems.map.days",
                  {std::to_string(*cost.days)});
    return out;
}

/// A colour of three whole numbers, which is kept once the field or its picker is left.
bool colour_field(const std::string& words, json& value) {
    return held_value(words.c_str(), value, [](json& v) {
        float three[3] = {v[0].get<float>() / 255, v[1].get<float>() / 255,
                          v[2].get<float>() / 255};
        if (!ImGui::ColorEdit3("##v", three))
            return false;
        v = json::array({std::lround(three[0] * 255), std::lround(three[1] * 255),
                         std::lround(three[2] * 255)});
        return true;
    });
}

json colour_json(const content::rgb& c) {
    return json::array({c.r, c.g, c.b});
}

std::array<double, 3> decimal(const std::array<int, 3>& at) {
    return {static_cast<double>(at[0]), static_cast<double>(at[1]), static_cast<double>(at[2])};
}

std::string key_of(const content::star_system& system) {
    return games::trade::system_key(system.key());
}

} // namespace

// ---- what it knows -----------------------------------------------------------------------------

bool system_view::showing_map() const {
    return map_->seen;
}

system_map& system_view::map() {
    return *map_;
}

std::array<int, 3> system_view::map_at(std::size_t at) const {
    auto out = position_of(places_[at].in(*game_));
    if (map_->picked.contains(at))
        for (std::size_t k = 0; k < 3; ++k)
            out[k] += map_->by[k];
    return out;
}

/// Brings what is known up to date with the pack as it was last read, and the game's map with it.
void system_view::map_ready() {
    auto& m = *map_;
    if (m.read != reads_) {
        m.read = reads_;
        m.sums.emplace(*game_);
        m.look = star_map_shown(*game_);
        m.rings.clear();
        m.pictures.clear();
        m.by = {};
        m.held = hold::none;
        m.nudged = 0;
        std::string from;
        for (const auto& path : on_.pack.files()) {
            constexpr std::string_view folder = "pictures/", ending = ".png";
            if (path.starts_with(folder) && path.ends_with(ending) &&
                path.size() > folder.size() + ending.size())
                m.pictures.push_back(
                    path.substr(folder.size(), path.size() - folder.size() - ending.size()));
            if (path == star_map_file || path == "layouts/chart.json" ||
                path == "content/cockpit.json" || path == "game.toml" || path == "species.json" ||
                is_sun_picture(path))
                if (const auto text = on_.pack.read(path); text && *text)
                    from += path + " " + std::to_string(std::hash<std::string>{}(**text)) + "\n";
        }
        for (const auto& one : places_) {
            const auto& system = one.in(*game_);
            from += std::to_string(one.cluster) + " " + system.key() + " " + system.name + " " +
                    std::to_string(system.species) + (system.retired ? " out\n" : "\n");
        }
        if (from != m.made_from) {
            m.made_from = std::move(from);
            m.scene.reset();
            m.trouble.clear();
        }
        std::erase_if(m.picked, [&](std::size_t i) { return i >= places_.size(); });
        if (m.from && *m.from >= places_.size())
            m.from.reset();
    }
    // (What the keys move is put there before another is chosen, and the pack is read again.)
    if (at_ != m.last && m.nudged > 0) {
        put_map();
        map_ready();
        return;
    }
    // (Chosen in the list or on the chart: that one alone, measured from the one before.)
    if (at_ != m.last || m.picked.empty()) {
        if (at_ != m.last && m.last < places_.size())
            m.from = m.last;
        m.last = at_;
        m.picked = {at_};
        m.by = {};
        m.nudged = 0;
    }
    const int cluster = places_[at_].cluster;
    if (m.from && (*m.from == at_ || places_[*m.from].cluster != cluster ||
                   places_[*m.from].in(*game_).retired))
        m.from.reset();
    std::erase_if(m.picked, [&](std::size_t i) { return places_[i].cluster != cluster; });
    if (m.scene && m.cluster != cluster)
        m.scene.reset(), m.trouble.clear(), m.first.reset();
    if (!m.scene && m.trouble.empty()) {
        m.cluster = cluster;
        const auto kept = m.first ? std::optional(m.eye) : std::nullopt;
        if (auto made = map_scene::open(on_.pack, cluster, owner_.gpu())) {
            m.scene = std::move(*made);
            m.uploaded = -1;
            m.first = m.scene->eye().eye();
            // (It is looked at as it was before the change.)
            if (kept)
                m.scene->eye().look_from(*kept);
        } else {
            m.trouble = made.error().message;
        }
    }
    if (!m.rings.contains(cluster)) {
        auto& rings = m.rings[cluster];
        int legs = m.sums->of(cluster, 1).legs;
        for (int far = 2; far < 5000 && rings.size() < most_rings; ++far)
            if (const int now = m.sums->of(cluster, far).legs; now != legs) {
                rings.push_back(far - 1);
                legs = now;
            }
    }
}

// ---- changing it -------------------------------------------------------------------------------

/// Makes the move of the picked systems one change.
void system_view::put_map() {
    auto& m = *map_;
    m.nudged = 0;
    if (!m.moving())
        return;
    json args{{"systems", json::array()}, {"by", {m.by[0], m.by[1], m.by[2]}}};
    for (const auto i : m.picked)
        args["systems"].push_back(places_[i].in(*game_).key());
    if (game_->clusters.size() > 1 && !m.picked.empty())
        args["cluster"] = places_[*m.picked.begin()].cluster;
    fit_ = false;
    if (!change("system.move", args))
        m.by = {};
}

void system_view::put_waiting() {
    if (map_->nudged > 0 && game_ && map_->read == reads_)
        put_map();
}

/// Moves the picked ones to `by` from where they are, no farther than the chart goes.
void system_view::move_map(std::array<int, 3> by) {
    auto& m = *map_;
    for (const auto i : m.picked) {
        const auto at = position_of(places_[i].in(*game_));
        for (std::size_t k = 0; k < 3; ++k)
            by[k] = std::clamp(by[k], -farthest - 1 - at[k], farthest - at[k]);
    }
    m.by = by;
}

void system_view::pick_on_map(std::size_t at, bool with_others) {
    auto& m = *map_;
    if (with_others) {
        if (m.picked.contains(at) && m.picked.size() > 1) {
            m.picked.erase(at);
            at = m.picked.contains(at_) ? at_ : *m.picked.begin();
        } else {
            m.picked.insert(at);
        }
        m.last = at;
    } else {
        if (at != at_)
            m.from = at_;
        m.last = at;
        m.picked = {at};
    }
    choose(at);
}

/// The two systems whose distance is shown: the two picked, else the last two clicked, the one it
/// is measured from first.
std::optional<std::pair<std::size_t, std::size_t>> system_view::map_pair() const {
    const auto& m = *map_;
    if (m.picked.size() == 2)
        return std::pair(*m.picked.begin() == at_ ? *m.picked.rbegin() : *m.picked.begin(), at_);
    if (m.from)
        return std::pair(*m.from, at_);
    return std::nullopt;
}

// ---- the panel ---------------------------------------------------------------------------------

void system_view::map_panel() {
    auto& m = *map_;
    // (Not asked for while another panel is over it: the game takes a moment to load.)
    const bool in_sight =
        ImGui::Begin(panel("star_map").c_str(), nullptr, ImGuiWindowFlags_NoScrollWithMouse);
    m.seen = in_sight && game_ && !places_.empty();
    if (!m.seen) {
        put_waiting(); // (another panel is over it)
        if (in_sight)
            dim(game_ ? tr("systems.none") : trouble_);
        ImGui::End();
        return;
    }
    map_ready();
    if (!m.scene) {
        dim(m.trouble);
        ImGui::End();
        return;
    }
    auto& eye = m.scene->eye();
    const auto see = [&](const char* key, double turn, double tilt) {
        same_line_if_fits(button_width(tr(key).c_str()));
        if (ImGui::Button(tr(key).c_str())) {
            eye.set_turning(false);
            eye.look_from({m.first->target, turn, tilt, m.first->distance});
            m.nearly_level = false;
        }
    };
    if (ImGui::Button(tr("systems.map.as_it_opens").c_str())) {
        eye.set_turning(false);
        eye.look_from(*m.first);
        m.nearly_level = false;
    }
    see("systems.map.above", 0, 90);
    see("systems.map.front", 0, low);
    see("systems.map.side", 90, low);
    bool turning = eye.turning();
    same_line_if_fits(check_width(tr("systems.map.turning").c_str()));
    if (ImGui::Checkbox(tr("systems.map.turning").c_str(), &turning))
        eye.set_turning(turning);
    same_line_if_fits(check_width(tr("systems.map.rings").c_str()));
    ImGui::Checkbox(tr("systems.map.rings").c_str(), &m.show_rings);
    usage_hint(tr("systems.map.how").c_str());

    map_keys();
    if (!game_ || m.read != reads_) {
        ImGui::End(); // (what the keys moved was put there, and the pack read again)
        return;
    }
    const ImVec2 room = ImGui::GetContentRegionAvail();
    const float below = 2 * ImGui::GetFrameHeightWithSpacing();
    map_picture(ImVec2(std::max(room.x, px(120)), std::max(room.y - below, px(100))));
    if (game_ && m.read == reads_)
        map_measure();
    ImGui::End();
}

/// The arrow keys move the picked systems across and down by one, with Shift by ten; Page Up and
/// Page Down up and down. Keys pressed one after the other are one change.
void system_view::map_keys() {
    auto& m = *map_;
    const auto& io = ImGui::GetIO();
    const bool here = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && !io.WantTextInput;
    if (here && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        m.by = {};
        m.nudged = 0;
        m.held = hold::none;
        m.nearly_level = false;
        return;
    }
    if (here && m.held == hold::none && !io.KeyCtrl && !io.KeyAlt) {
        auto& eye = m.scene->eye();
        if (ImGui::IsKeyPressed(ImGuiKey_F, false)) {
            auto from = eye.eye();
            from.target = m.scene->place_of(decimal(map_at(at_)));
            eye.look_from(from);
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Home, false))
            eye.look_from(*m.first);
        if (ImGui::IsKeyPressed(ImGuiKey_Tab, false)) {
            if (m.nudged > 0) {
                put_map();
                return;
            }
            const auto all = on_chart();
            const auto one = std::ranges::find(all, at_);
            const auto n = static_cast<std::size_t>(one - all.begin());
            if (one != all.end())
                pick_on_map(all[(n + (io.KeyShift ? all.size() - 1 : 1)) % all.size()], false);
            return;
        }
        const auto way = [](ImGuiKey more, ImGuiKey less) {
            return (ImGui::IsKeyPressed(more) ? 1 : 0) - (ImGui::IsKeyPressed(less) ? 1 : 0);
        };
        const int step = io.KeyShift ? 10 : 1;
        const std::array<int, 3> by{way(ImGuiKey_RightArrow, ImGuiKey_LeftArrow) * step,
                                    way(ImGuiKey_DownArrow, ImGuiKey_UpArrow) * step,
                                    way(ImGuiKey_PageUp, ImGuiKey_PageDown) * step};
        if (by != std::array<int, 3>{} && !places_[at_].in(*game_).retired) {
            move_map({m.by[0] + by[0], m.by[1] + by[1], m.by[2] + by[2]});
            m.nudged = nudge_wait;
            return;
        }
    }
    if (m.nudged <= 0)
        return;
    m.nudged -= io.DeltaTime;
    if (m.nudged <= 0 || !here || ImGui::IsKeyPressed(ImGuiKey_Enter, false))
        put_map();
}

/// The wheel: nearer to what is under the pointer, `at` in the map's own units, or farther from it.
void system_view::near_map(const std::array<double, 2>& at,
                           const std::optional<std::array<double, 2>>& middle) {
    auto& eye = map_->scene->eye();
    const double was = eye.eye().distance;
    eye.zoom(1 / nearer_by(ImGui::GetIO().MouseWheel));
    const double by = 1 - was / eye.eye().distance;
    if (middle && by != 0)
        eye.slide((at[0] - (*middle)[0]) * by, (at[1] - (*middle)[1]) * by);
}

void system_view::map_picture(ImVec2 size) {
    auto& m = *map_;
    auto& scene = *m.scene;
    const ImGuiIO& io = ImGui::GetIO();
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##map", size, view_buttons);
    const bool hovered = ImGui::IsItemHovered(), pressed = ImGui::IsItemActivated(),
               let_go = ImGui::IsItemDeactivated();
    const ImVec2 mouse = io.MousePos;

    // The part of the page the map is in, as large as fits, in the middle.
    const auto now = scene.seen();
    const auto& in = now.in();
    const double tall = in.height / in.squash;
    const float k = static_cast<float>(
        std::min(static_cast<double>(size.x) / in.width, static_cast<double>(size.y) / tall));
    const ImVec2 extent(static_cast<float>(in.width) * k, static_cast<float>(tall) * k);
    const ImVec2 at(corner.x + (size.x - extent.x) / 2, corner.y + (size.y - extent.y) / 2),
        end(at.x + extent.x, at.y + extent.y);
    m.area = {at, end};
    const float down = k / static_cast<float>(in.squash); // (points a unit down takes)
    const auto point = [&](const star::seen& p) {
        return ImVec2(at.x + static_cast<float>(p.x) * k, at.y + static_cast<float>(p.y) * down);
    };
    const auto units = [&](ImVec2 p) {
        return std::array<double, 2>{(p.x - at.x) / k, (p.y - at.y) / down};
    };
    const auto screen = [&](const vec3& place) -> std::optional<ImVec2> {
        const auto p = now.at(place);
        return p ? std::optional(point(*p)) : std::nullopt;
    };
    const auto place = [&](std::size_t i) { return scene.place_of(decimal(map_at(i))); };

    const auto here = on_chart();
    for (const auto i : here)
        scene.put(key_of(places_[i].in(*game_)), map_at(i));
    scene.choose(key_of(places_[at_].in(*game_)));
    const auto* picture = scene.picture();
    ImDrawList* const d = ImGui::GetWindowDrawList();
    d->AddRectFilled(corner, ImVec2(corner.x + size.x, corner.y + size.y), colour::back, px(4));
    if (picture && (m.uploaded != scene.drawn() || !m.texture)) {
        m.uploaded = scene.drawn();
        content::image made;
        if (picture->format != content::pixel_format::rgba8) {
            made = in_full_colour(*picture);
            picture = &made;
        }
        if (!m.texture || m.texture_w != picture->width || m.texture_h != picture->height) {
            SDL_DestroyTexture(m.texture);
            m.texture_w = picture->width;
            m.texture_h = picture->height;
            m.texture = SDL_CreateTexture(m.renderer, SDL_PIXELFORMAT_RGBA32,
                                          SDL_TEXTUREACCESS_STATIC, m.texture_w, m.texture_h);
        }
        if (m.texture)
            SDL_UpdateTexture(m.texture, nullptr, picture->pixels.data(), picture->width * 4);
    }
    const auto page = scene.page();
    if (m.texture)
        d->AddImage(reinterpret_cast<ImTextureID>(m.texture), at, end,
                    ImVec2(static_cast<float>(in.x) / static_cast<float>(page[0]),
                           static_cast<float>(in.y) / static_cast<float>(page[1])),
                    ImVec2(static_cast<float>(in.x + in.width) / static_cast<float>(page[0]),
                           static_cast<float>(in.y + in.height) / static_cast<float>(page[1])));
    d->PushClipRect(at, end, true);

    // ---- what lies over it ----
    m.places.clear();
    std::vector<vec3> all;
    for (const auto i : here) {
        all.push_back(place(i));
        if (const auto c = screen(all.back()))
            m.places[i] = *c;
    }
    const auto extent_is = star::extent_of(all);
    const auto circle = [&](const vec3& middle, double radius, ImU32 ink, float wide,
                            std::optional<ImU32> fill = std::nullopt) {
        constexpr int parts = 72;
        std::vector<ImVec2> round;
        for (int i = 0; i < parts; ++i) {
            const double a = i * 2 * std::numbers::pi / parts;
            const auto p = screen(middle + vec3{std::cos(a) * radius, std::sin(a) * radius, 0});
            if (!p)
                return;
            round.push_back(*p);
        }
        if (fill)
            d->AddConvexPolyFilled(round.data(), static_cast<int>(round.size()), *fill);
        d->AddPolyline(round.data(), static_cast<int>(round.size()), ink, ImDrawFlags_Closed, wide);
    };
    const int cluster = places_[at_].cluster;
    const auto& chosen = places_[at_].in(*game_);
    const bool movable = !chosen.retired;

    // A ring at each full leg, round the system measured from (else the chosen one), at its height.
    if (m.show_rings) {
        const vec3 middle = place(m.from.value_or(at_));
        const auto& rings = m.rings[cluster];
        for (std::size_t i = 0; i < rings.size(); ++i) {
            if (rings[i] > extent_is.reach * 2.5)
                break;
            circle(middle, rings[i], faded(colour::teal, .4f), px(1.5f));
            if (const auto p = screen(middle + vec3{static_cast<double>(rings[i]), 0, 0}))
                d->AddText(ImVec2(p->x + px(4), p->y - ImGui::GetTextLineHeight() / 2),
                           faded(colour::teal, .9f),
                           tr(i == 0 ? "systems.map.ring_one" : "systems.map.ring",
                              {std::to_string(i + 1)})
                               .c_str());
        }
    }

    // The levels and heights of the picked ones, and the arrow of the chosen one.
    double lowest = all.empty() ? 0 : all.front().z;
    for (const auto& p : all)
        lowest = std::min(lowest, p.z);
    const double disc = std::max(extent_is.reach * .13, 1.0);
    m.arrow.reset();
    for (const auto i : m.picked) {
        if (places_[i].in(*game_).retired)
            continue;
        const vec3 is = place(i);
        const bool main = i == at_;
        circle(is, disc, faded(colour::cream, main ? .75f : .45f), px(1.5f),
               faded(colour::cream, main ? .10f : .05f));
        if (const auto ends = now.line(is, {is.x, is.y, lowest}))
            d->AddLine(point(ends->first), point(ends->second), faded(colour::cream, .5f), px(1));
        if (const auto c = screen(is); c && !main)
            d->AddCircle(*c, px(11), faded(colour::cream, .8f), 0, px(1.5f));
    }
    ImVec2 low_end{}, high_end{};
    if (const auto c = screen(place(at_));
        c && movable && scene.height_drawn() > 0 && now.from().tilt < steep) {
        low_end = ImVec2(c->x, c->y - px(26));
        high_end = ImVec2(c->x, c->y - px(66));
        m.arrow = ImVec2(c->x, (low_end.y + high_end.y) / 2);
        const bool on_it = m.held == hold::height || (m.held == hold::none && hovered &&
                                                      off_line(mouse, low_end, high_end) <= hit(8));
        const ImU32 ink = on_it ? colour::amber : colour::cream;
        d->AddLine(ImVec2(c->x, low_end.y - px(6)), ImVec2(c->x, high_end.y + px(6)), ink, px(3));
        d->AddTriangleFilled(high_end, ImVec2(c->x + px(6), high_end.y + px(9)),
                             ImVec2(c->x - px(6), high_end.y + px(9)), ink);
        d->AddTriangleFilled(low_end, ImVec2(c->x - px(6), low_end.y - px(9)),
                             ImVec2(c->x + px(6), low_end.y - px(9)), ink);
    }

    // The journeys: that measured, and all from the chosen one while it moves.
    const auto cost = [&](std::size_t i, std::size_t j) {
        return m.sums->between(cluster, map_at(i), map_at(j));
    };
    const auto was = [&](std::size_t i, std::size_t j) {
        return m.sums->between(cluster, position_of(places_[i].in(*game_)),
                               position_of(places_[j].in(*game_)));
    };
    const auto line = [&](std::size_t i, std::size_t j, bool in_full) {
        const auto ends = now.line(place(i), place(j));
        if (!ends)
            return;
        const auto is = cost(i, j);
        const bool other = is.legs != was(i, j).legs;
        const ImVec2 a = point(ends->first), b = point(ends->second);
        d->AddLine(a, b, faded(other ? colour::amber : colour::teal, .8f), px(1.5f));
        const float t = in_full ? .5f : .62f;
        sign(d, ImVec2(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t),
             in_full ? told(is)
                     : tr(is.legs == 1 ? "systems.map.live_one" : "systems.map.live",
                          {std::to_string(is.distance), std::to_string(is.legs)}),
             other ? colour::amber : colour::teal_dark, other ? colour::back : colour::cream);
    };
    const auto pair = map_pair();
    if (m.moving() && movable)
        for (const auto i : here)
            if (!m.picked.contains(i) && !(pair && i == pair->first) &&
                !places_[i].in(*game_).retired)
                line(at_, i, false);
    if (pair && movable)
        line(pair->first, pair->second, true);
    if (m.moving())
        if (const auto c = screen(place(at_))) {
            const auto to = map_at(at_);
            d->AddText(ImVec2(c->x + px(16), c->y + px(10)), colour::cream,
                       (std::to_string(to[0]) + ", " + std::to_string(to[1]) + ", " +
                        std::to_string(to[2]))
                           .c_str());
        }
    // (Nor is it said of a view that has been turned since.)
    if (now.from().tilt >= nearly_level)
        m.nearly_level = false;
    if (m.nearly_level) {
        const auto& words = tr("systems.map.nearly_level");
        const float wrap = std::min(extent.x - px(24), px(520));
        const ImVec2 wide = ImGui::CalcTextSize(words.c_str(), nullptr, false, wrap);
        const ImVec2 from(at.x + (extent.x - wide.x) / 2, end.y - wide.y - px(16));
        d->AddRectFilled(ImVec2(from.x - px(8), from.y - px(5)),
                         ImVec2(from.x + wide.x + px(8), from.y + wide.y + px(5)), colour::raised,
                         px(6));
        d->AddText(nullptr, 0, from, colour::amber, words.c_str(), nullptr, wrap);
    }
    d->PopClipRect();

    // ---- the pointer ----
    auto& eye = scene.eye();
    std::optional<std::size_t> under;
    float nearest = hit(16);
    for (const auto& [i, c] : m.places)
        if (const float away = apart(mouse, c); hovered && away <= nearest) {
            nearest = away;
            under = i;
        }
    const layout::orbit looks{eye.eye().target, eye.eye().turn, eye.eye().tilt, 1};
    const ImVec2 ball(end.x - ball_radius() - px(10), at.y + ball_radius() + px(10));
    const bool over_ball = hovered && on_ball(ball, mouse);
    draw_ball(d, ball, looks.right(), looks.up(), looks.forward(), over_ball);
    if (over_ball)
        under.reset();
    const auto raise = [&](std::size_t i) {
        m.held = hold::height;
        // (A unit up at the system, in points of the screen.)
        const vec3 is = place(i);
        const double far = extent_is.reach * .05;
        const auto a = screen(is), b = screen(is + vec3{0, 0, far});
        m.up_a_unit = a && b ? std::max((a->y - b->y) / far * scene.height_drawn(), .02) : 1;
    };
    const bool on_arrow =
        hovered && !over_ball && m.arrow && off_line(mouse, low_end, high_end) <= hit(8);
    if (hovered && m.held == hold::none) {
        if (on_arrow)
            ImGui::SetTooltip("%s", tr("systems.map.arrow_tip").c_str());
        else if (under) {
            const auto& one = places_[*under].in(*game_);
            ImGui::SetTooltip("%s", tr("systems.map.system_tip",
                                       {one.name, holder_words(one.species), std::to_string(one.x),
                                        std::to_string(one.y), std::to_string(one.z)})
                                        .c_str());
        }
    }
    if (hovered && io.MouseWheel != 0) {
        const auto middle = now.at(eye.eye().target);
        near_map(units(mouse),
                 middle ? std::optional(std::array{middle->x, middle->y}) : std::nullopt);
    }
    const auto level = [&](ImVec2 p) {
        const auto u = units(p);
        return now.on_level(u[0], u[1],
                            scene.place_of(decimal(position_of(places_[at_].in(*game_)))).z);
    };
    if (pressed && m.held == hold::none) {
        if (m.nudged > 0) {
            // (What the keys move is put there first: the pointer takes hold of something else.)
            put_map();
            if (!game_ || m.read != reads_)
                return;
        }
        m.pressed_at = mouse;
        m.nearly_level = false;
        m.with_shift = io.KeyShift;
        m.under = under;
        m.by = {};
        if (const auto what = pull_of_click(); what != pull::hold) {
            m.held = what == pull::slide ? hold::slide : hold::turn;
        } else if (over_ball) {
            const auto& from = eye.eye();
            if (const auto way =
                    ball_end(ball, looks.right(), looks.up(), looks.forward(), mouse)) {
                const auto seen = seen_from_end(*way, from.turn);
                eye.set_turning(false);
                eye.look_from(
                    {from.target, seen.yaw,
                     std::clamp(seen.down, star::motion::least_tilt, star::motion::most_tilt),
                     from.distance});
            }
            m.held = hold::turn;
        } else if (on_arrow) {
            raise(at_);
        } else {
            m.held = hold::press;
        }
    }
    if (m.held == hold::press && apart(mouse, m.pressed_at) > px(4)) {
        if (m.under && m.with_shift && !places_[*m.under].in(*game_).retired) {
            if (!m.picked.contains(*m.under))
                pick_on_map(*m.under, true);
            raise(*m.under);
        } else if (m.under && !places_[*m.under].in(*game_).retired) {
            // (One of those picked takes the others with it; another is taken alone.)
            if (m.picked.contains(*m.under)) {
                m.last = *m.under;
                choose(*m.under);
            } else {
                pick_on_map(*m.under, false);
            }
            if (const auto from = level(m.pressed_at); from && now.from().tilt >= nearly_level) {
                m.held = hold::level;
                m.grabbed = *from;
            } else {
                m.nearly_level = true;
                m.held = hold::none;
            }
        } else {
            m.held = hold::choose;
        }
    }
    if (m.held == hold::choose) {
        const ImVec2 low(std::min(mouse.x, m.pressed_at.x), std::min(mouse.y, m.pressed_at.y)),
            high(std::max(mouse.x, m.pressed_at.x), std::max(mouse.y, m.pressed_at.y));
        d->AddRectFilled(low, high, faded(colour::cream, .08f));
        d->AddRect(low, high, faded(colour::cream, .8f), 0, 0, px(1));
        eye.wait();
        if (let_go) {
            std::set<std::size_t> in;
            for (const auto& [i, c] : m.places)
                if (c.x >= low.x && c.x <= high.x && c.y >= low.y && c.y <= high.y)
                    in.insert(i);
            if (m.with_shift)
                in.insert(m.picked.begin(), m.picked.end());
            // (One is always chosen: a box round none leaves things as they are.)
            if (!in.empty()) {
                m.picked = in;
                m.last = in.contains(at_) ? at_ : *in.begin();
                choose(m.last);
            }
        }
    }
    if (m.held == hold::level) {
        if (const auto to = level(mouse))
            move_map({static_cast<int>(std::clamp(std::round(to->x - m.grabbed.x), -1e5, 1e5)),
                      static_cast<int>(std::clamp(std::round(m.grabbed.y - to->y), -1e5, 1e5)), 0});
        eye.wait();
    } else if (m.held == hold::height) {
        move_map({0, 0,
                  static_cast<int>(std::clamp(std::round((m.pressed_at.y - mouse.y) / m.up_a_unit),
                                              -1e5, 1e5))});
        eye.wait();
    } else if (m.held == hold::turn) {
        eye.drag(io.MouseDelta.x / k, io.MouseDelta.y / down);
    } else if (m.held == hold::slide) {
        eye.slide(io.MouseDelta.x / k, io.MouseDelta.y / down);
    } else if (m.held == hold::press) {
        eye.wait();
    }
    if (let_go) {
        const auto held = std::exchange(m.held, hold::none);
        if (held == hold::press && m.under)
            pick_on_map(*m.under, m.with_shift);
        else if (held == hold::press)
            m.from.reset(); // (a click beside them all: nothing more is measured)
        else if (held == hold::level || held == hold::height)
            put_map();
    }
    // (The map goes on by the game's own ticks, seventy a second.)
    m.ticks += std::min(static_cast<double>(io.DeltaTime), .1) * 70;
    for (; m.ticks >= 1; m.ticks -= 1)
        eye.tick();
    m.eye = eye.eye();
}

/// The distance between the two last clicked, which can be typed, and the line between them.
void system_view::map_measure() {
    auto& m = *map_;
    const auto pair = map_pair();
    if (!pair) {
        dim(tr("systems.map.measure_how"));
        return;
    }
    const auto [a, b] = *pair;
    const auto &from = places_[a].in(*game_), &to = places_[b].in(*game_);
    const std::string from_key = key_of(from), to_key = key_of(to);
    const auto cost = m.sums->between(places_[a].cluster, map_at(a), map_at(b));
    json who{{"system", to.key()}, {"from", from.key()}};
    if (game_->clusters.size() > 1)
        who["cluster"] = places_[a].cluster;
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(tr("systems.map.from_to", {from.name, to.name}).c_str());
    const auto number = [&](int id, const char* key, int value, int most) -> std::optional<int> {
        same_line_if_fits(px(64) + ImGui::CalcTextSize(tr(key).c_str()).x + px(8));
        int now = m.typing == id ? m.typed : value;
        ImGui::SetNextItemWidth(px(64));
        ImGui::InputInt(("##" + std::to_string(id)).c_str(), &now, 0, 0);
        const ImVec2 least = ImGui::GetItemRectMin(), last = ImGui::GetItemRectMax();
        m.fields[static_cast<std::size_t>(id - 1)] =
            ImVec2((least.x + last.x) / 2, (least.y + last.y) / 2);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tr("systems.map.type_tip", {to.name, from.name}).c_str());
        const bool left = ImGui::IsItemDeactivated(), done = ImGui::IsItemDeactivatedAfterEdit();
        if (ImGui::IsItemActive()) {
            m.typing = id;
            m.typed = now;
        } else if (left && m.typing == id) {
            m.typing = 0;
        }
        ImGui::SameLine(0, px(5));
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(tr(key).c_str());
        return done && now != value ? std::optional(std::clamp(now, 1, most)) : std::nullopt;
    };
    const auto distance = number(1, "systems.map.units", cost.distance, farthest);
    const auto legs = number(2, "systems.map.legs", cost.legs, 1000);
    std::string rest = tr("systems.map.fuel", {std::to_string(cost.fuel)});
    if (cost.days)
        rest += tr(*cost.days == 1 ? "systems.map.day" : "systems.map.days",
                   {std::to_string(*cost.days)});
    same_line_if_fits(ImGui::CalcTextSize(rest.c_str()).x);
    const auto tank = m.sums->tank();
    const bool too_far = tank && cost.fuel > *tank;
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(too_far ? colour::bad : colour::dim), "%s",
                       rest.c_str());
    if (too_far && ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tr("systems.map.more_than_tank", {std::to_string(*tank)}).c_str());
    const bool joined = std::ranges::any_of(m.look["lines"], [&](const json& line) {
        return (line["from"] == from_key && line["to"] == to_key) ||
               (line["from"] == to_key && line["to"] == from_key);
    });
    const auto& words = tr(joined ? "systems.map.unjoin" : "systems.map.join");
    same_line_if_fits(button_width(words.c_str()));
    const bool line = ImGui::Button(words.c_str());
    if (distance || legs) {
        json args = who;
        args[distance ? "distance" : "legs"] = distance ? *distance : *legs;
        fit_ = false;
        change("system.set_distance", args);
    } else if (line) {
        json args{{"from", from.key()}, {"to", to.key()}};
        if (game_->clusters.size() > 1)
            args["cluster"] = places_[a].cluster;
        change(joined ? "starmap.remove_line" : "starmap.set_line", args);
    }
}

// ---- the form ----------------------------------------------------------------------------------

/// Where the chosen system is and how the map shows it, and how the whole map looks.
void system_view::map_form(const json& who, const content::star_system& system) {
    auto& m = *map_;
    if (m.read != reads_ || !m.look.is_object())
        return; // (the panel has not been drawn since the pack was read)
    const int before = reads_;
    const auto same = [&] { return reads_ == before; };
    json at{system.x, system.y, system.z};
    if (held_value(tr("systems.position").c_str(), at, [](json& v) {
            int numbers[3] = {v[0].get<int>(), v[1].get<int>(), v[2].get<int>()};
            if (!ImGui::DragInt3("##v", numbers, 1, -farthest - 1, farthest, "%d",
                                 ImGuiSliderFlags_AlwaysClamp))
                return false;
            v = {numbers[0], numbers[1], numbers[2]};
            return true;
        })) {
        set(who, "position", at);
        return;
    }
    if (m.picked.size() > 1)
        dim(tr("systems.map.several", {std::to_string(m.picked.size())}));

    const auto change_look = [&](json values) {
        json args = who;
        args["values"] = std::move(values);
        change("starmap.set_system", args);
    };
    // (Taken as it was: a change reads all of it anew.)
    const json look = m.look;
    const auto key = key_of(system);
    const auto one = std::ranges::find_if(look["systems"], [&](const json& s) {
        return s["key"] == key && s["cluster"] == places_[at_].cluster;
    });
    const auto automatic = [&](const char* name, const char* words) {
        if ((*one)[name]["set_by"] != "hand" || !same())
            return;
        ImGui::PushID(name);
        if (ImGui::Button(tr(words).c_str()))
            change_look({{name, nullptr}});
        ImGui::PopID();
    };
    const std::vector<std::pair<json, std::string>> shapes{
        {nullptr, tr("systems.map.automatic")},      {"dot", tr("systems.map.shape.dot")},
        {"ball", tr("systems.map.shape.ball")},      {"ring", tr("systems.map.shape.ring")},
        {"square", tr("systems.map.shape.square")},  {"star", tr("systems.map.shape.star")},
        {"picture", tr("systems.map.shape.picture")}};
    if (one != look["systems"].end()) {
        heading(tr("systems.map.on_the_map"));
        json own = json::object();
        for (const auto whole = look["look"].value("systems", json::object());
             const auto& [name, values] : whole.items())
            if (games::trade::system_key(name) == key)
                own = values;
        json shape = own.value("shape", json());
        const bool has_picture = !(*one)["picture"]["value"].is_null();
        auto offered = shapes;
        if (!has_picture)
            offered.pop_back(); // (that one needs a picture first)
        if (choice(tr("systems.map.dot"), shape, offered)) {
            change_look({{"shape", shape}});
            return;
        }
        json ink = (*one)["colour"]["value"];
        if (colour_field(tr("systems.map.colour"), ink)) {
            change_look({{"colour", ink}});
            return;
        }
        const auto by = (*one)["colour"]["set_by"].get<std::string>();
        if (by != "hand")
            dim(tr(by == "sun"      ? "systems.map.colour_by_sun"
                   : by == "holder" ? "systems.map.colour_by_holder"
                                    : "systems.map.colour_by_name"));
        automatic("colour", "systems.map.automatic_colour");
        if (!same())
            return;
        json size = (*one)["size"]["value"];
        if (number_slider(tr("systems.map.size").c_str(), size, 1, 1, 64, true)) {
            change_look({{"size", size}});
            return;
        }
        automatic("size", "systems.map.automatic_size");
        if (!same())
            return;
        std::vector<std::pair<json, std::string>> pictures{{nullptr, tr("systems.map.no_picture")}};
        for (const auto& name : m.pictures)
            pictures.emplace_back(name, name);
        json picture = own.value("picture", json());
        if (choice(tr("systems.map.picture"), picture, pictures)) {
            json values{{"picture", picture}};
            if (!picture.is_null() && !shape.is_null() && shape != "picture")
                values["shape"] = nullptr; // (so that the picture is seen)
            change_look(values);
            return;
        }
        const auto& models = game_->content->cockpit().scenery.models.places;
        if (const auto sun = models.find(key); sun != models.end() && !sun->second.sun.empty()) {
            const bool there =
                std::ranges::find(m.pictures, "suns/" + sun_picture_name(key)) != m.pictures.end();
            if (ImGui::Button(
                    tr(there ? "systems.map.make_again" : "systems.map.make_picture").c_str(),
                    ImVec2(-1, 0))) {
                json args = who;
                if (there)
                    args["replace"] = true;
                change("starmap.make_picture", args);
                return;
            }
        }
        if (has_picture) {
            json frame = own.value("frame", json());
            if (choice(tr("systems.map.frame"), frame,
                       {{nullptr, tr("systems.map.automatic")},
                        {"round", tr("systems.map.frame.round")},
                        {"square", tr("systems.map.frame.square")}})) {
                change_look({{"frame", frame}});
                return;
            }
            json edge = (*one)["frame_colour"]["value"];
            const bool none = edge.is_null();
            if (none)
                edge = {255, 255, 255};
            if (colour_field(tr("systems.map.frame_colour"), edge)) {
                change_look({{"frame_colour", edge}});
                return;
            }
            if (none)
                dim(tr("systems.map.no_edge"));
            automatic("frame_colour", "systems.map.automatic_frame_colour");
            if (!same())
                return;
        }
    }
    map_whole(look, shapes);
}

void system_view::map_whole(const json& look,
                            const std::vector<std::pair<json, std::string>>& shapes) {
    auto& m = *map_;
    static const games::supply::star_map_look usual;
    const auto given = game_->content->star_map();
    const auto& is = given ? *given : usual;
    const auto put = [&](const char* group, json values) {
        change("starmap.set", {{"values", {{group, std::move(values)}}}});
        return true;
    };
    const auto flag = [&](const char* words, bool now, const char* group, const char* name) {
        if (!ImGui::Checkbox(tr(words).c_str(), &now))
            return false;
        return put(group, {{name, now}});
    };
    const auto ink = [&](const char* words, const std::optional<content::rgb>& now,
                         const char* group, const char* name) {
        json value = colour_json(now.value_or(content::rgb{200, 200, 200}));
        // (Several have the same words.)
        ImGui::PushID(words);
        const bool changed = colour_field(tr(words), value);
        ImGui::PopID();
        return changed && put(group, {{name, value}});
    };
    const auto amount = [&](const char* words, double now, float least, float most,
                            const char* group, const char* name) {
        json value = rounded(now);
        ImGui::PushID(words);
        const bool changed = number_slider(tr(words).c_str(), value, 1, least, most, false);
        ImGui::PopID();
        return changed && put(group, {{name, value}});
    };

    heading(tr("systems.map.all_dots"));
    json shape = look["look"].value("dots", json::object()).value("shape", json());
    auto offered = shapes;
    if (is.dots.picture.empty())
        offered.pop_back();
    if (choice(tr("systems.map.dots"), shape, offered)) {
        put("dots", {{"shape", shape}});
        return;
    }
    if (amount("systems.map.dots_size", is.dots.size.value_or(8), 1, 64, "dots", "size"))
        return;
    json by = is.dots.holder_first ? "holder" : "sun";
    if (choice(tr("systems.map.colours"), by,
               {{"sun", tr("systems.map.by_sun")}, {"holder", tr("systems.map.by_holder")}})) {
        put("dots", {{"colours", by}});
        return;
    }
    if (ImGui::Button(tr("systems.map.keep_colours").c_str(), ImVec2(-1, 0))) {
        change("starmap.keep_colours", {{"by", by}});
        return;
    }
    dim(tr("systems.map.keep_colours_words"));

    heading(tr("systems.map.lines"));
    json which = look["which_lines"];
    if (choice(tr("systems.map.lines_shown"), which,
               {{"none", tr("systems.map.lines.none")},
                {"listed", tr("systems.map.lines.listed")},
                {"near", tr("systems.map.lines.near")}})) {
        put("lines", {{"which", which}});
        return;
    }
    if (ink("systems.map.lines_colour", is.lines.colour, "lines", "colour") ||
        amount("systems.map.lines_width", is.lines.width.value_or(1), .25f, 8, "lines", "width") ||
        flag("systems.map.lines_dashed", is.lines.dashed, "lines", "dashed") ||
        ink("systems.map.course_colour", is.course.colour, "course", "colour"))
        return;

    heading(tr("systems.map.grid"));
    if (flag("systems.map.grid_shown", is.grid.show, "grid", "show"))
        return;
    if (is.grid.show && (flag("systems.map.uprights", is.grid.uprights, "grid", "uprights") ||
                         ink("systems.map.grid_colour", is.grid.colour, "grid", "colour")))
        return;

    heading(tr("systems.map.names"));
    if (ink("systems.map.names_colour", is.names.colour, "names", "colour") ||
        ink("systems.map.chosen_colour", is.names.chosen_colour, "names", "chosen_colour"))
        return;

    heading(tr("systems.map.turn"));
    if (amount("systems.map.turn_seconds", is.turn.seconds, 5, 300, "turn", "seconds") ||
        amount("systems.map.height_drawn", is.turn.height_drawn, 0, 500, "turn", "height_drawn"))
        return;
    dim(tr("systems.map.opens_at",
           {json(rounded(is.turn.yaw)).dump(), json(rounded(is.turn.tilt)).dump()}));
    if (ImGui::Button(tr("systems.map.open_so").c_str(), ImVec2(-1, 0)) && m.scene) {
        const auto& eye = m.scene->eye().eye();
        m.first->turn = eye.turn, m.first->tilt = eye.tilt;
        put("turn", {{"yaw", rounded(std::remainder(eye.turn, 360.0))},
                     {"tilt", rounded(std::clamp(eye.tilt, 4.0, 90.0))}});
    }
}

} // namespace starspeed::studio
