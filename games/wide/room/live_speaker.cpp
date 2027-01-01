// A talk's speaker that is a 3D model (see the header).
#include "games/wide/room/live_speaker.h"

#include "core/words.h"
#include "games/common/screens/live_speaker.h"
#include "games/common/sequence/front_json.h"
#include "games/wide/present/figure_painter.h"
#include "games/wide/present/mesh_pose.h"
#include "games/wide/room/full_colour.h"
#include "games/wide/scene3d/scene3d_director.h"
#include "games/wide/supply/sprite_json.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <memory>
#include <nlohmann/json.hpp>
#include <numbers>
#include <utility>
#include <vector>

namespace starspeed::games::room {

namespace {

using nlohmann::json;

constexpr int ticks_per_second = 70;
/// The ticks a face takes to come to another expression.
constexpr int face_ticks = 15;
/// The slowest a mouth says a line that is given more time than its letters need, in letters a
/// second: it is still for the rest of it.
constexpr int slowest_speech = 6;
/// A speaker as large as this, in pixels down, is painted no finer, however fine the window's are:
/// it would cost a slow machine more than it shows.
constexpr int fine_enough = 720;

/// The keys of a speaker that only a model has.
constexpr std::array<const char*, 6> model_keys{"height",     "origin", "turn",
                                                "expression", "camera", "light"};

json read_text(std::string_view text) {
    return json::parse(text, nullptr, false);
}

std::string sprite_of(const json& in) {
    return in.is_object() && in.contains("sprite") && in["sprite"].is_string()
               ? in["sprite"].get<std::string>()
               : std::string();
}

/// What of the model is its head, by its name: the shortest one with "head" in it, in any case.
std::string head_part(const supply::model_moves& moves) {
    std::string out;
    for (const auto& name : moves.parts) {
        std::string lower = name;
        std::ranges::transform(lower, lower.begin(), [](char c) {
            return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        });
        if (lower.find("head") != std::string::npos && (out.empty() || name.size() < out.size()))
            out = name;
    }
    return out;
}

/// A whole number that divides `all` and is at most `most` (at least 1): the largest.
int part_of(int all, int most) {
    for (int k = std::min(all, most); k > 1; --k)
        if (all % k == 0)
            return k;
    return 1;
}

class speaker final : public screens::live_speaker {
public:
    speaker(std::shared_ptr<const model_figure> figure, const speaker_look& look,
            const head_place& head)
        : figure_(std::move(figure)), look_(look), head_(head) {
        state_.of = figure_;
        static_cast<void>(express(look_.expression));
        for (auto& shape : state_.shapes) // (it has it from the start)
            shape.ticks = 0;
        for (const auto& picture : figure_->mesh->textures)
            surfaces_.emplace_back(picture);
    }

    void play(int tag, int gone) override {
        if (tag >= 0 && static_cast<std::size_t>(tag) < figure_->tags.size())
            state_.play(figure_->tags[static_cast<std::size_t>(tag)].action, gone, now_);
    }

    void say(std::string_view words, int ticks) override {
        if (state_.says && state_.says->line.ended < 0)
            state_.says->line.ended = now_;
        if (ticks <= 0 || !figure_->moves->mouth.any())
            return;
        auto& says = state_.says.emplace();
        says.until = now_ + ticks;
        says.line.sounds = std::make_shared<const std::vector<animation::mouth_sound>>(
            animation::sounds_of(words));
        says.line.begun = now_;
        // (As fast as says all of it in the time it has.)
        const auto letters = animation::letters_in(words);
        says.line.a_second = static_cast<int>(std::clamp<std::int64_t>(
            (letters * ticks_per_second + ticks - 1) / ticks, slowest_speech, 1000));
    }

    bool express(std::string_view look) override {
        const auto& moves = *figure_->moves;
        auto shown = moves.expression(look.empty() ? std::string_view(look_.expression) : look);
        const bool known = look.empty() || shown.has_value();
        if (!shown)
            shown = moves.expression(look_.expression).value_or(supply::face_expression{});
        scene3d::express(state_.shapes, *shown, 100, face_ticks, scene3d::ease::in_out, now_);
        return known;
    }

    void step() override {
        ++now_;
        state_.settle(now_);
        if (state_.says && state_.says->line.ended < 0 && state_.says->until <= now_)
            state_.says->line.ended = now_;
    }

