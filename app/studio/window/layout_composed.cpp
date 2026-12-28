// The composed view of the layout views: what the player will see of the ships, as the game draws
// them. Ships are only chosen in it, and nothing of how it is looked at is kept in the pack.

#include "studio/window/layout_draw.h"
#include "studio/window/layout_view.h"
#include "studio/window/strings.h"
#include "studio/window/theme.h"
#include "studio/window/view_controls.h"

#include <algorithm>
#include <cmath>
#include <imgui_internal.h>

namespace starspeed::studio {

using namespace drawn;
using layout::vec3;

namespace {

constexpr double slow = 30;       ///< a picture that takes longer, in milliseconds,
constexpr double slow_wait = .15; ///< is drawn only so often while something is dragged (seconds)
constexpr double drawn_size = .72;

constexpr const char* from_names[] = {"layout.behind", "layout.cockpit", "layout.free"};

} // namespace

void layout_view::composed_bar() {
    for (int i = 0; i < 3; ++i) {
        const auto words = tr(from_names[i]);
        if (i > 0)
            same_line_if_fits(check_width(words.c_str()), px(14));
        if (ImGui::RadioButton(words.c_str(), !still_asked_ && static_cast<int>(from_) == i))
            look(static_cast<from>(i));
    }
    if (!still_offered_)
        return;
    const auto words = tr("layout.as_game");
    const float wide = button_width(words.c_str());
    same_line_if_fits(wide, px(14));
    // (At the right, where it is on the line of the others.)
    const float spare = ImGui::GetContentRegionAvail().x - wide;
    if (spare > 0)
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + spare);
    const bool on = still_asked_;
    if (on)
        ImGui::PushStyleColor(ImGuiCol_Button, colour::teal_dark);
    if (ImGui::Button(words.c_str()))
        still_asked_ = !still_asked_;
    if (on)
        ImGui::PopStyleColor();
    if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(px(360));
        ImGui::TextUnformatted(tr("layout.as_game_tip").c_str());
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

/// How many of the ships are in the picture, and where those are that are not.
std::string layout_view::outside_words() const {
    std::string out;
    int in = 0, all = 0;
    for (std::size_t i = 1; i < composed_items_.size(); ++i) {
        const auto& one = composed_items_[i];
        const auto s = layout::see(composed_sight_, at_of(one), one.size * drawn_size);
        ++all;
        in += s.in ? 1 : 0;
        if (s.in)
            continue;
        const char* const where =
            s.behind || std::abs(s.round) > 90
                ? (from_ == from::free ? "layout.out_behind_camera" : "layout.out_behind")
            : std::abs(s.round) >= std::abs(s.above)
                ? (s.round < 0 ? "layout.out_left" : "layout.out_right")
                : (s.above > 0 ? "layout.out_above" : "layout.out_below");
        out += " " + tr(where, {std::to_string(i)});
    }
    if (all == 0)
        return tr("layout.no_ships");
    return tr("layout.in_picture", {std::to_string(in), std::to_string(all)}) + out;
}

/// The picture of the composed view, of what it shows now.
layout_shot layout_view::composed_shot() const {
    layout_shot shot;
    for (const auto& one : composed_items_)
        shot.ships.push_back({one.species, one.kind, one.place, one.heading, one.pitch});
    if (from_ == from::cockpit) {
        shot.cockpit = true;
        return shot;
    }
    const auto round = [](const vec3& v) {
        return std::array<int, 3>{static_cast<int>(std::lround(v.x)),
                                  static_cast<int>(std::lround(v.y)),
                                  static_cast<int>(std::lround(v.z))};
    };
    const auto& s = composed_sight_;
    shot.eye = round(s.eye);
    // (Far enough that whole units say the way finely.)
    shot.aim = round(s.eye + s.forward * 100000);
    shot.fov = from_ == from::behind ? scene_->behind(composed_items_.front().size).fov
                                     : static_cast<int>(layout::lens::fov);
    return shot;
}

const content::image* layout_view::composed_picture() {
    if (!scene_ || now_.empty())
        return nullptr;
    composed_items_ = now_;
    composed_sight_ = sight_;
    return scene_->picture(composed_shot(), composed_view);
}

void layout_view::composed() {
    if (items_.empty())
        return;
    composed_bar();
    if (!scene_) {
        ImGui::PushStyleColor(ImGuiCol_Text, colour::amber);
        ImGui::TextWrapped("%s", scene_trouble_.c_str());
        ImGui::PopStyleColor();
        return;
    }
    drawn_composed_ = true;
    const bool still = still_asked_ && (still_.picture || !still_.trouble.empty());

    // The picture, drawn again where what it shows has changed.
    const double now = ImGui::GetTime();
    const bool wait = grip_ != grip::none && composed_took_ > slow && !composed_items_.empty() &&
                      now - composed_at_ < slow_wait;
    if (!wait) {
        composed_items_ = now_;
        composed_sight_ = sight_;
        composed_at_ = now;
    }
    const auto& s = composed_sight_;
    const layout_shot shot = composed_shot();
    const int before = scene_->drawn(composed_view);
    const auto* const picture = still ? nullptr : scene_->picture(shot, composed_view);
    if (scene_->drawn(composed_view) != before)
        composed_took_ = scene_->took();
    SDL_Texture* const texture = still ? still_.picture : put_picture(picture, composed_view);

    // What is said under it, over as many lines as it needs.
    const ImVec2 room = ImGui::GetContentRegionAvail();
    std::string said = still ? tr("layout.still_words") : outside_words();
    if (ships_fixed_ && !still)
        said.clear();
    const std::string more = still                        ? std::string()
                             : composed_items_.size() > 1 ? tr("layout.choose_hint")
                                                          : std::string();
    const float gap = ImGui::GetStyle().ItemSpacing.y;
    const auto tall_of = [&](const std::string& text) {
        return text.empty() ? 0.0f
                            : ImGui::CalcTextSize(text.c_str(), nullptr, false, room.x).y + gap;
    };
    const bool one_line = !more.empty() && ImGui::CalcTextSize(said.c_str()).x + px(18) +
                                                   ImGui::CalcTextSize(more.c_str()).x <=
                                               room.x;
    float below = tall_of(said) + (one_line ? 0 : tall_of(more));
    if (still)
        below += ImGui::GetFrameHeight() + gap;

    double width = s.width, height = s.height;
    if (still && still_.width > 0)
        width = still_.width, height = still_.height;
    const float by = std::max(
        std::min(room.x / static_cast<float>(width), (room.y - below) / static_cast<float>(height)),
        px(60) / static_cast<float>(height));
    const ImVec2 size(std::floor(static_cast<float>(width) * by),
                      std::floor(static_cast<float>(height) * by));
    if (size.x < room.x)
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::floor((room.x - size.x) / 2));
    const ImVec2 at = ImGui::GetCursorScreenPos(), end(at.x + size.x, at.y + size.y);
    ImGui::InvisibleButton("##composed", size, view_buttons);
    const bool hovered = ImGui::IsItemHovered(), activated = ImGui::IsItemActivated(),
               let_go = ImGui::IsItemDeactivated();
    ImDrawList* const d = ImGui::GetWindowDrawList();
    d->AddRectFilled(at, end, colour::back);
    if (texture)
        drawn::picture(d, reinterpret_cast<ImTextureID>(texture), at, end);
    else
        words(d, ImVec2(at.x + px(10), at.y + px(10)), colour::amber,
              still ? still_.trouble : scene_->trouble(), size.x - px(20));

