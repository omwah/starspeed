// The Systems workspace's chart: the systems of a cluster seen from above, as the game's chart has
// them, and from the side, which shows how high each is. The pointer and the arrow keys choose a
// system and move it.

#include "studio/window/app.h"
#include "studio/window/resource_panel.h"
#include "studio/window/strings.h"
#include "studio/window/system_view.h"

#include <algorithm>
#include <cmath>
#include <imgui.h>
#include <limits>
#include <utility>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

constexpr int farthest = 32767; ///< of a place on the chart

int held_to(double v) {
    return static_cast<int>(std::clamp(std::round(v), -32768.0, static_cast<double>(farthest)));
}

/// A round number of the chart's units for the grid's lines, `about` or more.
double round_step(double about) {
    double step = 1;
    for (int i = 0; step < about; ++i)
        step *= i % 3 == 1 ? 2.5 : 2;
    return step;
}

/// Words with a shadow.
void words(ImDrawList* d, ImVec2 at, ImU32 ink, const std::string& text) {
    d->AddText(ImVec2(at.x + 1, at.y + 1), colour::back, text.c_str());
    d->AddText(at, ink, text.c_str());
}

float apart(ImVec2 a, ImVec2 b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

} // namespace

std::optional<ImVec2> system_view::chart_place(const std::string& name, bool side) const {
    for (const auto& [which, at] : chart_places_)
        if (which.second == side && which.first < places_.size() && game_ &&
            places_[which.first].in(*game_).key() == name)
            return at;
    return std::nullopt;
}

std::vector<std::size_t> system_view::on_chart() const {
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i < places_.size(); ++i)
        if (places_[i].cluster == places_[at_].cluster &&
            (i == at_ || !places_[i].in(*game_).retired))
            out.push_back(i);
    return out;
}

content::star_system system_view::as_moved(std::size_t at) const {
    auto out = places_[at].in(*game_);
    if (moved_ && moved_->system == at) {
        out.x = static_cast<std::int16_t>(moved_->to[0]);
        out.y = static_cast<std::int16_t>(moved_->to[1]);
        out.z = static_cast<std::int16_t>(moved_->to[2]);
    }
    return out;
}

void system_view::put_moved() {
    by_keys_ = false;
    if (!moved_)
        return;
    const auto [system, to] = *moved_;
    const auto& was = places_[system].in(*game_);
    if (to == std::array<int, 3>{was.x, was.y, was.z}) {
        moved_.reset();
        return;
    }
    fit_ = false; // (the chart stays as it is while things are put in their places)
    set(naming(places_[system]), "position", json{to[0], to[1], to[2]});
}

void system_view::put_new(int x, int y) {
    json args{{"name", new_name_}, {"position", {x, y, 0}}};
    if (!new_like_.empty()) {
        args["like"] = new_like_;
        // (As high as the one it looks like, so that it lies among the others.)
        for (const auto& one : places_)
            if (one.in(*game_).key() == new_like_)
                args["position"][2] = one.in(*game_).z;
    }
    const int cluster = places_.empty() ? game_->clusters.begin()->first : places_[at_].cluster;
    if (game_->clusters.size() > 1)
        args["cluster"] = cluster;
    if (!change("system.add", args))
        return;
    adding_ = false;
    add_at_.reset();
    new_name_.clear();
    // (It is the last of its cluster.)
    for (std::size_t i = 0; i < places_.size(); ++i)
        if (places_[i].cluster == cluster &&
            (i + 1 == places_.size() || places_[i + 1].cluster != cluster))
            choose(i);
    owner_.resources().read();
}