    void draw(render::renderer& r, const render::view& v, const screens::speaker_stage& stage,
              int gone) override {
        const auto& area = stage.area;
        if (area.w <= 0 || area.h <= 0)
            return;
        const bool palette = !r.draws_full_colour() || look_.in_palette.value_or(stage.in_entries);
        const int finest = std::max(1, r.pixels_per_unit());
        const int k = look_.fine ? part_of(finest, fine_enough / area.h) : 1;
        placed now = place(stage, k);
        // (What is seen of it: inside the scene, and inside the view.)
        const auto edge = [&](int low, int size, int most, int origin) {
            const long long last = std::min<long long>(static_cast<long long>(low) + size,
                                                       static_cast<long long>(most) + 1);
            return std::pair{(std::max(low, 0) - origin) * k,
                             static_cast<int>((last - origin) * k)};
        };
        const auto [left, right] = edge(area.x, area.w, v.max_x, now.x);
        const auto [top, bottom] = edge(area.y, area.h, v.max_y, now.y);
        if (left >= right || top >= bottom)
            return;
        now.view.wanted = {left, top, right, bottom};
        paint(pose_of(state_, gone, now_), now.view, k);
        const auto& made = painted_.picture;
        if (made.width <= 0)
            return;
        r.draw_sprite_scaled(v, now.x + painted_.left / k, now.y + painted_.top / k, made.width / k,
                             made.height / k,
                             palette ? entries_of(r.palette(), stage.turning) : made);
    }

private:
    /// How it is seen, and the unit its origin is put at.
    struct placed {
        present::figure_view view;
        int x = 0, y = 0;
    };

    placed place(const screens::speaker_stage& stage, int k) const {
        const auto& area = stage.area;
        placed out;
        auto& view = out.view;
        view.turn = look_.as.turn.value_or(0);
        view.down = look_.down;
        double x = 0, y = 0; // (in units, from the scene's corner)
        if (look_.as.height) {
            const double unit = static_cast<double>(area.w) / std::max(1, stage.across);
            view.origin = figure_->origin;
            view.scale = figure_->per_unit * unit * k;
            x = look_.at_x * unit, y = look_.at_y * unit;
        } else {
            // The head, a little free over it, and as much under it as shows the shoulders; or more
            // where the scene is too narrow for the head.
            const double free = head_.tall * 0.25;
            const double under = std::min(head_.tall * 0.75, head_.below * 0.55);
            const double scale =
                std::min(area.h / (free + head_.tall + under), area.w / (2.3 * head_.half)) *
                look_.zoom / 100;
            view.origin = head_.middle;
            view.scale = scale * k;
            const double seen = area.h / scale;
            x = area.w / 2.0;
            y = seen > head_.tall
                    ? (head_.tall / 2 + (seen - head_.tall) * free / (free + under)) * scale
                    : area.h / 2.0;
        }
        if (look_.wide > 0) {
            view.focal = area.w * k / 2.0 / std::tan(look_.wide * std::numbers::pi / 360);
            view.across = (x - area.w / 2.0) * k;
            view.below = (y - area.h / 2.0) * k;
        }
        const auto whole = [](double v) {
            return static_cast<int>(std::floor(std::clamp(v, -1e6, 1e6) + 0.5));
        };
        out.x = area.x + whole(x), out.y = area.y + whole(y);
        return out;
    }

    /// Paints it in `pose` seen so, if it is not as it was last painted.
    void paint(present::model_pose pose, const present::figure_view& view, int k) {
        if (seen_ && k == k_ && *seen_ == view && pose_ == pose)
            return;
        pose_ = std::move(pose), seen_ = view, k_ = k;
        const auto& mesh = *figure_->mesh;
        present::figure_piece piece;
        piece.pictures = &surfaces_;
        piece.points = !pose_.still() && figure_->moves->motion &&
                               present::pose_mesh(mesh, figure_->moves->motion.get(), pose_, posed_)
                           ? &posed_.model
                           : &mesh;
        const auto& light = look_.light;
        painter_.paint({piece}, view,
                       {static_cast<double>(light.round), static_cast<double>(light.up),
                        light.strength / 100.0, light.everywhere / 100.0},
                       k, painted_);
        in_entries_ = false;
    }

