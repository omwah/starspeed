#include "studio/window/particle_view.h"

#include "games/wide/supply/lighting_json.h"
#include "studio/core/json_edit.h"
#include "studio/window/app.h"
#include "studio/window/fields.h"
#include "studio/window/resource_panel.h"
#include "studio/window/strings.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace starspeed::studio {

namespace {

/// The pictures are worked out this wide, whatever they are shown at: a slow machine draws them
/// too. And every so many ticks (35 times a second).
constexpr int picture_wide = 288, small_wide = 72, ticks_between = 2;

void dim(const std::string& words) {
    ImGui::PushStyleColor(ImGuiCol_Text, colour::dim);
    ImGui::TextWrapped("%s", words.c_str());
    ImGui::PopStyleColor();
}

} // namespace

particle_view::particle_view(app& owner, studio_session& on, SDL_Renderer* renderer)
    : app_(owner), on_(on), renderer_(renderer) {}

particle_view::~particle_view() {
    for (auto& [key, one] : drawn_)
        SDL_DestroyTexture(one.held);
}

const games::supply::particle_effects& particle_view::kinds() {
    if (!read_) {
        read_ = true;
        kinds_.clear();
        if (auto now = particles_of(on_.pack))
            kinds_ = std::move(*now);
        else
            app_.tell(now.error().message);
    }
    return kinds_;
}

bool particle_view::any_steady() {
    return !first_steady(kinds(), false).empty();
}

ImU32 particle_view::ink(const std::string& name) {
    const auto found = kinds().find(name);
    if (found == kinds().end() || found->second.colours.empty())
        return colour::faint;
    const auto& c = found->second.colours.front();
    return IM_COL32(c[0], c[1], c[2], 255);
}

void particle_view::draw(const std::string& key, const games::supply::particle_effect& kind,
                         ImVec2 size) {
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::Dummy(size);
    if (!ImGui::IsItemVisible())
        return;
    const int wide = size.x > px(small_wide) * 1.5f ? picture_wide : small_wide * 2;
    const int tall = std::max(1, static_cast<int>(static_cast<float>(wide) * size.y / size.x));
    auto& one = drawn_[key + "\n" + std::to_string(wide) + "x" + std::to_string(tall)];
    if (!one.show || !(one.of == kind)) {
        one.of = kind;
        one.show = std::make_unique<particle_show>(kind);
        one.at = -1;
    }
    if (!one.held) {
        one.held = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING,
                                     wide, tall);
        if (!one.held)
            return;
    }
    // (Begun a while on, so that the first picture has particles in it.)
    const auto now = static_cast<std::int64_t>((ImGui::GetTime() + 20) * ticks_a_second) /
                     ticks_between * ticks_between;
    if (now != one.at) {
        const auto picture = one.show->picture(now, wide, tall);
        SDL_UpdateTexture(one.held, nullptr, picture.pixels.data(), wide * 4);
        one.at = now;
    }
    ImGui::GetWindowDrawList()->AddImage(reinterpret_cast<ImTextureID>(one.held), at,
                                         ImVec2(at.x + size.x, at.y + size.y));
}

void particle_view::moving(const std::string& name, ImVec2 size) {
    if (const auto found = kinds().find(name); found != kinds().end())
        draw(name, found->second, size);
}

bool particle_view::choice(const char* label, std::string& effect) {
    const std::string was = effect;
    ImGui::PushID(label);
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::dim), "%s", label);
    const float words = ImGui::CalcTextSize(label).x + ImGui::GetStyle().ItemSpacing.x;
    ImGui::SameLine(std::max(words, std::min(px(150), ImGui::GetContentRegionAvail().x * .5f)));
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##kind", effect.c_str(), ImGuiComboFlags_HeightLarge)) {
        const ImVec2 size = px(static_cast<float>(small_wide), static_cast<float>(small_wide) / 2);
        for (const auto& [name, kind] : kinds()) {
            if (kind.rate <= 0)
                continue; // (it leaves in bursts only)
            ImGui::PushID(name.c_str());
            const ImVec2 at = ImGui::GetCursorPos();
            if (ImGui::Selectable("##it", name == effect, 0, ImVec2(0, size.y)))
                effect = name;
            ImGui::SetCursorPos(at);
            draw(name, kind, size);
            ImGui::SameLine();
            ImGui::SetCursorPosY(at.y + (size.y - ImGui::GetTextLineHeight()) / 2);
            ImGui::TextUnformatted(name.c_str());
            ImGui::SetCursorPosY(at.y + size.y + ImGui::GetStyle().ItemSpacing.y);
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    if (const auto let_go = app_.resources().dropped_here("particle"))
        effect = let_go->name;
    ImGui::PopID();
    return effect != was;
}