void system_view::fit_chart(ImVec2 size, float side_height) {
    std::array<double, 3> low{}, high{};
    bool first = true;
    for (const auto i : on_chart()) {
        const auto one = as_moved(i);
        const std::array<double, 3> at{static_cast<double>(one.x), static_cast<double>(one.y),
                                       static_cast<double>(one.z)};
        for (std::size_t k = 0; k < 3; ++k) {
            low[k] = first ? at[k] : std::min(low[k], at[k]);
            high[k] = first ? at[k] : std::max(high[k], at[k]);
        }
        first = false;
    }
    for (std::size_t k = 0; k < 3; ++k)
        middle_[k] = (low[k] + high[k]) / 2;
    // (With room beside the outermost for their names.)
    scale_ = std::min(std::max(size.x - px(180), px(60)) / std::max(high[0] - low[0], 20.0),
                      std::max(size.y - px(90), px(40)) / std::max(high[1] - low[1], 20.0));
    side_scale_ =
        std::min(scale_, std::max(side_height - px(50), px(20)) / std::max(high[2] - low[2], 10.0));
}

void system_view::chart_panel() {
    ImGui::Begin(panel("chart").c_str(), nullptr, ImGuiWindowFlags_NoScrollWithMouse);
    if (!game_ || places_.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, colour::dim);
        ImGui::TextWrapped("%s", (game_ ? tr("systems.none") : trouble_).c_str());
        ImGui::PopStyleColor();
        ImGui::End();
        return;
    }
    if (ImGui::Button(tr("systems.show_all").c_str()))
        fit_ = true;
    const auto& turn = tr(side_left_ ? "systems.strip_front" : "systems.strip_left");
    same_line_if_fits(button_width(turn.c_str()));
    if (ImGui::Button(turn.c_str()))
        side_left_ = !side_left_;
    usage_hint(adding_ ? tr("systems.place_how").c_str() : tr("systems.chart_hint").c_str());
    const ImVec2 room = ImGui::GetContentRegionAvail();
    const float side = std::max(px(70), room.y * .27f), gap = ImGui::GetStyle().ItemSpacing.y;
    const ImVec2 above(std::max(room.x, px(120)), std::max(room.y - side - gap, px(100)));
    // (Every frame until moved by hand, as the panel finds its size only after a few.)
    if (fit_ && grip_ == grip::none && !by_keys_)
        fit_chart(above, side);
    chart_keys();
    chart_above(above);
    chart_side(ImVec2(above.x, side));
    ImGui::End();
}

/// The arrow keys: the nearest system that way, or with Shift the one shown moved that way, which
/// is one change once Shift is let go.
void system_view::chart_keys() {
    const auto& io = ImGui::GetIO();
    const bool here = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) && !io.WantTextInput &&
                      grip_ == grip::none;
    if (here && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        adding_ = false;
        by_keys_ = false;
        moved_.reset();
    }
    if (by_keys_ && (!here || !io.KeyShift)) {
        put_moved();
        return;
    }
    if (!here || io.KeyCtrl || io.KeyAlt)
        return;
    const int across = (ImGui::IsKeyPressed(ImGuiKey_RightArrow) ? 1 : 0) -
                       (ImGui::IsKeyPressed(ImGuiKey_LeftArrow) ? 1 : 0);
    const int down = (ImGui::IsKeyPressed(ImGuiKey_DownArrow) ? 1 : 0) -
                     (ImGui::IsKeyPressed(ImGuiKey_UpArrow) ? 1 : 0);
    const int up = (ImGui::IsKeyPressed(ImGuiKey_PageUp) ? 1 : 0) -
                   (ImGui::IsKeyPressed(ImGuiKey_PageDown) ? 1 : 0);
    if (adding_) {
        if (across != 0 || down != 0) {
            const auto& from = places_[at_].in(*game_);
            const auto at = add_at_.value_or(std::array<int, 3>{from.x, from.y, 0});
            const int step = io.KeyShift ? 1 : 5;
            add_at_ = {held_to(at[0] + across * step), held_to(at[1] + down * step), 0};
        }
        if (add_at_ && (ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
                        ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false)))
            put_new((*add_at_)[0], (*add_at_)[1]);
        return;
    }
    if (across == 0 && down == 0 && up == 0)
        return;
    if (io.KeyShift) {
        const auto from = as_moved(at_);
        by_keys_ = true;
        moved_ =
            moving{at_, {held_to(from.x + across), held_to(from.y + down), held_to(from.z + up)}};
        return;
    }
    const auto& from = places_[at_].in(*game_);
    std::size_t best = at_;
    double nearest = std::numeric_limits<double>::max();
    for (const auto i : on_chart()) {
        const auto& to = places_[i].in(*game_);
        const double along = (to.x - from.x) * across + (to.y - from.y) * down;
        const double beside = std::abs((to.x - from.x) * down) + std::abs((to.y - from.y) * across);
        // (One that lies more to the side than ahead is reached by the other keys.)
        if (i == at_ || along <= 0 || beside > along * 1.6)
            continue;
        if (along + 2 * beside < nearest) {
            nearest = along + 2 * beside;
            best = i;
        }
    }
    choose(best);
}