    /// The picture in the entries of `colours`, without those that turn and the toolkit's own,
    /// which change as the page is shown.
    const content::image& entries_of(content::palette colours, const std::bitset<256>& turning) {
        for (std::size_t i = 0; i < colours.colors.size(); ++i)
            if (i >= 240 || turning.test(i))
                colours.colors[i] = colours.colors[0];
        if (!entries_ || entries_->colours().colors != colours.colors) {
            entries_.emplace(colours);
            in_entries_ = false;
        }
        if (!std::exchange(in_entries_, true))
            shown_ = room::in_entries(painted_.picture, *entries_);
        return shown_;
    }

    std::shared_ptr<const model_figure> figure_;
    speaker_look look_;
    head_place head_;
    live_state state_;
    std::int64_t now_ = 0;
    std::vector<present::picture_levels> surfaces_;
    present::figure_painter painter_;
    present::posed_mesh posed_;
    present::figure_picture painted_;
    /// What it was painted from.
    present::model_pose pose_;
    std::optional<present::figure_view> seen_;
    int k_ = 0;
    std::optional<nearest_entries> entries_;
    content::image shown_; ///< the picture in those entries
    bool in_entries_ = false;
};

/// Reads what only a model has of the speaker `doc`.
bool read_look(sequence::json_reader& in, const json& doc, speaker_look& out) {
    int number = 0;
    if (doc.contains("height")) {
        if (!in.number(doc, "height", 1, ceilings::place, number, ""))
            return false;
        out.as.height = number;
        if (!doc.contains("at"))
            return in.fail("", core::tr("live_speaker.height_needs_at"));
    }
    if (doc.contains("turn")) {
        if (!in.number(doc, "turn", -360, 360, number, ""))
            return false;
        out.as.turn = number;
    }
    if (const auto at = doc.find("origin"); at != doc.end()) {
        if (*at != "feet" && *at != "model")
            return in.fail("", core::tr("room_set.origin_must_be"));
        out.as.own_origin = *at == "model";
    }
    if (const auto at = doc.find("expression"); at != doc.end()) {
        if (!at->is_string() || at->get<std::string>().empty())
            return in.fail("", core::tr("live_speaker.expression_must_be_name"));
        out.expression = at->get<std::string>();
    }
    if (const auto at = doc.find("camera"); at != doc.end()) {
        if (!at->is_object())
            return in.fail("", core::tr("live_speaker.camera_must_be"));
        if (!in.keys(*at, {"down", "wide", "zoom", "pixels", "colours"}, "camera") ||
            !in.number(*at, "down", -90, 90, out.down, "camera") ||
            !in.number(*at, "wide", 0, 160, out.wide, "camera") ||
            !in.number(*at, "zoom", 1, 100000, out.zoom, "camera"))
            return false;
        if (const auto p = at->find("pixels"); p != at->end()) {
            if (*p != "page" && *p != "window")
                return in.fail("camera", core::tr("live_speaker.camera_pixels"));
            out.fine = *p == "window";
        }
        if (const auto p = at->find("colours"); p != at->end()) {
            if (*p != "palette" && *p != "full")
                return in.fail("camera", core::tr("room_set.camera_colours"));
            out.in_palette = *p == "palette";
        }
    }
    if (const auto at = doc.find("light"); at != doc.end()) {
        if (!at->is_object())
            return in.fail("", core::tr("live_speaker.light_must_be"));
        return read_light(in, *at, out.light);
    }
    return true;
}

} // namespace

head_place head_of(const model_figure& figure, int action) {
    const auto& box = *figure.mesh->box;
    const double foot = static_cast<double>(box.lo[1]), crown = static_cast<double>(box.hi[1]);
    head_place out;
    for (std::size_t i = 0; i < 3; ++i)
        out.middle[i] = (static_cast<double>(box.lo[i]) + static_cast<double>(box.hi[i])) / 2;
    double neck = crown - (crown - foot) / 4;

    present::model_pose stands;
    stands.clip = figure.actions[static_cast<std::size_t>(action)].clip;
    present::posed_mesh posed;
    const auto* const motion = figure.moves->motion.get();
    const auto& standing =
        !stands.clip.empty() && present::pose_mesh(*figure.mesh, motion, stands, posed)
            ? posed.model
            : *figure.mesh;
    if (const auto name = head_part(*figure.moves); motion && !name.empty()) {
        const present::carried_parts parts(*motion, static_cast<float>(figure.moves->scale),
                                           stands);
        // (Right, ahead and up; ahead is along a mesh's -z.)
        if (const auto at = parts.hung_on(name)) {
            out.middle[0] = at->move[0], out.middle[2] = -at->move[1];
            neck = at->move[2];
        }
    }
    double top = neck, low = crown, half = 0;
    for (const auto& part : standing.parts)
        for (const auto index : part.indices)
            if (index < part.points.size()) {
                const auto& p = part.points[index];
                const double y = static_cast<double>(p.y);
                low = std::min(low, y);
                if (y <= neck)
                    continue;
                top = std::max(top, y);
                half = std::max(half, std::hypot(static_cast<double>(p.x) - out.middle[0],
                                                 static_cast<double>(p.z) - out.middle[2]));
            }
    if (!(top > neck)) // (its "head" is above all there is of it)
        top = crown, neck = crown - std::max((crown - foot) / 4, 1e-6);
    out.tall = std::max(top - neck, 1e-6);
    // (What sticks out beside the head, a pack on the back say, does not make it small.)
    out.half = std::clamp(half, out.tall * 0.25, out.tall);
    out.below = std::max(neck - low, 0.0);
    out.middle[1] = (top + neck) / 2;
    return out;
}

bool is_model_speaker(std::string_view text) {
    return supply::is_sprite_scene(text) && names_model(sprite_of(read_text(text)));
}

std::string key_of_a_model(std::string_view text) {
    const auto doc = read_text(text);
    if (!doc.is_object() || names_model(sprite_of(doc)))
        return {};
    const auto at =
        std::ranges::find_if(model_keys, [&](const char* key) { return doc.contains(key); });
    return at == model_keys.end() ? std::string() : *at;
}

core::result<animation::sprite_speaker>
read_model_speaker(std::string_view text, const std::string& where, figure_store& models) {
    auto doc = read_text(text);
    sequence::json_reader in(where);
    speaker_look look;
    if (!read_look(in, doc, look))
        return std::unexpected(in.error());
    for (const char* key : model_keys)
        doc.erase(key);
    const auto name = sprite_of(doc);
    const auto wrong = [&](const std::string& why) {
        in.fail("", why);
        return std::unexpected(in.error());
    };
    const auto colon = name.find(':');
    if (!sequence::plain_name(name.substr(0, colon)))
        return wrong(core::tr("live_speaker.model_name", {name}));
    camera_record camera;
    camera.down = look.down;
    figure_ask ask{camera, look.as};
    ask.as.turn = look.as.turn.value_or(0);
    const auto figure = models.find(name, ask);
    if (!figure)
        return wrong(core::tr("live_speaker.cannot_be_read", {name, figure.error().message}));
    const auto& sheet = *(*figure)->sheet;
    const auto& moves = *(*figure)->moves;
    // (Every model stands. One that has nothing for when it talks goes on standing then, also where
    // the scene says the usual name, as one written for a sprite may.)
    if ((!doc.contains("talk") || doc["talk"] == "talk") && sheet.tag_index("talk") < 0)
        doc["talk"] = doc.value("idle", json("idle"));
    for (const char* key : {"idle", "talk"})
        if (doc.contains(key) && doc[key].is_string() &&
            sheet.tag_index(doc[key].get<std::string>()) < 0)
            return wrong("'" + std::string(key) + "': " +
                         scene3d::not_of_model(moves, name, doc[key].get<std::string>(),
                                               supply::moved_kind::clip));
    if (!look.expression.empty() && !moves.expression(look.expression))
        return wrong("'expression': " + scene3d::not_of_model(moves, name, look.expression,
                                                              supply::moved_kind::expression));
    if (!doc.contains("at"))
        doc["at"] = {0, 0};
    auto out = supply::read_sprite_speaker(
        doc.dump(), where,
        [&](const std::string&) -> core::result<std::shared_ptr<const animation::sprite_sheet>> {
            return (*figure)->sheet;
        },
        true);
    if (!out)
        return out;
    look.at_x = out->at_x, look.at_y = out->at_y;
    out->framed = !look.as.height;
    const auto idle = static_cast<std::size_t>(sheet.tag_index(out->idle));
    out->live = [figure = *figure, look, head = head_of(**figure, (*figure)->tags[idle].action)]() {
        return std::make_unique<speaker>(figure, look, head);
    };
    return out;
}

} // namespace starspeed::games::room