std::optional<std::string> particle_view::make(const std::string& name, const std::string& like) {
    // (Another number after it, where the name is taken.)
    const std::string plain = plain_particles(name);
    std::string made = plain;
    for (int n = 2; kinds().contains(made); ++n) {
        const auto number = "_" + std::to_string(n);
        made = plain.substr(0, 24 - number.size()) + number;
    }
    json args{{"name", made}, {"values", json::object()}};
    if (!like.empty())
        args["like"] = like;
    if (!app_.run("particle.set", args))
        return std::nullopt;
    app_.particles_changed();
    return made;
}

void particle_view::first_kind() {
    dim(tr("particles.none"));
    if (ImGui::Button(tr("particles.make_first").c_str()))
        static_cast<void>(make("steam", {}));
}

void particle_view::change(const std::string& name, const json& values) {
    if (app_.run("particle.set", {{"name", name}, {"values", values}}))
        app_.particles_changed();
}

std::optional<std::string> particle_view::editor(const std::string& name) {
    using shape = games::supply::particle_effect::shape;
    const auto found = kinds().find(name);
    if (found == kinds().end())
        return std::nullopt;
    const auto kind = found->second; // (a change reads them again)
    ImGui::PushID(name.c_str());

    // The picture, with what the sliders stand at while one is held.
    auto shown = kind;
    if (live_of_ == name && !live_.empty())
        if (const auto text = on_.pack.read(particles_file); text && *text)
            if (auto written = json_at(**text, place_part(name))) {
                for (const auto& [key, value] : live_.items())
                    if (value.is_null())
                        written->erase(key);
                    else
                        (*written)[key] = value;
                // (What the game would refuse is shown as it was.)
                if (const auto read = games::supply::read_particles_json(
                        json{{name, *written}}.dump(), particles_file))
                    shown = read->at(name);
            }
    const float room = ImGui::GetContentRegionAvail().x;
    draw(name + "\nlive", shown, ImVec2(room, std::floor(room * 9 / 16)));

    json values = json::object(), live = json::object();
    const auto label = [](const char* key) { return tr(std::string("particles.") + key); };
    // One number (where `gone` says so, less than `least` takes it away), or two.
    const auto number = [&](const char* key, json value, int count, float low, float high,
                            bool finer, bool gone = false, double least = 1e-9) {
        json now;
        const auto held = [&](const json& v) {
            return gone && std::abs(v.get<double>()) < least ? json() : v;
        };
        if (number_slider(label(key).c_str(), value, count, low, high, finer, &now))
            values[key] = held(value);
        if (!now.is_null())
            live[key] = held(now);
    };

    std::string form = kind.form == shape::dot      ? "dot"
                       : kind.form == shape::streak ? "streak"
                                                    : "puff";
    for (const char* one : {"dot", "streak", "puff"}) {
        const auto words = label((std::string("shape.") + one).c_str());
        if (std::string_view(one) != "dot")
            same_line_if_fits(check_width(words.c_str()));
        if (ImGui::RadioButton(words.c_str(), form == one) && form != one)
            values["shape"] = one;
    }

    // The colours, from the first it has to the last.
    json colours = json::array();
    for (const auto& c : kind.colours)
        colours.push_back({c[0], c[1], c[2]});
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::dim), "%s", label("colours").c_str());
    for (std::size_t i = 0; i < colours.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        same_line_if_fits(ImGui::GetFrameHeight());
        static ImVec4 held;
        static ImGuiID held_id = 0;
        const ImGuiID id = ImGui::GetID("colour");
        const auto& c = kind.colours[i];
        ImVec4 ink(static_cast<float>(c[0]) / 255, static_cast<float>(c[1]) / 255,
                   static_cast<float>(c[2]) / 255, 1);
        if (ImGui::ColorButton("##colour", held_id == id ? held : ink)) {
            held = ink;
            held_id = id;
            ImGui::OpenPopup("choose");
        }
        if (ImGui::BeginPopup("choose")) {
            ImGui::ColorPicker3("##picker", &held.x, ImGuiColorEditFlags_NoSidePreview);
            const auto part = [](float v) { return static_cast<int>(std::lround(v * 255)); };
            const json now{part(held.x), part(held.y), part(held.z)};
            json all = colours;
            all[i] = now;
            live["colours"] = all;
            if (colours.size() > 1 && ImGui::Button(label("colour_remove").c_str())) {
                all.erase(i);
                values["colours"] = all;
                held_id = 0;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        } else if (held_id == id) {
            // (Written once, as it is left.)
            const auto part = [](float v) { return static_cast<int>(std::lround(v * 255)); };
            const json now{part(held.x), part(held.y), part(held.z)};
            if (now != colours[i]) {
                values["colours"] = colours;
                values["colours"][i] = now;
            }
            held_id = 0;
        }
        ImGui::PopID();
    }
    if (colours.size() < 6) {
        same_line_if_fits(button_width("+"));
        if (ImGui::Button("+")) {
            values["colours"] = colours;
            values["colours"].push_back(colours.back());
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", label("colour_add").c_str());
    }

    number("size", {rounded(kind.size[0]), rounded(kind.size[1])}, 2, .1f, 1000, true);
    if (kind.form == shape::streak)
        number("length", rounded(kind.length), 1, 0, 10000, true);
    number("life", rounded(kind.life), 1, .05f, 8, true);
    {
        const json before{rounded(kind.speed[0]), rounded(kind.speed[1])};
        const auto in_order = [&](json two) {
            // (The one not moved gives way.)
            if (two[0].get<double>() > two[1].get<double>())
                two[two[0] == before[0] ? 0 : 1] = two[two[0] == before[0] ? 1 : 0];
            return two;
        };
        json speed = before, now;
        if (number_slider(label("speed").c_str(), speed, 2, 0, 100000, true, &now))
            values["speed"] = in_order(speed);
        if (!now.is_null())
            live["speed"] = in_order(now);
    }
    number("spread", rounded(kind.spread), 1, 0, 180, false);

    bool steady = kind.rate > 0;
    ImGui::BeginDisabled(steady && kind.burst == 0); // (they must leave some way)
    if (ImGui::Checkbox(label("steady").c_str(), &steady)) {
        values["rate"] = steady ? json(16) : json();
        if (!steady && kind.gusts > 0)
            values["gusts"] = nullptr;
    }
    ImGui::EndDisabled();
    if (kind.rate > 0) {
        // (No more at once than an emitter may have.)
        number("rate", rounded(kind.rate), 1, .1f, static_cast<float>(most_rate(kind.life)), true);
        number("gusts", rounded(kind.gusts), 1, 0, 20, false, true, .1);
    }
    bool bursts = kind.burst > 0;
    ImGui::BeginDisabled(bursts && kind.rate <= 0);
    if (ImGui::Checkbox(label("bursts").c_str(), &bursts))
        values["burst"] = bursts ? json(20) : json();
    ImGui::EndDisabled();
    const auto whole = [&](const char* key, int value, int low, int high) {
        json now = value, held;
        if (slider(label(key).c_str(), now, low, high, false, &held))
            values[key] = now;
        if (!held.is_null())
            live[key] = held;
    };
    if (kind.burst > 0)
        whole("burst", kind.burst, 1, games::supply::most_of_an_emitter);
    whole("strength", kind.strength, 1, 100);
    for (const std::size_t end : {std::size_t{0}, std::size_t{1}}) {
        json now = kind.fade[end], held;
        const auto both = [&](const json& part) {
            json two{kind.fade[0], kind.fade[1]};
            two[end] = part;
            return two;
        };
        if (slider(label(end == 0 ? "comes_up" : "thins_out").c_str(), now, 0,
                   100 - kind.fade[1 - end], false, &held))
            values["fade"] = both(now);
        if (!held.is_null())
            live["fade"] = both(held);
    }
    ImGui::Dummy(px(0, 4));
    ImGui::SetNextItemOpen(kind.in_air(), ImGuiCond_Once);
    if (ImGui::CollapsingHeader(label("air").c_str())) {
        dim(label("air_note"));
        number("fall", rounded(kind.fall), 1, -2000, 2000, true, true);
        number("drag", rounded(kind.drag), 1, 0, 20, true, true);
        number("sway", rounded(kind.sway), 1, 0, 1000, true, true);
    }

    std::optional<std::string> copy;
    ImGui::Dummy(px(0, 4));
    const bool wants_copy = ImGui::Button(label("copy").c_str());
    ImGui::PopID();
    if (!live.empty()) {
        live_of_ = name;
        live_ = live;
    } else if (live_of_ == name) {
        live_of_.clear();
        live_.clear();
    }
    if (!values.empty())
        change(name, values);
    else if (wants_copy)
        copy = make(name, name);
    return copy;
}

} // namespace starspeed::studio