void system_view::chart_above(ImVec2 size) {
    const ImVec2 at = ImGui::GetCursorScreenPos(), end(at.x + size.x, at.y + size.y);
    ImGui::InvisibleButton("##above", size,
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight |
                               ImGuiButtonFlags_MouseButtonMiddle);
    const bool hovered = ImGui::IsItemHovered(), pressed = ImGui::IsItemActivated(),
               let_go = ImGui::IsItemDeactivated();
    const ImGuiIO& io = ImGui::GetIO();
    const ImVec2 mouse = io.MousePos, centre(at.x + size.x / 2, at.y + size.y / 2);
    const auto screen = [&](double x, double y) {
        return ImVec2(centre.x + static_cast<float>((x - middle_[0]) * scale_),
                      centre.y + static_cast<float>((y - middle_[1]) * scale_));
    };
    std::erase_if(chart_places_, [](const auto& one) { return !one.first.second; });

    ImDrawList* const d = ImGui::GetWindowDrawList();
    d->AddRectFilled(at, end, colour::back, px(4));
    d->PushClipRect(at, end, true);
    const double step = round_step(px(70) / scale_);
    for (double x = std::ceil((middle_[0] - size.x / 2 / scale_) / step) * step;
         screen(x, 0).x < end.x; x += step)
        d->AddLine(ImVec2(screen(x, 0).x, at.y), ImVec2(screen(x, 0).x, end.y),
                   faded(colour::line, .5f));
    for (double y = std::ceil((middle_[1] - size.y / 2 / scale_) / step) * step;
         screen(0, y).y < end.y; y += step)
        d->AddLine(ImVec2(at.x, screen(0, y).y), ImVec2(end.x, screen(0, y).y),
                   faded(colour::line, .5f));
    words(d, ImVec2(at.x + px(8), at.y + px(6)), colour::faint,
          tr("systems.above", {std::to_string(static_cast<long long>(step))}));

    // The journeys: all of them faintly, and those from the system shown with their legs.
    const auto here = on_chart();
    for (const auto i : here)
        for (const auto j : here) {
            const auto a = as_moved(i), b = as_moved(j);
            if (j > i && i != at_ && j != at_ && !a.retired && !b.retired)
                d->AddLine(screen(a.x, a.y), screen(b.x, b.y), faded(colour::line, .8f));
        }
    const auto from = as_moved(at_);
    for (const auto j : here) {
        const auto to = as_moved(j);
        if (j == at_ || from.retired)
            continue;
        d->AddLine(screen(from.x, from.y), screen(to.x, to.y), faded(colour::teal, .6f), px(1.5f));
    }
    for (const auto j : here) {
        const auto to = as_moved(j);
        if (j == at_ || from.retired)
            continue;
        const int legs = journey_legs_between(*game_, places_[at_].cluster, from, to);
        const auto was = journey_legs_between(*game_, places_[at_].cluster, places_[at_].in(*game_),
                                              places_[j].in(*game_));
        const std::string text = std::to_string(legs);
        const ImVec2 a = screen(from.x, from.y), b = screen(to.x, to.y),
                     wide = ImGui::CalcTextSize(text.c_str());
        // (Nearer the far end, where the lines have parted.)
        const ImVec2 m(a.x + (b.x - a.x) * .62f, a.y + (b.y - a.y) * .62f);
        d->AddRectFilled(ImVec2(m.x - wide.x / 2 - px(5), m.y - wide.y / 2 - px(1)),
                         ImVec2(m.x + wide.x / 2 + px(5), m.y + wide.y / 2 + px(1)),
                         legs == was ? colour::teal_dark : colour::amber, px(6));
        d->AddText(ImVec2(m.x - wide.x / 2, m.y - wide.y / 2),
                   legs == was ? colour::cream : colour::back, text.c_str());
    }

    std::optional<std::size_t> under;
    float nearest = hit(14);
    for (const auto i : here) {
        const auto one = as_moved(i);
        const ImVec2 c = screen(one.x, one.y);
        chart_places_[{i, false}] = c;
        if (const float away = apart(mouse, c); hovered && away <= nearest) {
            nearest = away;
            under = i;
        }
        const ImU32 ink = holder_ink(one.species);
        const float r = px(one.trailer[5] == 2 ? 8.0f : one.trailer[5] == 1 ? 6.0f : 5.0f);
        if (one.retired || one.species == 0)
            d->AddCircle(c, r, one.retired ? colour::faint : ink, 0, px(2));
        else
            d->AddCircleFilled(c, r, ink);
        if (i == at_)
            d->AddCircle(c, r + px(5), colour::cream, 0, px(1.5f));
        std::string name = one.name;
        if (moved_ && moved_->system == i)
            name += "   " + std::to_string(one.x) + ", " + std::to_string(one.y) + ", " +
                    std::to_string(one.z);
        words(d,
              ImVec2(c.x + r + px(i == at_ ? 11.0f : 7.0f), c.y - ImGui::GetTextLineHeight() / 2),
              i == at_ ? colour::cream : colour::text, name);
    }

    // The place a new system is to have.
    if (adding_) {
        if (hovered && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0))
            add_at_ = {held_to(middle_[0] + (mouse.x - centre.x) / scale_),
                       held_to(middle_[1] + (mouse.y - centre.y) / scale_), 0};
        if (add_at_) {
            const ImVec2 c = screen((*add_at_)[0], (*add_at_)[1]);
            d->AddCircle(c, px(8), colour::amber, 0, px(2));
            words(d, ImVec2(c.x + px(14), c.y - ImGui::GetTextLineHeight() / 2), colour::amber,
                  new_name_ + "   " + std::to_string((*add_at_)[0]) + ", " +
                      std::to_string((*add_at_)[1]));
        }
    }
    d->PopClipRect();

    // ---- the pointer ----
    if (hovered && io.MouseWheel != 0) {
        // (What is under the pointer stays there.)
        const double was = scale_;
        scale_ =
            std::clamp(scale_ * std::pow(1.2, static_cast<double>(io.MouseWheel)), 1e-3, 200.0);
        side_scale_ *= scale_ / was;
        middle_[0] += (mouse.x - centre.x) * (1 / was - 1 / scale_);
        middle_[1] += (mouse.y - centre.y) * (1 / was - 1 / scale_);
        fit_ = false;
    }
    if (pressed && by_keys_) {
        // (What the keys move is put there first: the pointer takes hold of something else.)
        put_moved();
        if (!game_)
            return;
    }
    if (pressed && grip_ == grip::none) {
        pressed_at_ = mouse;
        if (!ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            grip_ = grip::pan;
        } else if (adding_) {
            put_new(held_to(middle_[0] + (mouse.x - centre.x) / scale_),
                    held_to(middle_[1] + (mouse.y - centre.y) / scale_));
            return;
        } else if (under) {
            grip_ = grip::press;
            held_ = *under;
            const auto& one = places_[held_].in(*game_);
            held_from_ = {one.x, one.y, one.z};
        }
    }
    if (grip_ == grip::press && apart(mouse, pressed_at_) > px(4))
        grip_ = grip::move;
    if (grip_ == grip::pan) {
        fit_ = false;
        middle_[0] -= io.MouseDelta.x / scale_;
        middle_[1] -= io.MouseDelta.y / scale_;
    } else if (grip_ == grip::move) {
        moved_ =
            moving{held_,
                   {held_to(held_from_[0] + (mouse.x - pressed_at_.x) / scale_),
                    held_to(held_from_[1] + (mouse.y - pressed_at_.y) / scale_), held_from_[2]}};
        choose(held_);
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            moved_.reset();
            grip_ = grip::none;
        }
    }
    if (let_go && (grip_ == grip::press || grip_ == grip::move || grip_ == grip::pan)) {
        const auto was = std::exchange(grip_, grip::none);
        if (was == grip::press)
            choose(held_);
        else if (was == grip::move)
            put_moved();
    }
}