    if (texture && !still) {
        if (hovered)
            over_ = composed_view;
        const auto screen = [&](double x, double y) {
            return ImVec2(at.x + static_cast<float>(x) * by, at.y + static_cast<float>(y) * by);
        };
        const ImVec2 left_top = screen(s.left, s.top),
                     right_low = screen(s.left + s.wide, s.top + s.high),
                     middle = screen(s.left + s.wide / 2, s.top + s.high / 2);
        const ImVec2 ball(right_low.x - ball_radius() - px(10),
                          left_top.y + ball_radius() + px(10));
        const bool has_ball = from_ != from::cockpit && size.x > px(260) && size.y > px(140);
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        const bool balled = has_ball && hovered && on_ball(ball, mouse);
        d->PushClipRect(left_top, right_low, true);
        std::vector<ImRect> taken;
        if (has_ball)
            taken.emplace_back(ball.x - ball_radius(), ball.y - ball_radius(),
                               ball.x + ball_radius(), ball.y + ball_radius());
        const ImRect inside(left_top.x + px(4), left_top.y + px(4), right_low.x - px(4),
                            right_low.y - px(4));
        // (No name lies over a ship or a small sun; a world that fills the picture may be under one.)
        const auto hold = [&](const vec3& place, double radius) {
            const auto seen = layout::see(s, place, radius);
            const float r = std::max(static_cast<float>(seen.radius) * by, px(6));
            const ImVec2 c = screen(seen.x, seen.y);
            if (seen.in && r < px(40))
                taken.emplace_back(c.x - r, c.y - r, c.x + r, c.y + r);
        };
        for (const auto& one : composed_items_)
            hold(at_of(one), one.size * drawn_size);
        for (const auto& one : worlds_)
            hold(at_of(one), one.radius);
        for (std::size_t i = 0; i < composed_items_.size(); ++i) {
            const int who = static_cast<int>(i);
            const auto& one = composed_items_[i];
            if (who == 0 && from_ == from::cockpit)
                continue;
            const auto seen = layout::see(s, at_of(one), one.size * drawn_size);
            const bool picked = picked_.contains(who), pointed = who == pointed_;
            const ImU32 ink = picked ? colour::cream : one.wrong ? colour::bad : one.ink;
            if (seen.in) {
                const ImVec2 c = screen(seen.x, seen.y);
                const float r = std::max(static_cast<float>(seen.radius) * by, px(12));
                marks_.push_back({grip::move, who, composed_view, c});
                if (!picked && !pointed)
                    continue;
                d->AddCircle(c, r, faded(colour::cream, picked ? 1.0f : .5f), 0, px(2));
                taken.emplace_back(c.x - r * .8f, c.y - r * .8f, c.x + r * .8f, c.y + r * .8f);
                if (picked) {
                    const float wide = ImGui::CalcTextSize(one.label.c_str()).x;
                    words_clear(d, ImVec2(c.x - wide / 2, c.y + r + px(6)), colour::cream,
                                one.label, inside, taken);
                }
                continue;
            }
            if (who == 0)
                continue;
            // Outside: an arrow at the edge, the way one would turn to see it.
            const vec3 way = at_of(one) - s.eye;
            auto dx = static_cast<float>(layout::dot(way, s.right)),
                 dy = static_cast<float>(-layout::dot(way, s.up));
            if (std::hypot(dx, dy) < 1)
                dy = 1;
            const float k =
                std::min(((right_low.x - left_top.x) / 2 - px(14)) / std::max(std::abs(dx), 1e-3f),
                         ((right_low.y - left_top.y) / 2 - px(14)) / std::max(std::abs(dy), 1e-3f));
            const ImVec2 c(middle.x + dx * k, middle.y + dy * k);
            arrow_head(d, c, dx, dy, ink);
            if (pointed)
                d->AddCircle(c, px(13), faded(colour::cream, .5f), 0, px(2));
            taken.emplace_back(c.x - px(9), c.y - px(9), c.x + px(9), c.y + px(9));
            marks_.push_back({grip::move, who, composed_view, c});
            words_clear(d, ImVec2(c.x + (dx > 0 ? -px(24) : px(14)), c.y - px(8)), ink,
                        (one.wrong ? "! " : "") + std::to_string(who), inside, taken);
        }
        if (has_ball)
            draw_ball(d, ball, s.right, s.up, s.forward, balled);
        d->PopClipRect();
        composed_pointer(hovered, activated, let_go, ball, balled);
    }

