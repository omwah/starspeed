#include "studio/window/encounter_view.h"

#include "studio/window/app.h"
#include "studio/window/strings.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <iterator>
#include <numbers>
#include <system_error>

namespace starspeed::studio {

namespace fs = std::filesystem;
using json = nlohmann::ordered_json;

namespace {

constexpr int farthest = 1000000; ///< the game's own limit of a place
constexpr int turn = 65536;

std::string utf8(const fs::path& path) {
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

void dim(const std::string& words) {
    ImGui::PushStyleColor(ImGuiCol_Text, colour::dim);
    ImGui::TextWrapped("%s", words.c_str());
    ImGui::PopStyleColor();
}

void coloured(ImU32 ink, const std::string& words) {
    ImGui::PushStyleColor(ImGuiCol_Text, ink);
    ImGui::TextWrapped("%s", words.c_str());
    ImGui::PopStyleColor();
}

void heading(const std::string& words) {
    ImGui::Dummy(ImVec2(0, 4));
    ImGui::SeparatorText(words.c_str());
}

/// One colour for each enemy species, in the order the pack lists them.
ImU32 species_colour(const json& options, const std::string& name) {
    constexpr ImU32 inks[] = {colour::craft, colour::effect, colour::sound, colour::words,
                              colour::camera};
    std::size_t at = 0;
    for (const auto& one : options.value("species", json::array())) {
        if (one["kinds"].empty())
            continue;
        if (one["species"] == name)
            return inks[at % std::size(inks)];
        ++at;
    }
    return colour::bad;
}

double radians(int angle) {
    return angle * 2 * std::numbers::pi / turn;
}

int degrees_of(int angle) {
    const int out = static_cast<int>(std::lround(angle * 360.0 / turn)) % 360;
    return out < 0 ? out + 360 : out;
}

int angle_of(int degrees) {
    return static_cast<int>(std::lround(degrees * static_cast<double>(turn) / 360));
}

/// A combo of `choices`, shown as they are; true where `value` changes.
bool combo(const char* label, std::string& value, const std::vector<std::string>& choices,
           const std::string& none = {}) {
    bool changed = false;
    if (ImGui::BeginCombo(label, value.empty() ? none.c_str() : value.c_str())) {
        for (const auto& one : choices)
            if (ImGui::Selectable(((one.empty() ? none : one) + "##" + one).c_str(), one == value) &&
                one != value) {
                value = one;
                changed = true;
            }
        ImGui::EndCombo();
    }
    return changed;
}

/// A whole number edited in place (`held` keeps it while it is typed or dragged); true where the
/// field is left changed, with the number in `value`.
bool number(const char* label, int& value, json& held, int low, int high, float speed = 1) {
    const std::string id = std::to_string(ImGui::GetID(label));
    int shown = held.is_object() && held.value("id", std::string()) == id
                    ? held.value("value", value)
                    : value;
    ImGui::DragInt(label, &shown, speed, low, high, "%d", ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::IsItemActive())
        held = json{{"id", id}, {"value", shown}};
    if (!ImGui::IsItemDeactivatedAfterEdit())
        return false;
    held = json();
    const bool changed = shown != value;
    value = shown;
    return changed;
}

} // namespace

encounter_view::encounter_view(app& owner, studio_session& on, SDL_Renderer* renderer)
    : owner_(owner), on_(on), renderer_(renderer) {}

encounter_view::~encounter_view() {
    SDL_DestroyTexture(picture_);
}

void encounter_view::open(const std::string& name) {
    if (const auto made = owner_.run("encounter.options", json::object(), false))
        options_ = *made;
    names_.clear();
    if (const auto list = owner_.run("pack.list", {{"kind", "encounters"}}, false))
        for (const auto& one : list->value("encounters", json::array()))
            names_.push_back(one.get<std::string>());
    std::string wanted = !name.empty() ? name : name_;
    if (std::ranges::find(names_, wanted) == names_.end() && name.empty())
        wanted = names_.empty() ? std::string() : names_.front();
    if (wanted != name_) {
        name_ = wanted;
        chosen_ = the_encounter;
        fit_ = true;
        draw_picture_ = true;
        tried_.clear();
        seen_ = 0;
        SDL_DestroyTexture(picture_);
        picture_ = nullptr;
    }
    read();
}

void encounter_view::select(const std::string& what) {
    chosen_ = the_encounter;
    if (what == "player")
        chosen_ = the_player;
    else if (what.starts_with("ship:")) {
        const int number = std::atoi(what.c_str() + 5);
        if (number >= 1 && static_cast<std::size_t>(number) <= ships())
            chosen_ = number;
    }
}

void encounter_view::read() {
    info_ = json();
    doc_ = json::object();
    why_ = json();
    trouble_.clear();
    edited_ = json();
    drag_ = drag::none;
    editable_ = false;
    picture_old_ = picture_ != nullptr;
    if (name_.empty())
        return;
    const auto made = owner_.run("encounter.show", {{"name", name_}}, false);
    if (!made) {
        trouble_ = owner_.hint();
        return;
    }
    info_ = *made;
    doc_ = info_["encounter"];
    editable_ = info_["editable"].get<bool>();
    if (chosen_ > 0 && static_cast<std::size_t>(chosen_) > ships())
        chosen_ = the_encounter;
    ask_why();
}

void encounter_view::ask_why() {
    why_ = json();
    if (info_.is_null())
        return;
    json values = json::object();
    for (const auto& [name, value] : tried_)
        values[name] = value;
    if (const auto made = owner_.run(
            "encounter.why", {{"name", name_}, {"values", values}, {"seen", seen_}}, false))
        why_ = *made;
}

bool encounter_view::change(const std::string& command, json args) {
    const bool done = owner_.run(command, args).has_value();
    if (done)
        owner_.room_changed();
    const auto said = owner_.hint();
    read();
    if (!done)
        owner_.tell(said);
    return done;
}

void encounter_view::set(const char* key, json value) {
    change("encounter.set", {{"name", name_}, {"values", {{key, std::move(value)}}}});
}

void encounter_view::set_player(const char* key, json value) {
    set("player", json{{key, std::move(value)}});
}

std::size_t encounter_view::ships() const {
    return doc_.contains("ships") ? doc_["ships"].size() : 0;
}

std::array<int, 3> encounter_view::place_of(int who) const {
    if (drag_ == drag::move && who == chosen_)
        return drag_at_;
    const json* stand = nullptr;
    if (who == the_player) {
        if (doc_.contains("player"))
            stand = &doc_["player"];
    } else {
        stand = &doc_["ships"][static_cast<std::size_t>(who - 1)];
    }
    std::array<int, 3> at{};
    if (stand && stand->contains("place"))
        for (std::size_t i = 0; i < 3; ++i)
            at[i] = (*stand)["place"][i].get<int>();
    return at;
}

long long encounter_view::size_of(const json& ship) const {
    for (const auto& one : options_.value("species", json::array()))
        if (one["species"] == ship.value("species", std::string()))
            for (const auto& kind : one["kinds"])
                if (kind["kind"] == ship.value("kind", std::string()))
                    return kind["size"].get<long long>();
    return 0;
}

/// Whether the checker says something is wrong of ship `who`.
bool encounter_view::wrong(int who) const {
    const std::string place = "'ships', entry " + std::to_string(who);
    for (const auto& one : info_.value("problems", json::array()))
        if (one["place"] == place && !one["warning"].get<bool>())
            return true;
    return false;
}

void encounter_view::fit() {
    std::array<int, 3> low = place_of(the_player), high = low;
    for (std::size_t i = 1; i <= ships(); ++i) {
        const auto at = place_of(static_cast<int>(i));
        for (std::size_t k = 0; k < 3; ++k) {
            low[k] = std::min(low[k], at[k]);
            high[k] = std::max(high[k], at[k]);
        }
    }
    for (std::size_t k = 0; k < 3; ++k)
        middle_[k] = static_cast<float>(low[k] + high[k]) / 2;
}

void encounter_view::add_ship(int x, int y) {
    // (The kind of the ship last placed, else the first that can be.)
    std::string species, kind;
    if (ships() > 0) {
        species = doc_["ships"].back().value("species", std::string());
        kind = doc_["ships"].back().value("kind", std::string());
    } else {
        for (const auto& one : options_.value("species", json::array()))
            if (!one["kinds"].empty()) {
                species = one["species"].get<std::string>();
                kind = one["kinds"][0]["kind"].get<std::string>();
                break;
            }
    }
    if (species.empty()) {
        owner_.tell(tr("encounter.no_species"));
        return;
    }
    if (change("encounter.add_ship", {{"name", name_},
                                      {"species", species},
                                      {"kind", kind},
                                      {"place", {x, y, 0}},
                                      {"heading", turn / 2}}))
        chosen_ = static_cast<int>(ships());
}

void encounter_view::try_it() {
    if (name_.empty())
        return;
    if (on_.pack.unsaved()) {
        owner_.tell(tr("encounter.save_first"));
        return;
    }
    const auto data = utf8(on_.pack.dir());
    const auto game = utf8(on_.game);
    const std::vector<const char*> args{game.c_str(), "--data", data.c_str(), "--encounter",
                                        name_.c_str(), nullptr};
    if (SDL_Process* const run_it = SDL_CreateProcess(args.data(), false)) {
        SDL_DestroyProcess(run_it); // (it goes on by itself)
        owner_.say(tr("encounter.game_started", {name_}));
    } else {
        owner_.tell(tr("hint.game_not_started", {SDL_GetError()}));
    }
}

void encounter_view::arrange(ImGuiID space, ImVec2 size) {
    ImGuiID middle = space;
    const ImGuiID left =
        ImGui::DockBuilderSplitNode(middle, ImGuiDir_Left, 232 / size.x, nullptr, &middle);
    const ImGuiID right =
        ImGui::DockBuilderSplitNode(middle, ImGuiDir_Right, 380 / (size.x - 232), nullptr, &middle);
    ImGuiID bottom = ImGui::DockBuilderSplitNode(middle, ImGuiDir_Down, .38f, nullptr, &middle);
    const ImGuiID picture =
        ImGui::DockBuilderSplitNode(bottom, ImGuiDir_Left, .48f, nullptr, &bottom);
    ImGui::DockBuilderDockWindow(panel("encounters").c_str(), left);
    ImGui::DockBuilderDockWindow(panel("map").c_str(), middle);
    ImGui::DockBuilderDockWindow(panel("wheelhouse").c_str(), picture);
    ImGui::DockBuilderDockWindow(panel("happens").c_str(), bottom);
    ImGui::DockBuilderDockWindow(panel("encounter_inspector").c_str(), right);
}

void encounter_view::frame() {
    list_panel();
    inspector_panel();
    map_panel();
    happens_panel();
    picture_panel();
}

void encounter_view::list_panel() {
    ImGui::Begin(panel("encounters").c_str());
    for (const auto& one : names_)
        if (ImGui::Selectable(one.c_str(), one == name_))
            open(one);
    if (names_.empty())
        dim(tr("encounter.none"));

    heading(tr("encounter.new"));
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##new", tr("encounter.new_name").c_str(), &new_name_);
    const auto systems = options_.value("systems", json::array());
    ImGui::BeginDisabled(new_name_.empty() || systems.empty());
    if (ImGui::Button(tr("encounter.make").c_str(), ImVec2(-1, 0))) {
        const auto name = new_name_;
        const auto at = doc_.value("at", systems[0]["name"]);
        if (owner_.run("encounter.new", {{"name", name}, {"at", at}})) {
            owner_.room_changed();
            new_name_.clear();
            open(name);
        }
    }
    ImGui::EndDisabled();

    if (!info_.is_null()) {
        link_panel();
        heading(tr("encounter.copy"));
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##copy", tr("encounter.new_name").c_str(), &copy_name_);
        ImGui::BeginDisabled(copy_name_.empty());
        if (ImGui::Button(tr("encounter.copy_as_new").c_str(), ImVec2(-1, 0))) {
            const auto to = copy_name_;
            if (owner_.run("encounter.copy", {{"name", name_}, {"to", to}})) {
                owner_.room_changed();
                copy_name_.clear();
                open(to);
            }
        }
        ImGui::EndDisabled();
    }
    ImGui::End();
}

/// How the encounter shown and an improved version of it are linked, and what to do about it.
void encounter_view::link_panel() {
    if (const json replaced = info_["replaced_by"]; replaced.is_string()) {
        const auto version = replaced.get<std::string>();
        ImGui::Dummy(ImVec2(0, 4));
        coloured(colour::amber, tr("encounter.replaced_by", {version}));
        if (ImGui::Button(tr("encounter.open_improved").c_str(), ImVec2(-1, 0)))
            open(version);
        return;
    }
    if (const json improves = info_["improves"]; improves.is_string()) {
        ImGui::Dummy(ImVec2(0, 4));
        dim(tr("encounter.improves", {improves.get<std::string>()}));
        if (info_["original_changed"] != true)
            return;
        // (What changed is in the checker's words below.)
        coloured(colour::amber, tr("encounter.original_changed"));
        if (const json merging = info_["merge"]; merging.is_object()) {
            const auto told = [&](const char* list, const char* words) {
                std::string names;
                for (const auto& one : merging[list])
                    names += (names.empty() ? "" : ", ") + one.get<std::string>();
                if (!names.empty())
                    dim(tr(words, {names}));
            };
            told("takes", "encounter.merge_changed");
            told("adds", "encounter.merge_added");
            told("takes_away", "encounter.merge_removed");
            told("conflicts", "encounter.merge_conflicts");
            ImGui::BeginDisabled(!editable_);
            if (ImGui::Button(tr("encounter.merge").c_str(), ImVec2(-1, 0))) {
                change("encounter.merge", {{"name", name_}});
                ImGui::EndDisabled();
                return;
            }
            ImGui::EndDisabled();
        }
        ImGui::BeginDisabled(!editable_);
        if (ImGui::Button(tr("encounter.seen_new").c_str(), ImVec2(-1, 0)))
            change("encounter.seen_new", {{"name", name_}});
        ImGui::EndDisabled();
        return;
    }
    if (editable_)
        return;
    ImGui::Dummy(ImVec2(0, 4));
    if (ImGui::Button(tr("encounter.improve").c_str(), ImVec2(-1, 0)))
        if (const auto made = owner_.run("encounter.improve", {{"name", name_}})) {
            owner_.room_changed();
            open((*made)["name"].get<std::string>());
        }
}

void encounter_view::map_panel() {
    ImGui::Begin(panel("map").c_str(), nullptr,
                 ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    if (info_.is_null()) {
        dim(name_.empty() ? tr("encounter.none") : trouble_);
        ImGui::End();
        return;
    }
    if (ImGui::Button(tr("encounter.fit").c_str()))
        fit_ = true;
    ImGui::SameLine();
    ImGui::BeginDisabled(!editable_);
    if (ImGui::Button(tr("encounter.add_ship").c_str())) {
        // (Ahead of the player, each further along the row than the last.)
        const auto from = place_of(the_player);
        const int along = static_cast<int>(ships()) * 1600;
        add_ship(from[0] + along, from[1] + 6000);
    }
    ImGui::EndDisabled();
    ImGui::SameLine(0, 16);
    dim(tr(editable_ ? "encounter.map_hint" : "encounter.read_only_short"));
    const ImVec2 room = ImGui::GetContentRegionAvail();
    const float above = std::floor(room.y * .66f);
    map(false, ImVec2(room.x, above));
    map(true, ImVec2(room.x, std::max(40.0f, room.y - above - 6)));
    ImGui::End();
}

void encounter_view::map(bool side, ImVec2 size) {
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(side ? "##side" : "##above", size,
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight |
                               ImGuiButtonFlags_MouseButtonMiddle);
    const bool hovered = ImGui::IsItemHovered();
    // (From above: across to the right, ahead up. From the side: ahead to the right, up up.)
    const int right_axis = side ? 1 : 0, up_axis = side ? 2 : 1;
    // (Every frame until moved by hand, as the panel finds its size only after a few.)
    if (!side && fit_ && drag_ == drag::none) {
        fit();
        float across = 8000, ahead = 8000;
        for (std::size_t i = 0; i <= ships(); ++i) {
            const auto p = place_of(static_cast<int>(i));
            across = std::max(across, 2 * std::abs(static_cast<float>(p[0]) - middle_[0]) + 5000);
            ahead = std::max(ahead, 2 * std::abs(static_cast<float>(p[1]) - middle_[1]) + 5000);
        }
        scale_ = std::min(size.x / across, size.y / ahead);
    }
    const ImVec2 centre(at.x + size.x / 2, at.y + size.y / 2);
    const auto screen = [&](const std::array<int, 3>& p) {
        return ImVec2(
            centre.x + (static_cast<float>(p[static_cast<std::size_t>(right_axis)]) -
                        middle_[static_cast<std::size_t>(right_axis)]) *
                           scale_,
            centre.y - (static_cast<float>(p[static_cast<std::size_t>(up_axis)]) -
                        middle_[static_cast<std::size_t>(up_axis)]) *
                           scale_);
    };
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const auto world = [&](int axis, float pixels) {
        return std::clamp(
            static_cast<int>(std::lround(
                (middle_[static_cast<std::size_t>(axis)] + pixels / scale_) / 10)) *
                10,
            -farthest, farthest);
    };

    ImDrawList* const d = ImGui::GetWindowDrawList();
    const ImVec2 end(at.x + size.x, at.y + size.y);
    d->AddRectFilled(at, end, colour::back, 4);
    d->PushClipRect(at, end, true);
    // a grid of round distances, about 80 pixels apart
    float step = 500;
    while (step * scale_ < 70)
        step *= 2;
    for (int axis = 0; axis < 2; ++axis) {
        const auto k = static_cast<std::size_t>(axis == 0 ? right_axis : up_axis);
        const float half = (axis == 0 ? size.x : size.y) / 2 / scale_;
        for (float v = std::ceil((middle_[k] - half) / step) * step; v <= middle_[k] + half;
             v += step) {
            const float off = (v - middle_[k]) * scale_;
            const ImU32 ink = std::abs(v) < step / 2 ? colour::line : faded(colour::line, .45f);
            if (axis == 0)
                d->AddLine(ImVec2(centre.x + off, at.y), ImVec2(centre.x + off, end.y), ink);
            else
                d->AddLine(ImVec2(at.x, centre.y - off), ImVec2(end.x, centre.y - off), ink);
        }
    }
    char scale_words[32];
    std::snprintf(scale_words, sizeof scale_words, "%.0f", static_cast<double>(step));
    d->AddText(ImVec2(at.x + 8, at.y + 6), colour::faint,
               tr(side ? "encounter.from_side" : "encounter.from_above", {scale_words}).c_str());

    int under = the_encounter;
    bool on_handle = false;
    for (std::size_t i = 0; i <= ships(); ++i) {
        const int who = static_cast<int>(i);
        const auto p = place_of(who);
        const ImVec2 c = screen(p);
        const json empty = json::object();
        const json& stand = who == the_player
                                ? (doc_.contains("player") ? doc_["player"] : empty)
                                : doc_["ships"][i - 1];
        const long long units = who == the_player ? options_.value("player_size", 300LL)
                                                  : size_of(stand);
        const float r = std::max(4.0f, static_cast<float>(units) * scale_);
        const int heading_now = drag_ == drag::turn && who == chosen_ ? drag_heading_
                                                                      : stand.value("heading", 0);
        const int pitch = stand.value("pitch", 0);
        const ImU32 ink = who == the_player ? colour::ship
                          : wrong(who)      ? colour::bad
                                            : species_colour(options_,
                                                             stand.value("species", std::string()));
        d->AddCircleFilled(c, r, faded(ink, .28f), 0);
        d->AddCircle(c, r, ink, 0, who == chosen_ ? 3.0f : 1.5f);
        if (who != the_player && wrong(who)) // (not by colour alone)
            d->AddText(ImVec2(c.x - 3, c.y - 7), colour::cream, "!");
        // the nose
        const double h = radians(heading_now), u = radians(pitch);
        const ImVec2 nose(static_cast<float>(side ? std::cos(h) * std::cos(u) : std::sin(h)),
                          static_cast<float>(side ? -std::sin(u) : -std::cos(h)));
        const float length = std::max(r + 14, 20.0f);
        const ImVec2 tip(c.x + nose.x * length, c.y + nose.y * length);
        d->AddLine(c, tip, ink, 2);
        d->AddCircleFilled(tip, who == chosen_ && !side ? 5.0f : 2.5f, ink);
        const std::string label =
            who == the_player ? tr("encounter.your_ship")
                              : std::to_string(who) + "  " + stand.value("species", std::string()) +
                                    " " + stand.value("kind", std::string());
        d->AddText(ImVec2(c.x + r + 4, c.y + 2), who == chosen_ ? colour::cream : colour::dim,
                   label.c_str());
        const auto near = [&](ImVec2 to, float within) {
            return std::hypot(mouse.x - to.x, mouse.y - to.y) <= within;
        };
        if (near(c, std::max(r, 9.0f)))
            under = who, on_handle = false;
        else if (!side && who == chosen_ && near(tip, 8))
            under = who, on_handle = true;
    }
    d->PopClipRect();

    if (hovered && ImGui::GetIO().MouseWheel != 0) {
        fit_ = false;
        const float by = std::pow(1.2f, ImGui::GetIO().MouseWheel);
        scale_ = std::clamp(scale_ * by, 0.00001f, 2.0f);
    }
    if (ImGui::IsItemActivated()) {
        drag_side_ = side;
        if (!ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            drag_ = drag::pan;
        } else if (on_handle && editable_) {
            drag_ = drag::turn;
            drag_heading_ = under == the_player
                                ? doc_.value("player", json::object()).value("heading", 0)
                                : doc_["ships"][static_cast<std::size_t>(under - 1)].value(
                                      "heading", 0);
        } else {
            chosen_ = under;
            if (under != the_encounter && editable_) {
                drag_at_ = place_of(under);
                const ImVec2 c = screen(drag_at_);
                drag_off_ = {mouse.x - c.x, mouse.y - c.y};
                drag_ = drag::move;
            }
        }
    }
    if (drag_ != drag::none && drag_side_ == side) {
        const ImVec2 moved = ImGui::GetIO().MouseDelta;
        const bool dragged = ImGui::IsMouseDragPastThreshold(ImGuiMouseButton_Left, 3);
        // (The map stays as it is while something is put in its place.)
        if (drag_ == drag::pan || dragged)
            fit_ = false;
        if (drag_ == drag::pan) {
            middle_[static_cast<std::size_t>(right_axis)] -= moved.x / scale_;
            middle_[static_cast<std::size_t>(up_axis)] += moved.y / scale_;
        } else if (drag_ == drag::move && dragged) {
            drag_at_[static_cast<std::size_t>(right_axis)] =
                world(right_axis, mouse.x - drag_off_[0] - centre.x);
            drag_at_[static_cast<std::size_t>(up_axis)] =
                world(up_axis, centre.y - (mouse.y - drag_off_[1]));
        } else if (drag_ == drag::turn) {
            const ImVec2 c = screen(place_of(chosen_));
            const double h = std::atan2(mouse.x - c.x, c.y - mouse.y);
            // (To the nearest 5 degrees.)
            const int degrees =
                static_cast<int>(std::lround(h * 180 / std::numbers::pi / 5)) * 5;
            drag_heading_ = angle_of((degrees + 360) % 360);
        }
        if (ImGui::IsItemDeactivated()) {
            const auto was = drag_;
            const auto to = drag_at_;
            drag_ = drag::none;
            const bool player = chosen_ == the_player;
            const auto apply = [&](const char* key, const json& value) {
                if (player)
                    set_player(key, value);
                else
                    change("encounter.set_ship", {{"name", name_},
                                                  {"ship", chosen_},
                                                  {"values", {{key, value}}}});
            };
            if (was == drag::move && to != place_of(chosen_))
                apply("place", json{to[0], to[1], to[2]});
            else if (was == drag::turn) {
                if (player && !doc_.value("player", json::object()).contains("place")) {
                    const auto p = place_of(the_player);
                    set("player", json{{"place", {p[0], p[1], p[2]}}, {"heading", drag_heading_}});
                } else {
                    apply("heading", drag_heading_);
                }
            }
        }
    }
    if (!side && editable_ && hovered && under == the_encounter &&
        ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
        add_ship(world(0, mouse.x - centre.x), world(1, centre.y - mouse.y));
}

void encounter_view::inspector_panel() {
    ImGui::Begin(panel("encounter_inspector").c_str());
    if (info_.is_null()) {
        ImGui::End();
        return;
    }
    if (!editable_)
        coloured(colour::amber, tr(info_["owner"] == "changed by hand" ? "encounter.changed_by_hand"
                                                                       : "encounter.written_by_hand"));
    if (ImGui::Selectable(name_.c_str(), chosen_ == the_encounter))
        chosen_ = the_encounter;
    if (ImGui::Selectable(tr("encounter.your_ship").c_str(), chosen_ == the_player))
        chosen_ = the_player;
    for (std::size_t i = 0; i < ships(); ++i) {
        const auto& ship = doc_["ships"][i];
        const std::string words = std::to_string(i + 1) + "  " +
                                  ship.value("species", std::string()) + " " +
                                  ship.value("kind", std::string());
        if (ImGui::Selectable(words.c_str(), chosen_ == static_cast<int>(i + 1)))
            chosen_ = static_cast<int>(i + 1);
    }
    ImGui::Separator();
    ImGui::PushItemWidth(-130);
    ImGui::BeginDisabled(!editable_);
    ImGui::PushID(chosen_);
    if (chosen_ == the_encounter)
        encounter_inspector();
    else if (chosen_ == the_player)
        player_inspector();
    else
        ship_inspector(static_cast<std::size_t>(chosen_ - 1));
    ImGui::PopID();
    ImGui::EndDisabled();
    ImGui::PopItemWidth();
    ImGui::End();
}

void encounter_view::ship_inspector(std::size_t index) {
    const json ship = doc_["ships"][index];
    const auto apply = [&](const json& values) {
        change("encounter.set_ship",
               {{"name", name_}, {"ship", index + 1}, {"values", values}});
    };
    std::vector<std::string> peoples, kinds;
    std::string species = ship.value("species", std::string());
    std::string kind = ship.value("kind", std::string());
    for (const auto& one : options_.value("species", json::array())) {
        if (one["kinds"].empty())
            continue;
        peoples.push_back(one["species"].get<std::string>());
        if (one["species"] == species)
            for (const auto& k : one["kinds"])
                kinds.push_back(k["kind"].get<std::string>());
    }
    if (combo(tr("encounter.species").c_str(), species, peoples)) {
        std::string first = kind;
        for (const auto& one : options_["species"])
            if (one["species"] == species &&
                std::ranges::none_of(one["kinds"],
                                     [&](const json& k) { return k["kind"] == kind; }))
                first = one["kinds"][0]["kind"].get<std::string>();
        apply({{"species", species}, {"kind", first}});
        return;
    }
    if (combo(tr("encounter.kind").c_str(), kind, kinds)) {
        apply({{"kind", kind}});
        return;
    }
    auto at = place_of(static_cast<int>(index + 1));
    constexpr const char* axes[] = {"encounter.across", "encounter.ahead", "encounter.up"};
    for (std::size_t i = 0; i < 3; ++i)
        if (number(tr(axes[i]).c_str(), at[i], edited_, -farthest, farthest, 25)) {
            apply({{"place", {at[0], at[1], at[2]}}});
            return;
        }
    int heading_degrees = degrees_of(ship.value("heading", 0));
    if (number(tr("encounter.heading").c_str(), heading_degrees, edited_, 0, 359)) {
        apply({{"heading", angle_of(heading_degrees)}});
        return;
    }
    int pitch = static_cast<int>(std::lround(ship.value("pitch", 0) * 360.0 / turn));
    if (number(tr("encounter.pitch").c_str(), pitch, edited_, -90, 90)) {
        apply({{"pitch", angle_of(pitch)}});
        return;
    }
    dim(tr("encounter.size", {std::to_string(size_of(ship))}));
    ImGui::Dummy(ImVec2(0, 6));
    if (ImGui::Button(tr("encounter.remove_ship").c_str(), ImVec2(-1, 0))) {
        chosen_ = the_encounter;
        change("encounter.remove_ship", {{"name", name_}, {"ship", index + 1}});
    }
}

void encounter_view::player_inspector() {
    const json player = doc_.value("player", json::object());
    bool placed = player.contains("place");
    if (ImGui::Checkbox(tr("encounter.place_given").c_str(), &placed)) {
        if (placed)
            set_player("place", json{0, 0, 0});
        else
            set("player", json{{"place", nullptr}, {"heading", nullptr}, {"pitch", nullptr}});
        return;
    }
    if (player.contains("place")) {
        auto at = place_of(the_player);
        constexpr const char* axes[] = {"encounter.across", "encounter.ahead", "encounter.up"};
        for (std::size_t i = 0; i < 3; ++i)
            if (number(tr(axes[i]).c_str(), at[i], edited_, -farthest, farthest, 25)) {
                set_player("place", json{at[0], at[1], at[2]});
                return;
            }
        int heading_degrees = degrees_of(player.value("heading", 0));
        if (number(tr("encounter.heading").c_str(), heading_degrees, edited_, 0, 359)) {
            set_player("heading", angle_of(heading_degrees));
            return;
        }
        int pitch = static_cast<int>(std::lround(player.value("pitch", 0) * 360.0 / turn));
        if (number(tr("encounter.pitch").c_str(), pitch, edited_, -90, 90)) {
            set_player("pitch", angle_of(pitch));
            return;
        }
    }

    heading(tr("encounter.ship_numbers"));
    const auto percent = [&](const char* key, const char* words, int low) {
        int value = player.value(key, 100);
        if (number(tr(words).c_str(), value, edited_, low, 1000))
            set_player(key, value == 100 ? json() : json(value));
    };
    percent("top_speed_percent", "encounter.top_speed", 10);
    if (options_.value("thrust", false))
        percent("thrust_percent", "encounter.thrust", 10);
    percent("turning_percent", "encounter.turning", 10);
    if (options_.value("hull", false)) {
        bool given = player.contains("hull");
        if (ImGui::Checkbox(tr("encounter.hull_given").c_str(), &given)) {
            set_player("hull", given ? json(100) : json());
            return;
        }
        if (player.contains("hull")) {
            int hull = player.value("hull", 100);
            if (number(tr("encounter.hull").c_str(), hull, edited_, 1, 100))
                set_player("hull", hull);
        }
        percent("hull_strength_percent", "encounter.hull_strength", 10);
    }

    heading(tr("encounter.fitted"));
    for (const auto& bay : options_.value("bays", json::array())) {
        const auto name = bay["name"].get<std::string>();
        json fitted = player.value("fitted", json::object());
        bool changed_here = fitted.contains(name);
        ImGui::PushID(name.c_str());
        if (ImGui::Checkbox(tr("encounter.change_bay", {name}).c_str(), &changed_here)) {
            if (changed_here)
                fitted[name] = json(std::vector<json>(bay["sockets"].size(), nullptr));
            else
                fitted.erase(name);
            set_player("fitted", fitted.empty() ? json() : fitted);
            ImGui::PopID();
            return;
        }
        if (fitted.contains(name)) {
            for (std::size_t i = 0; i < bay["sockets"].size(); ++i) {
                std::string item = i < fitted[name].size() && fitted[name][i].is_string()
                                       ? fitted[name][i].get<std::string>()
                                       : std::string();
                std::vector<std::string> takes{""};
                for (const auto& one : bay["sockets"][i])
                    takes.push_back(one.get<std::string>());
                const auto words = tr("encounter.socket", {std::to_string(i + 1)});
                if (combo(words.c_str(), item, takes, tr("encounter.empty_socket"))) {
                    while (fitted[name].size() <= i)
                        fitted[name].push_back(nullptr);
                    fitted[name][i] = item.empty() ? json() : json(item);
                    set_player("fitted", fitted);
                    ImGui::PopID();
                    return;
                }
            }
        }
        ImGui::PopID();
    }
}

void encounter_view::encounter_inspector() {
    // where
    std::vector<std::string> at;
    const json where = doc_.value("at", json::array());
    for (const auto& one : where.is_array() ? where : json::array({where}))
        at.push_back(one.get<std::string>());
    std::string shown;
    for (const auto& one : at)
        shown += (shown.empty() ? "" : ", ") + one;
    if (ImGui::BeginCombo(tr("encounter.at").c_str(), shown.c_str())) {
        for (const auto& one : options_.value("systems", json::array())) {
            const auto system = one["name"].get<std::string>();
            const auto found = std::ranges::find(at, system);
            bool here = found != at.end();
            if (ImGui::Checkbox(system.c_str(), &here)) {
                auto next = at;
                if (here)
                    next.push_back(system);
                else if (next.size() > 1)
                    std::erase(next, system);
                if (next != at)
                    set("at", next.size() == 1 ? json(next[0]) : json(next));
                break;
            }
        }
        ImGui::EndCombo();
    }
    int chance = doc_.value("chance", 100);
    if (number(tr("encounter.chance").c_str(), chance, edited_, 1, 100))
        set("chance", chance == 100 ? json() : json(chance));
    const json repeat = doc_.value("repeat", json("once"));
    std::string often = tr(repeat.is_number() ? "encounter.times"
                           : repeat == "always" ? "encounter.always"
                                                : "encounter.once");
    const std::string once = tr("encounter.once"), always = tr("encounter.always"),
                      times = tr("encounter.times");
    if (combo(tr("encounter.repeat").c_str(), often, {once, always, times})) {
        set("repeat", often == once ? json() : often == always ? json("always") : json(2));
        return;
    }
    if (repeat.is_number()) {
        int count = repeat.get<int>();
        if (number(tr("encounter.how_many").c_str(), count, edited_, 1, 1000000))
            set("repeat", count);
    }
    int priority = doc_.value("priority", 0);
    if (number(tr("encounter.priority").c_str(), priority, edited_, -1000, 1000))
        set("priority", priority == 0 ? json() : json(priority));
    const std::string waiting = tr("encounter.waiting"), fighting = tr("encounter.fighting");
    std::string begins = doc_.value("begins", std::string("waiting")) == "fight" ? fighting : waiting;
    if (combo(tr("encounter.begins").c_str(), begins, {waiting, fighting})) {
        set("begins", begins == fighting ? "fight" : "waiting");
        return;
    }
    std::vector<std::string> speakers{""};
    for (std::size_t i = 0; i < ships(); ++i) {
        const auto species = doc_["ships"][i].value("species", std::string());
        if (std::ranges::find(speakers, species) == speakers.end())
            speakers.push_back(species);
    }
    std::string speaks = doc_.value("speaks", std::string());
    if (combo(tr("encounter.speaks").c_str(), speaks, speakers, tr("encounter.first_ship"))) {
        set("speaks", speaks.empty() ? json() : json(speaks));
        return;
    }
    heading(tr("encounter.notice"));
    std::string notice = edited_.is_object() && edited_.value("id", std::string()) == "notice"
                             ? edited_.value("value", std::string())
                             : doc_.value("notice", std::string());
    ImGui::InputTextMultiline("##notice", &notice, ImVec2(-1, 52),
                              ImGuiInputTextFlags_WordWrap);
    if (ImGui::IsItemActive())
        edited_ = json{{"id", "notice"}, {"value", notice}};
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        set("notice", notice.empty() ? json() : json(notice));
        return;
    }

    heading(tr("encounter.when"));
    json when = doc_.value("when", json::array());
    for (std::size_t i = 0; i < when.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        auto& one = when[i];
        // (A condition of another form is shown as it is written, and left as it is.)
        if (one.is_object() && one.size() == 3 && one.contains("var") && one.contains("op") &&
            one.contains("value") && one["value"].is_number_integer()) {
            const std::string variable = one["var"].get<std::string>();
            ImGui::TextUnformatted(variable.c_str());
            std::string op = one["op"].get<std::string>();
            ImGui::SetNextItemWidth(70);
            if (combo("##op", op, {"==", "!=", "<", "<=", ">", ">="})) {
                one["op"] = op;
                set("when", when);
                ImGui::PopID();
                return;
            }
            ImGui::SameLine();
            int value = one["value"].get<int>();
            ImGui::SetNextItemWidth(110);
            if (number("##value", value, edited_, -farthest, farthest)) {
                one["value"] = value;
                set("when", when);
                ImGui::PopID();
                return;
            }
            ImGui::SameLine();
        } else {
            ImGui::TextWrapped("%s", one.dump().c_str());
        }
        if (ImGui::Button(tr("encounter.remove").c_str())) {
            when.erase(i);
            set("when", when.empty() ? json() : when);
            ImGui::PopID();
            return;
        }
        ImGui::PopID();
    }
    ImGui::SetNextItemWidth(-130);
    ImGui::InputTextWithHint("##variable", tr("encounter.variable").c_str(), &variable_);
    ImGui::SameLine();
    ImGui::BeginDisabled(variable_.empty());
    if (ImGui::Button(tr("encounter.add_condition").c_str(), ImVec2(-1, 0))) {
        when.push_back({{"var", variable_}, {"op", "=="}, {"value", 0}});
        variable_.clear();
        set("when", when);
        ImGui::EndDisabled();
        return;
    }
    ImGui::EndDisabled();

    heading(tr("encounter.keeps"));
    const json keeps = doc_.value("keeps", json::object());
    for (const char* key : {"damage", "cargo", "losses"}) {
        bool kept = keeps.value(key, true);
        if (ImGui::Checkbox(tr(std::string("encounter.keep_") + key).c_str(), &kept)) {
            set("keeps", json{{key, kept ? json() : json(false)}});
            return;
        }
    }

    if (options_.value("gravity", false)) {
        heading(tr("encounter.pull"));
        for (const auto& one : options_["bodies"]) {
            const auto id = one.get<std::string>();
            int value = doc_.value("bodies", json::object())
                            .value(id, json::object())
                            .value("mass_percent", 100);
            std::string key = "encounter.body." + id;
            if (number(tr(key).c_str(), value, edited_, 0, 100000, 5)) {
                set("bodies", json{{id, value == 100 ? json()
                                                     : json{{"mass_percent", value}}}});
                return;
            }
        }
    }
}

void encounter_view::happens_panel() {
    ImGui::Begin(panel("happens").c_str());
    if (info_.is_null()) {
        ImGui::End();
        return;
    }
    ImGui::PushStyleColor(ImGuiCol_Button, colour::cream);
    ImGui::PushStyleColor(ImGuiCol_Text, colour::back);
    ImGui::BeginDisabled(on_.pack.unsaved());
    if (ImGui::Button(tr("encounter.try_now").c_str()))
        try_it();
    ImGui::EndDisabled();
    ImGui::PopStyleColor(2);
    ImGui::SameLine();
    dim(tr(on_.pack.unsaved() ? "encounter.save_first" : "encounter.try_hint"));

    const auto problems = info_.value("problems", json::array());
    if (!problems.empty())
        heading(tr("encounter.problems"));
    for (const auto& one : problems) {
        const bool warning = one["warning"].get<bool>();
        coloured(warning ? colour::amber : colour::bad,
                 tr(warning ? "encounter.warning" : "encounter.wrong",
                    {one["place"].get<std::string>(), one["what"].get<std::string>()}));
    }

    if (!why_.is_null()) {
        heading(tr("encounter.will_it"));
        const auto answer = [&](bool holds, const std::string& words) {
            coloured(holds ? colour::sound : colour::amber,
                     tr(holds ? "encounter.yes" : "encounter.no") + "   " + words);
        };
        std::string at;
        for (const auto& one : why_["at"])
            at += (at.empty() ? "" : ", ") + one.get<std::string>();
        dim(tr("encounter.on_arrival", {at}));
        if (why_["replaced_by"].is_string())
            coloured(colour::amber,
                     tr("encounter.replaced_by", {why_["replaced_by"].get<std::string>()}));
        ImGui::SetNextItemWidth(90);
        if (ImGui::InputInt(tr("encounter.seen").c_str(), &seen_)) {
            seen_ = std::max(seen_, 0);
            ask_why();
        }
        if (!why_.is_null())
            answer(why_["repeat"]["holds"].get<bool>(), tr("encounter.not_too_often"));
        for (std::size_t i = 0; !why_.is_null() && i < why_["conditions"].size(); ++i) {
            const json one = why_["conditions"][i];
            const auto variable = one["variable"].get<std::string>();
            int value = tried_.contains(variable) ? tried_[variable] : 0;
            ImGui::PushID(static_cast<int>(i));
            ImGui::SetNextItemWidth(90);
            const bool typed = ImGui::InputInt("##tried", &value);
            ImGui::SameLine();
            const json written = one["condition"];
            const std::string words =
                written.contains("op") && written.contains("value")
                    ? variable + " " + written["op"].get<std::string>() + " " +
                          written["value"].dump()
                    : written.dump();
            answer(one["holds"].get<bool>(), words);
            ImGui::PopID();
            if (typed) {
                tried_[variable] = value;
                ask_why();
            }
        }
        if (!why_.is_null()) {
            dim(tr("encounter.then_chance", {std::to_string(why_["chance"].get<int>())}));
            for (const auto& one : why_["looked_at_first"])
                dim(tr("encounter.looked_first", {one.get<std::string>()}));
            const bool could = why_["could_happen"].get<bool>();
            coloured(could ? colour::sound : colour::amber,
                     tr(could ? "encounter.could" : "encounter.could_not"));
        }
    }
    ImGui::End();
}

void encounter_view::picture_panel() {
    ImGui::Begin(panel("wheelhouse").c_str(), nullptr, ImGuiWindowFlags_NoScrollbar);
    if (info_.is_null()) {
        ImGui::End();
        return;
    }
    if (draw_picture_) {
        draw_picture_ = false;
        picture_old_ = false;
        std::error_code error;
        const fs::path out = fs::temp_directory_path(error) /
                             ("starspeed-studio-encounter-" +
                              std::to_string(SDL_GetPerformanceCounter()) + ".png");
        const std::string said = owner_.hint();
        if (owner_.run("render", {{"encounter", name_}, {"out", utf8(out)}}, false)) {
            std::ifstream in(out, std::ios::binary);
            const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(in),
                                                  std::istreambuf_iterator<char>()};
            const auto read = formats::decode_png(bytes);
            if (read && read->format == content::pixel_format::rgba8) {
                SDL_DestroyTexture(picture_);
                picture_w_ = read->width;
                picture_h_ = read->height;
                picture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32,
                                             SDL_TEXTUREACCESS_STATIC, picture_w_, picture_h_);
                if (picture_)
                    SDL_UpdateTexture(picture_, nullptr, read->pixels.data(), picture_w_ * 4);
            }
        }
        fs::remove(out, error);
    }
    if (ImGui::Button(tr("encounter.draw_again").c_str()))
        draw_picture_ = true;
    if (picture_old_) {
        ImGui::SameLine();
        dim(tr("encounter.picture_old"));
    }
    if (picture_) {
        const ImVec2 room = ImGui::GetContentRegionAvail();
        const float by = std::min(room.x / static_cast<float>(picture_w_),
                                  room.y / static_cast<float>(picture_h_));
        ImGui::Image(reinterpret_cast<ImTextureID>(picture_),
                     ImVec2(static_cast<float>(picture_w_) * by,
                            static_cast<float>(picture_h_) * by));
    } else {
        dim(tr("encounter.no_picture"));
    }
    ImGui::End();
}

} // namespace starspeed::studio