/// From the front, across as above, or from the left, down as above; and up. A system is dragged up
/// and down here.
void system_view::chart_side(ImVec2 size) {
    const ImVec2 at = ImGui::GetCursorScreenPos(), end(at.x + size.x, at.y + size.y);
    ImGui::InvisibleButton("##side", size);
    const bool hovered = ImGui::IsItemHovered(), pressed = ImGui::IsItemActivated(),
               let_go = ImGui::IsItemDeactivated();
    const ImVec2 mouse = ImGui::GetIO().MousePos, centre(at.x + size.x / 2, at.y + size.y / 2);
    const auto screen = [&](double along, double z) {
        return ImVec2(centre.x + static_cast<float>((along - middle_[side_left_ ? 1 : 0]) * scale_),
                      centre.y - static_cast<float>((z - middle_[2]) * side_scale_));
    };
    std::erase_if(chart_places_, [](const auto& one) { return one.first.second; });
    ImDrawList* const d = ImGui::GetWindowDrawList();
    d->AddRectFilled(at, end, colour::back, px(4));
    d->PushClipRect(at, end, true);
    const float level = screen(0, 0).y;
    d->AddLine(ImVec2(at.x, level), ImVec2(end.x, level), colour::line);
    words(d, ImVec2(at.x + px(8), at.y + px(4)), colour::faint,
          tr(side_left_ ? "systems.side_left" : "systems.side"));

    std::optional<std::size_t> under;
    float nearest = hit(14);
    for (const auto i : on_chart()) {
        const auto one = as_moved(i);
        const ImVec2 c = screen(side_left_ ? one.y : one.x, one.z);
        chart_places_[{i, true}] = c;
        if (const float away = apart(mouse, c); hovered && away <= nearest) {
            nearest = away;
            under = i;
        }
        const ImU32 ink = one.retired ? colour::faint : holder_ink(one.species);
        d->AddLine(ImVec2(c.x, level), c, faded(ink, .5f));
        d->AddCircleFilled(c, px(4), ink);
        if (i == at_)
            d->AddCircle(c, px(8), colour::cream, 0, px(1.5f));
        // (The names are above: here only that of the one shown, and each one's height.)
        words(d, ImVec2(c.x + px(i == at_ ? 14.0f : 10.0f), c.y - ImGui::GetTextLineHeight() / 2),
              i == at_ ? colour::cream : colour::dim,
              i == at_ ? one.name + "  " + std::to_string(one.z) : std::to_string(one.z));
    }
    d->PopClipRect();
    if (hovered && grip_ == grip::none)
        ImGui::SetTooltip("%s", under ? places_[*under].in(*game_).name.c_str()
                                      : tr("systems.side_tip").c_str());
    if (pressed && by_keys_) {
        put_moved();
        if (!game_)
            return;
    }
    if (pressed && under && grip_ == grip::none && !adding_) {
        grip_ = grip::height;
        pressed_at_ = mouse;
        held_ = *under;
        const auto& one = places_[held_].in(*game_);
        held_from_ = {one.x, one.y, one.z};
    }
    if (grip_ != grip::height)
        return;
    if (moved_ || std::abs(mouse.y - pressed_at_.y) > px(4)) {
        moved_ = moving{held_,
                        {held_from_[0], held_from_[1],
                         held_to(held_from_[2] - (mouse.y - pressed_at_.y) / side_scale_)}};
        choose(held_);
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        moved_.reset();
        grip_ = grip::none;
    } else if (let_go) {
        grip_ = grip::none;
        choose(held_);
        put_moved();
    }
}

} // namespace starspeed::studio