    if (!said.empty())
        ImGui::TextWrapped("%s", said.c_str());
    if (!more.empty()) {
        if (one_line)
            ImGui::SameLine(0, px(18));
        ImGui::PushStyleColor(ImGuiCol_Text, colour::dim);
        ImGui::TextWrapped("%s", more.c_str());
        ImGui::PopStyleColor();
    }
    if (still) {
        if (ImGui::Button(tr("encounter.draw_again").c_str()))
            still_again_ = true;
        if (still_.old) {
            ImGui::SameLine();
            ImGui::PushStyleColor(ImGuiCol_Text, colour::amber);
            ImGui::TextUnformatted(tr("encounter.picture_old").c_str());
            ImGui::PopStyleColor();
        }
    }
}

void layout_view::composed_pointer(bool hovered, bool activated, bool let_go, ImVec2 ball,
                                   bool balled) {
    const auto& io = ImGui::GetIO();
    const ImVec2 mouse = io.MousePos;
    int under = -1;
    float nearest = 1e30f;
    if (hovered && !balled && !ships_fixed_)
        for (const auto& one : marks_) {
            if (one.number != composed_view || one.what != grip::move)
                continue;
            const auto& ship = composed_items_[static_cast<std::size_t>(one.who)];
            const auto seen = layout::see(composed_sight_, at_of(ship), ship.size * drawn_size);
            const double by =
                static_cast<double>(ImGui::GetItemRectSize().x) / composed_sight_.width;
            const float reach =
                seen.in ? std::max(static_cast<float>(seen.radius * by) * .8f, hit(10)) : hit(12);
            // (A ship before another is the one meant, however large the one behind is.)
            const float far = std::hypot(mouse.x - one.at.x, mouse.y - one.at.y);
            const float score = far / reach;
            if (score <= 1 && score < nearest)
                nearest = score, under = one.who;
        }
    if (under >= 0) {
        pointing_ = under;
        if (grip_ == grip::none)
            ImGui::SetTooltip("%s", composed_items_[static_cast<std::size_t>(under)].label.c_str());
    } else if (balled && grip_ == grip::none) {
        ImGui::SetTooltip("%s", tr("layout.ball_tip").c_str());
    }
    if (hovered && io.MouseWheel != 0 && !items_.empty()) {
        // (Toward the player's ship.)
        const double farther = 1 / nearer_by(io.MouseWheel);
        if (from_ == from::behind) {
            zoom_ = std::clamp(zoom_ * farther, .3, 200.0);
        } else if (from_ == from::free) {
            const double was = free_.distance;
            free_.distance = std::clamp(was * farther, 300.0, 4e6);
            const vec3 own = at_of(items_.front());
            free_.target = own + (free_.target - own) * (free_.distance / was);
        }
    }
    if (activated) {
        put_nudged();
        pane_ = composed_view;
        moved_ = false;
        by_ = {};
        held_ = under;
        held_add_ = io.KeyShift || io.KeyCtrl;
        from_screen_ = mouse;
        const auto button = pull_of_click();
        grip_ = button == pull::slide  ? grip::slide
                : button == pull::turn ? grip::turn
                : balled               ? grip::ball
                                       : grip::press;
    }
    if (hovered && under >= 0 && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
        centre_on(under);
    if (grip_ == grip::none || pane_ != composed_view)
        return;
    moved_ = moved_ || !near_to(mouse, from_screen_, drag_begins);
    if (moved_) {
        const auto sideways = static_cast<double>(io.MouseDelta.x),
                   downwards = static_cast<double>(io.MouseDelta.y);
        if (grip_ == grip::turn || grip_ == grip::ball) {
            turn_composed(sideways * degrees_a_point, downwards * degrees_a_point);
        } else if (grip_ == grip::slide && from_ == from::free) {
            const double by =
                static_cast<double>(ImGui::GetItemRectSize().x) / composed_sight_.width;
            const double per = free_.distance / (composed_sight_.focal * by);
            free_.target =
                free_.target - free_.right() * (sideways * per) + free_.up() * (downwards * per);
        }
    }
    if (!let_go)
        return;
    if (grip_ == grip::press && !moved_ && !ships_fixed_) {
        if (held_ >= 0) {
            click(held_, held_add_);
            if (!held_add_)
                picked_ = {held_};
        } else if (!held_add_) {
            choose_none();
        }
    } else if (grip_ == grip::ball && !moved_) {
        if (const auto way = ball_end(ball, composed_sight_.right, composed_sight_.up,
                                      composed_sight_.forward, mouse))
            look_from_end(*way);
    }
    cancel();
}

} // namespace starspeed::studio
