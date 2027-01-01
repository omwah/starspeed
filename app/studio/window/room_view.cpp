#include "studio/window/room_view.h"

#include "engine/render/particles.h"
#include "games/wide/room/room_set.h"
#include "games/wide/supply/lighting_json.h"
#include "studio/core/json_edit.h"
#include "studio/core/looks.h"
#include "studio/core/room_model.h"
#include "studio/core/strings.h"
#include "studio/window/app.h"
#include "studio/window/fields.h"
#include "studio/window/particle_view.h"
#include "studio/window/resource_panel.h"
#include "studio/window/resource_picture.h"
#include "studio/window/view_controls.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <initializer_list>
#include <iterator>
#include <system_error>
#include <utility>

namespace starspeed::studio {

namespace fs = std::filesystem;

namespace {

fs::path path_of(const std::string& text) {
    return fs::path(std::u8string(text.begin(), text.end()));
}

std::string utf8(const fs::path& path) {
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

void dim(const std::string& words) {
    ImGui::PushStyleColor(ImGuiCol_Text, colour::dim);
    ImGui::TextWrapped("%s", words.c_str());
    ImGui::PopStyleColor();
}

void warn(const std::string& words) {
    ImGui::PushStyleColor(ImGuiCol_Text, colour::amber);
    ImGui::TextWrapped("%s", words.c_str());
    ImGui::PopStyleColor();
}

void heading(const std::string& words) {
    ImGui::Dummy(px(0, 4));
    ImGui::SeparatorText(words.c_str());
}

/// A combo of `choices` (their values), shown as `words` of each; true where `value` changes.
bool combo(const std::string& label, std::string& value, const std::vector<std::string>& choices,
           const char* words = nullptr) {
    const auto shown = [&](const std::string& one) {
        if (words)
            return tr(std::string(words) + (one.empty() ? "none" : one));
        return one.empty() ? tr("rooms.nothing") : one;
    };
    bool changed = false;
    if (ImGui::BeginCombo(label.c_str(), shown(value).c_str())) {
        for (const auto& one : choices)
            if (ImGui::Selectable((shown(one) + "##" + one).c_str(), one == value) &&
                one != value) {
                value = one;
                changed = true;
            }
        ImGui::EndCombo();
    }
    return changed;
}

const std::vector<std::string> facings{"", "s", "sw", "w", "nw", "n", "ne", "e", "se"};
const std::vector<std::string> step_kinds{"say",  "choice", "caption", "face",  "walk",  "state",
                                          "play", "show",   "hide",    "sound", "wait",  "set",
                                          "go",   "visit",  "leave",   "talk",  "action"};

/// The choice before the step `before` of `steps` whose answer is kept in `var` (any variable,
/// where `var` is null), the nearest first; null: none.
const nlohmann::ordered_json* choice_before(const nlohmann::ordered_json& steps, std::size_t before,
                                            const std::string* var) {
    for (std::size_t i = before; i-- > 0;)
        if (steps[i].value("do", std::string()) == "choice" && steps[i].contains("answers") &&
            (!var || steps[i].value("var", std::string()) == *var))
            return &steps[i];
    return nullptr;
}

/// A text of `from` at `key` edited in place; true where the field is left changed.
bool text_field(const std::string& label, nlohmann::ordered_json& from, const char* key) {
    std::string value = from.value(key, std::string());
    if (ImGui::InputText(label.c_str(), &value))
        from[key] = value;
    return ImGui::IsItemDeactivatedAfterEdit();
}

bool number_field(const std::string& label, nlohmann::ordered_json& from, const char* key) {
    int value = from.value(key, 0);
    if (ImGui::DragInt(label.c_str(), &value))
        from[key] = value;
    return ImGui::IsItemDeactivatedAfterEdit();
}

/// A place of the room at `at`; true where it is left changed.
bool place_field(const std::string& label, nlohmann::ordered_json& from) {
    const auto& at = from["at"];
    int place[2]{at[0].get<int>(), at[1].get<int>()};
    if (ImGui::DragInt2(label.c_str(), place))
        from["at"] = nlohmann::ordered_json::array({place[0], place[1]});
    return ImGui::IsItemDeactivatedAfterEdit();
}

ImVec2 point_of(const nlohmann::ordered_json& at) {
    return {at[0].get<float>(), at[1].get<float>()};
}

int whole(float v) {
    return static_cast<int>(std::lround(v));
}

} // namespace

room_view::room_view(app& owner, studio_session& on, SDL_Renderer* renderer)
    : owner_(owner), on_(on), renderer_(renderer) {}

room_view::~room_view() {
    SDL_DestroyTexture(picture_);
    SDL_DestroyTexture(marks_);
}

void room_view::open(const std::string& name) {
    rooms_.clear();
    if (const auto list = owner_.run("pack.list", {{"kind", "rooms"}}, false))
        for (const auto& one : list->value("rooms", json::array()))
            rooms_.push_back(one.get<std::string>());
    sprites_.clear();
    if (const auto list = owner_.run("pack.list", {{"kind", "sprites"}}, false))
        for (const auto& one : list->value("sprites", json::array()))
            sprites_.push_back(one.get<std::string>());
    const std::string wanted = !name.empty()    ? name
                               : !room_.empty() ? room_
                               : rooms_.empty() ? std::string()
                                                : rooms_.front();
    if (wanted != room_) {
        room_ = wanted;
        chosen_.clear();
        chosen_emitter_.clear();
        chosen_entry_ = adding_ = adding_emitter_ = false;
        SDL_DestroyTexture(picture_);
        picture_ = nullptr;
    }
    read();
}

void room_view::select(const std::string& id) {
    put_waiting(); // (the move is of what was chosen)
    chosen_ = id;
    chosen_entry_ = !thing(id) && entry(id);
    chosen_emitter_.clear();
    if (!thing(id) && !chosen_entry_ && emitter(id)) {
        chosen_.clear();
        chosen_emitter_ = id;
    }
    steps_ = info_.is_object() ? info_["clicks"].value(id, json::array()) : json::array();
}

void room_view::read() {
    info_ = json();
    offers_ = json();
    trouble_.clear();
    stale_ = true;
    clicked_picture_ = false;
    drag_ = drag::none;
    nudging_ = 0;
    if (room_.empty())
        return;
    const auto made = owner_.run("room.info", {{"room", room_}}, false);
    if (!made) {
        trouble_ = owner_.hint();
        return;
    }
    info_ = *made;
    triggers_ = info_["triggers"];
    steps_ = info_["clicks"].value(chosen_, json::array());
    const json set = info_["set"];
    space_ = ImVec2(320, 200);
    const auto backdrop = set.value("backdrop", std::string());
    if (!backdrop.empty() &&
        load_picture(utf8(on_.pack.dir() / path_of("pictures/" + backdrop + ".png"))))
        space_ = ImVec2(static_cast<float>(picture_w_), static_cast<float>(picture_h_));
    if (set.contains("space"))
        space_ = point_of(set["space"]);
    if (!emitter(chosen_emitter_))
        chosen_emitter_.clear();
    particles_said_ = 0;
    if (const auto text = on_.pack.read(lighting_file); text && *text)
        if (const auto light = games::supply::read_lighting_json(**text, lighting_file))
            particles_said_ = light->particles;
    grouped_.clear();
}

bool room_view::gives_off() const {
    return particles_said_ > 0 && info_.is_object() && info_["set"].contains("emitters") &&
           !info_["set"]["emitters"].empty();
}

bool room_view::load_picture(const std::string& path) {
    std::ifstream in(path_of(path), std::ios::binary);
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(in),
                                          std::istreambuf_iterator<char>()};
    auto file = formats::decode_png(bytes);
    if (!file)
        return false;
    const auto read = in_full_colour(std::move(*file));
    SDL_DestroyTexture(picture_);
    picture_w_ = read.width;
    picture_h_ = read.height;
    picture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC,
                                 picture_w_, picture_h_);
    if (!picture_)
        return false;
    SDL_UpdateTexture(picture_, nullptr, read.pixels.data(), picture_w_ * 4);
    return true;
}

/// The room as the game draws it, on the pack with the changes held. Where the game cannot enter
/// the room, its backdrop stays and why is said.
void room_view::refresh_picture() {
    if (!stale_ || info_.is_null())
        return;
    stale_ = false;
    std::error_code error;
    const fs::path out =
        fs::temp_directory_path(error) /
        ("starspeed-studio-room-" + std::to_string(SDL_GetPerformanceCounter()) + ".png");
    json args{{"room", room_}, {"out", utf8(out)}};
    if (clicked_picture_)
        args["id"] = chosen_;
    // (The particles that move over the picture are left out of it, or they would be there twice.)
    if (show_particles_ && gives_off())
        args["particles"] = false;
    const bool made = owner_.run("room.try", args, false).has_value();
    if (!made)
        trouble_ = owner_.hint();
    if (made)
        load_picture(utf8(out));
    fs::remove(out, error);
}

bool room_view::change(const std::string& command, const json& args) {
    const bool done = owner_.run(command, args).has_value();
    const auto chosen = chosen_;
    if (done)
        owner_.room_changed();
    read();
    chosen_ = chosen;
    return done;
}

const nlohmann::ordered_json* room_view::thing(const std::string& id) const {
    if (info_.is_object())
        for (const auto& one : info_["things"])
            if (one["id"] == id)
                return &one;
    return nullptr;
}

const nlohmann::ordered_json* room_view::entry(const std::string& id) const {
    if (info_.is_object() && info_["set"].contains("entries"))
        for (const auto& one : info_["set"]["entries"])
            if (one.value("id", std::string()) == id)
                return &one;
    return nullptr;
}

const nlohmann::ordered_json* room_view::emitter(const std::string& id) const {
    if (!id.empty() && info_.is_object() && info_["set"].contains("emitters"))
        for (const auto& one : info_["set"]["emitters"])
            if (one.value("id", std::string()) == id)
                return &one;
    return nullptr;
}

std::optional<ImVec2> room_view::emitter_place(const std::string& id, bool way) const {
    const auto& places = way ? emitter_ways_ : emitter_places_;
    const auto found = places.find(id);
    return found == places.end() ? std::nullopt : std::optional(found->second);
}

bool room_view::movable(const json& one) const {
    return info_["made_by"].is_null() || one["in"] == "script";
}

std::vector<std::string> room_view::ids() const {
    std::vector<std::string> out;
    if (info_.is_object())
        for (const auto& one : info_["things"])
            out.push_back(one["id"].get<std::string>());
    return out;
}

void room_view::play_in_game() {
    if (room_.empty())
        return;
    const auto data = utf8(on_.pack.dir());
    const auto game = utf8(on_.game);
    std::vector<const char*> args{game.c_str(), "--data", data.c_str(), "--room", room_.c_str()};
    std::string first;
    if (info_.is_object() && info_["set"].contains("entries"))
        first = info_["set"]["entries"][0].value("id", std::string());
    if (!first.empty())
        args.insert(args.end(), {"--entry", first.c_str()});
    args.push_back(nullptr);
    if (SDL_Process* const run_it = SDL_CreateProcess(args.data(), false)) {
        SDL_DestroyProcess(run_it); // (it goes on by itself)
        owner_.say(tr("rooms.game_started", {room_}));
    } else {
        owner_.tell(tr("hint.game_not_started", {SDL_GetError()}));
    }
}

void room_view::arrange(ImGuiID space, ImVec2 size) {
    ImGuiID middle = space;
    const ImGuiID left = ImGui::DockBuilderSplitNode(
        middle, ImGuiDir_Left, panel_px(250, size.x) / size.x, nullptr, &middle);
    const ImGuiID right = ImGui::DockBuilderSplitNode(
        middle, ImGuiDir_Right, panel_px(372, size.x) / (size.x - panel_px(250, size.x)), nullptr,
        &middle);
    resource_panel::dock(left, workspace::room, "things");
    ImGui::DockBuilderDockWindow(panel("room").c_str(), middle);
    ImGui::DockBuilderDockWindow(panel("room_inspector").c_str(), right);
}

void room_view::frame() {
    things_panel();
    inspector_panel();
    picture_panel();
}

void room_view::things_panel() {
    ImGui::Begin(panel("things").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    ImGui::SetNextItemWidth(-1);
    std::string room = room_;
    if (combo("##room", room, rooms_) && room != room_)
        open(room);
    if (info_.is_object()) {
        heading(tr("rooms.things"));
        const json things = info_["things"]; // (a choice may have the room read again)
        for (const auto& one : things) {
            const auto id = one["id"].get<std::string>();
            const auto& does = one["does"];
            std::string note = one.contains("warning") ? tr("rooms.does_nothing")
                               : does.empty() ? std::string()
                                              : tr("rooms.does." + does[0].get<std::string>());
            const std::string name = one["record"].value("name", id);
            if (one.contains("warning"))
                ImGui::PushStyleColor(ImGuiCol_Text, colour::amber);
            if (ImGui::Selectable((name + "##" + id).c_str(), !chosen_entry_ && chosen_ == id))
                select(id);
            if (!note.empty()) {
                ImGui::SameLine(std::max(ImGui::CalcTextSize(name.c_str()).x + px(16),
                                         ImGui::GetWindowWidth() -
                                             ImGui::CalcTextSize(note.c_str()).x - px(14)));
                ImGui::TextUnformatted(note.c_str());
            }
            if (one.contains("warning"))
                ImGui::PopStyleColor();
        }
        heading(tr("rooms.entries"));
        for (const auto& one : info_["set"].value("entries", json::array())) {
            const auto id = one.value("id", std::string());
            if (ImGui::Selectable((id + "##entry").c_str(), chosen_entry_ && chosen_ == id)) {
                put_waiting();
                chosen_ = id;
                chosen_entry_ = true;
                chosen_emitter_.clear();
            }
        }
        emitters_list();
        ImGui::Dummy(px(0, 8));
        if (ImGui::Button(tr("rooms.add_thing").c_str(), ImVec2(-1, 0))) {
            adding_ = true;
            adding_emitter_ = false;
        }
        if (ImGui::Button(tr("rooms.the_room").c_str(), ImVec2(-1, 0))) {
            put_waiting();
            chosen_.clear();
            chosen_emitter_.clear();
            chosen_entry_ = false;
        }
    }
    ImGui::End();
}

/// What gives particles off in the room, below its things.
void room_view::emitters_list() {
    heading(tr("particles.emitters"));
    const json emitters = info_["set"].value("emitters", json::array());
    for (const auto& one : emitters) {
        const auto id = one.value("id", std::string());
        const ImVec2 at = ImGui::GetCursorScreenPos();
        if (ImGui::Selectable(("      " + id + "##emitter").c_str(), chosen_emitter_ == id)) {
            put_waiting();
            chosen_.clear(), chosen_entry_ = false, chosen_emitter_ = id;
        }
        ImGui::GetWindowDrawList()->AddNgonFilled(
            ImVec2(at.x + px(10), at.y + ImGui::GetTextLineHeight() / 2), px(6),
            owner_.particles().ink(one.value("effect", std::string())), 4);
    }
    if (emitters.empty())
        dim(tr("particles.no_emitters_room"));
    if (!info_["made_by"].is_null())
        return;
    if (!owner_.particles().any_steady()) {
        owner_.particles().first_kind();
        return;
    }
    if (ImGui::Button(tr(adding_emitter_ ? "particles.stop_adding" : "particles.add").c_str(),
                      ImVec2(-1, 0))) {
        adding_emitter_ = !adding_emitter_;
        adding_ = false;
    }
    if (particles_said_ == 0)
        dim(tr("particles.room_not_lit"));
}

void room_view::put_emitter(ImVec2 at, const std::string& effect) {
    adding_emitter_ = false;
    json made{{"at", json::array({whole(at.x), whole(at.y)})}};
    if (!effect.empty())
        made["effect"] = effect;
    const auto done = owner_.run("emitter.add", {{"room", room_}, {"emitter", made}});
    if (!done)
        return;
    owner_.room_changed();
    read();
    select(done->value("id", std::string()));
}

void room_view::draw_particles(ImVec2 origin, float scale) {
    // The emitters as they are, the one being dragged where it is now.
    json now = info_["set"]["emitters"];
    if (drag_ == drag::emitter || drag_ == drag::way || drag_ == drag::reach)
        for (auto& one : now)
            if (one.value("id", std::string()) == chosen_emitter_)
                one = dragged_;
    const core::layout_space space{whole(space_.x), whole(space_.y)};
    const auto& kinds = owner_.particles().kinds();
    if (const auto text = now.dump(); text != grouped_ || groups_.empty()) {
        grouped_ = text;
        json set = info_["set"];
        set["emitters"] = now;
        const auto read = games::room::read_set(set.dump(), info_["file"].get<std::string>());
        groups_ = read ? games::room::groups_of(read->emitters, kinds, space)
                       : std::vector<games::room::emitter_group>{};
        density_ =
            games::room::density_held(groups_, kinds, space, {particles_said_ / 100.0, 1000, 1});
        marks_at_ = -1;
    }
    if (groups_.empty())
        return;
    if (!marks_ || marks_w_ != space.width || marks_h_ != space.height) {
        SDL_DestroyTexture(marks_);
        marks_w_ = space.width;
        marks_h_ = space.height;
        marks_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING,
                                   marks_w_, marks_h_);
        if (!marks_)
            return;
        SDL_SetTextureBlendMode(marks_, SDL_BLENDMODE_BLEND);
        marks_at_ = -1;
    }
    // (Worked out 35 times a second, and only the part of the room they are on.)
    const auto tick = static_cast<std::int64_t>(ImGui::GetTime() * ticks_a_second) / 2 * 2;
    if (tick != marks_at_) {
        marks_at_ = tick;
        std::vector<render::gpu_particle> marks;
        for (const auto& group : groups_)
            for (auto mark : games::room::marks_of(group, kinds, tick,
                                                   static_cast<int>(ticks_a_second), density_, 1)) {
                for (auto* const end : {&mark.from, &mark.to}) {
                    (*end)[0] += static_cast<float>(group.reach.x);
                    (*end)[1] += static_cast<float>(group.reach.y);
                }
                marks.push_back(mark);
            }
        marks_on_ = games::room::trimmed({0, 0, space.width, space.height}, 1, marks);
        if (marks_on_.w > 0 && marks_on_.h > 0) {
            std::vector<std::uint8_t> painted(static_cast<std::size_t>(marks_on_.w) *
                                              static_cast<std::size_t>(marks_on_.h) * 4);
            render::paint_particles(marks, {0, 0, marks_on_.w, marks_on_.h}, {}, painted.data(),
                                    marks_on_.w, marks_on_.h);
            // (Its colours are times their opacity, which SDL does not draw without a card.)
            for (std::size_t i = 0; i < painted.size(); i += 4)
                for (std::size_t k = 0; painted[i + 3] > 0 && k < 3; ++k)
                    painted[i + k] = static_cast<std::uint8_t>(
                        std::min(255, painted[i + k] * 255 / painted[i + 3]));
            const SDL_Rect part{marks_on_.x, marks_on_.y, marks_on_.w, marks_on_.h};
            SDL_UpdateTexture(marks_, &part, painted.data(), marks_on_.w * 4);
        }
    }
    if (marks_on_.w <= 0 || marks_on_.h <= 0)
        return;
    const auto x = static_cast<float>(marks_on_.x), y = static_cast<float>(marks_on_.y),
               right = x + static_cast<float>(marks_on_.w),
               bottom = y + static_cast<float>(marks_on_.h);
    ImGui::GetWindowDrawList()->AddImage(
        reinterpret_cast<ImTextureID>(marks_), ImVec2(origin.x + x * scale, origin.y + y * scale),
        ImVec2(origin.x + right * scale, origin.y + bottom * scale),
        ImVec2(x / space_.x, y / space_.y), ImVec2(right / space_.x, bottom / space_.y));
}

void room_view::picture_panel() {
    ImGui::Begin(panel("room").c_str(), nullptr, ImGuiWindowFlags_NoScrollWithMouse);
    if (info_.is_null()) {
        dim(room_.empty() ? tr("rooms.none") : trouble_);
        ImGui::End();
        return;
    }
    ImGui::Checkbox(tr("rooms.show_floor").c_str(), &show_floor_);
    same_line_if_fits(check_width(tr("rooms.show_things").c_str()));
    ImGui::Checkbox(tr("rooms.show_things").c_str(), &show_things_);
    same_line_if_fits(check_width(tr("rooms.show_hides").c_str()));
    ImGui::Checkbox(tr("rooms.show_hides").c_str(), &show_hides_);
    if (gives_off()) {
        same_line_if_fits(check_width(tr("particles.show").c_str()));
        if (ImGui::Checkbox(tr("particles.show").c_str(), &show_particles_))
            stale_ = true;
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tr("particles.show_note").c_str());
    }
    same_line_if_fits(button_width(tr("rooms.show_click").c_str()), px(20));
    ImGui::BeginDisabled(chosen_.empty() || chosen_entry_);
    if (ImGui::Button(tr("rooms.show_click").c_str())) {
        clicked_picture_ = true;
        stale_ = true;
    }
    ImGui::EndDisabled();
    if (clicked_picture_) {
        same_line_if_fits(button_width(tr("rooms.show_room").c_str()));
        if (ImGui::Button(tr("rooms.show_room").c_str())) {
            clicked_picture_ = false;
            stale_ = true;
        }
    }
    if (adding_)
        warn(tr("rooms.draw_box"));
    if (adding_emitter_)
        warn(tr("particles.add_how_room"));
    if (!trouble_.empty())
        warn(trouble_);
    refresh_picture();

    ImVec2 room = ImGui::GetContentRegionAvail();
    room.y = std::max(room.y, px(120));
    const float whole_room = std::max(0.01f, std::min(room.x / space_.x, room.y / space_.y));
    const ImVec2 cursor = ImGui::GetCursorScreenPos();
    // Nearer or farther, with what is under the pointer kept there; the picture never leaves the
    // panel's middle.
    const float wheel = ImGui::GetIO().MouseWheel;
    const ImVec2 pointed = ImGui::GetIO().MousePos;
    const auto place_picture = [&] {
        scale_ = whole_room * nearer_;
        const auto along = [](float space, float room_is, float scale, float& middle) {
            const float half = std::min(room_is / scale / 2, space / 2);
            middle = std::clamp(middle, half, space - half);
            return room_is / 2 - middle * scale;
        };
        origin_.x = std::floor(cursor.x + along(space_.x, room.x, scale_, middle_.x));
        const float down = along(space_.y, room.y, scale_, middle_.y);
        origin_.y = std::floor(cursor.y + (nearer_ > 1 ? down : 0));
    };
    place_picture();
    const bool over = ImGui::IsWindowHovered() && pointed.x >= cursor.x && pointed.y >= cursor.y &&
                      pointed.x < cursor.x + room.x && pointed.y < cursor.y + room.y;
    if (over && wheel != 0) {
        const ImVec2 on((pointed.x - origin_.x) / scale_, (pointed.y - origin_.y) / scale_);
        nearer_ = std::clamp(nearer_ * static_cast<float>(nearer_by(wheel)), 1.0f, 16.0f);
        if (nearer_ < 1.01f)
            nearer_ = 1;
        const float now = whole_room * nearer_;
        middle_ = ImVec2(on.x - (pointed.x - cursor.x - room.x / 2) / now,
                         on.y - (pointed.y - cursor.y - room.y / 2) / now);
        place_picture();
    }
    if (over && ImGui::IsMouseDragging(ImGuiMouseButton_Right, 0)) {
        middle_.x -= ImGui::GetIO().MouseDelta.x / scale_;
        middle_.y -= ImGui::GetIO().MouseDelta.y / scale_;
        place_picture();
    }
    const float scale = scale_;
    const ImVec2 origin = origin_;
    const ImVec2 shown(space_.x * scale, space_.y * scale);
    const auto to_screen = [&](ImVec2 p) {
        return ImVec2(origin.x + p.x * scale, origin.y + p.y * scale);
    };
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const ImVec2 here((mouse.x - origin.x) / scale, (mouse.y - origin.y) / scale);
    ImDrawList* const d = ImGui::GetWindowDrawList();
    const ImVec2 low_edge(std::max(origin.x, cursor.x), std::max(origin.y, cursor.y)),
        high_edge(std::min(origin.x + shown.x, cursor.x + room.x),
                  std::min(origin.y + shown.y, cursor.y + room.y));
    ImGui::PushClipRect(cursor, ImVec2(cursor.x + room.x, cursor.y + room.y), true);
    if (picture_)
        d->AddImage(reinterpret_cast<ImTextureID>(picture_), origin,
                    ImVec2(origin.x + shown.x, origin.y + shown.y));
    if (show_particles_ && gives_off())
        draw_particles(origin, scale);
    ImGui::SetCursorScreenPos(low_edge);
    ImGui::InvisibleButton("##picture", ImVec2(std::max(high_edge.x - low_edge.x, 1.f),
                                               std::max(high_edge.y - low_edge.y, 1.f)));
    const bool pressed = ImGui::IsItemClicked();
    if (over || ImGui::IsWindowFocused())
        picture_keys();
    if (info_.is_null()) {
        ImGui::PopClipRect();
        ImGui::End();
        return;
    }
    const auto let_go = owner_.resources().dropped_here("particle");
    const json set = info_["set"];
    const bool editable = info_["made_by"].is_null();
    // (A floor drawn in Tiled, or made by a generator, is changed there.)
    const auto near_point = [&](ImVec2 p) {
        const ImVec2 s = to_screen(p);
        return std::abs(s.x - mouse.x) <= hit(7) && std::abs(s.y - mouse.y) <= hit(7);
    };

    // ---- the floor and what hides ------------------------------------------------------------
    const auto ring = [&](const json& corners, ImU32 ink) {
        std::vector<ImVec2> points;
        for (const auto& one : corners)
            points.push_back(to_screen(point_of(one)));
        d->AddPolyline(points.data(), static_cast<int>(points.size()), ink, px(2),
                       ImDrawFlags_Closed);
        if (editable)
            for (const auto& p : points)
                d->AddRectFilled(ImVec2(p.x - px(3), p.y - px(3)), ImVec2(p.x + px(3), p.y + px(3)),
                                 ink);
    };
    json walkable = set.value("walkable", json::array());
    json behinds = set.value("walk_behinds", json::array());
    if (drag_ == drag::floor)
        walkable = dragged_;
    if (drag_ == drag::hides)
        behinds = dragged_;
    if (show_floor_)
        for (const auto& area : walkable) {
            ring(area["outline"], colour::teal);
            for (const auto& hole : area.value("holes", json::array()))
                ring(hole, colour::bad);
        }
    if (show_hides_)
        for (const auto& one : behinds) {
            ring(one["poly"], colour::effect);
            float left = space_.x, right = 0;
            for (const auto& p : one["poly"]) {
                left = std::min(left, p[0].get<float>());
                right = std::max(right, p[0].get<float>());
            }
            const float line = one["baseline"].get<float>();
            d->AddLine(to_screen({left, line}), to_screen({right, line}),
                       faded(colour::effect, .6f));
        }

    // ---- the things ----------------------------------------------------------------------------
    std::string under;
    bool under_entry = false;
    const auto label = [&](ImVec2 at, const std::string& words, ImU32 ink) {
        const ImVec2 size = ImGui::CalcTextSize(words.c_str());
        d->AddRectFilled(at, ImVec2(at.x + size.x + px(8), at.y + size.y + px(2)),
                         faded(colour::back, .8f), px(3));
        d->AddText(ImVec2(at.x + px(4), at.y + px(1)), ink, words.c_str());
    };
    if (show_things_)
        for (const auto& one : info_["things"]) {
            const auto id = one["id"].get<std::string>();
            const bool picked = !chosen_entry_ && chosen_ == id;
            json record = one["record"];
            if (picked && (drag_ == drag::area || drag_ == drag::size || drag_ == drag::stand ||
                           drag_ == drag::place))
                record = dragged_;
            const ImVec2 at = record.contains("at") ? point_of(record["at"]) : ImVec2(0, 0);
            const ImU32 ink = picked                    ? colour::cream
                              : one.contains("warning") ? colour::amber
                                                        : faded(colour::text, .6f);
            ImVec2 low = at, high = at;
            if (record.contains("area") && record["area"].contains("box")) {
                const auto& box = record["area"]["box"];
                low = ImVec2(at.x + box[0].get<float>(), at.y + box[1].get<float>());
                high = ImVec2(low.x + box[2].get<float>(), low.y + box[3].get<float>());
            } else if (record.contains("area")) {
                low = ImVec2(1e9f, 1e9f);
                high = ImVec2(-1e9f, -1e9f);
                json poly = record["area"]["poly"];
                for (auto& p : poly) {
                    p = json::array({p[0].get<float>() + at.x, p[1].get<float>() + at.y});
                    low = ImVec2(std::min(low.x, p[0].get<float>()),
                                 std::min(low.y, p[1].get<float>()));
                    high = ImVec2(std::max(high.x, p[0].get<float>()),
                                  std::max(high.y, p[1].get<float>()));
                }
            } else {
                // (A sprite or an actor: a mark about its place, which is its feet.)
                const float w = space_.x / 40;
                low = ImVec2(at.x - w, at.y - w * 3);
                high = ImVec2(at.x + w, at.y);
            }
            d->AddRect(to_screen(low), to_screen(high), ink, px(3), 0, px(picked ? 2.0f : 1.0f));
            if (picked ||
                (here.x >= low.x && here.x <= high.x && here.y >= low.y && here.y <= high.y))
                label(to_screen(low), record.value("name", id), ink);
            if (here.x >= low.x && here.x <= high.x && here.y >= low.y && here.y <= high.y)
                under = id;
            if (!picked)
                continue;
            const bool can = movable(one);
            const bool box = record.contains("area") && record["area"].contains("box");
            if (box && can) {
                const ImVec2 corner = to_screen(high);
                d->AddRectFilled(ImVec2(corner.x - px(5), corner.y - px(5)),
                                 ImVec2(corner.x + px(5), corner.y + px(5)), colour::cream);
            }
            if (record.contains("walk_to")) {
                const ImVec2 stand = to_screen(point_of(record["walk_to"]));
                d->AddEllipse(stand, px(14, 6), colour::teal, 0, 0, px(2));
                d->AddCircleFilled(stand, px(3), colour::teal);
                label(ImVec2(stand.x + px(16), stand.y - px(8)), tr("rooms.stands"), colour::teal);
            }
            if (pressed && !adding_ && can) {
                if (record.contains("walk_to") && near_point(point_of(record["walk_to"])))
                    drag_ = drag::stand;
                else if (box && near_point(high))
                    drag_ = drag::size;
                else if (under == id)
                    drag_ = record.contains("area") && !record.contains("sprite") &&
                                    !record.contains("costume")
                                ? drag::area
                                : drag::place;
                if (drag_ != drag::none) {
                    dragged_ = record;
                    drag_from_ = here;
                }
            }
        }
    for (const auto& one : set.value("entries", json::array())) {
        const auto id = one.value("id", std::string());
        const bool picked = chosen_entry_ && chosen_ == id;
        ImVec2 at = point_of(one["at"]);
        if (picked && drag_ == drag::entry)
            at = point_of(dragged_["at"]);
        const ImVec2 s = to_screen(at);
        d->AddTriangleFilled(ImVec2(s.x, s.y), ImVec2(s.x - px(7), s.y - px(12)),
                             ImVec2(s.x + px(7), s.y - px(12)),
                             picked ? colour::cream : colour::sound);
        if (picked || near_point(at))
            label(ImVec2(s.x + px(8), s.y - px(16)), id, colour::sound);
        if (near_point(at))
            under = id, under_entry = true;
        if (picked && pressed && editable && near_point(at) && !adding_) {
            drag_ = drag::entry;
            dragged_ = one;
            drag_from_ = here;
        }
    }

    // ---- what gives particles off ------------------------------------------------------------
    std::string under_emitter;
    emitter_places_.clear();
    emitter_ways_.clear();
    if (show_things_)
        for (const auto& one : set.value("emitters", json::array())) {
            const auto id = one.value("id", std::string());
            const bool picked = chosen_emitter_ == id;
            const bool held =
                picked && (drag_ == drag::emitter || drag_ == drag::way || drag_ == drag::reach);
            const json now = held ? dragged_ : one;
            const ImVec2 at = point_of(now["at"]), s = to_screen(at);
            const ImU32 ink = owner_.particles().ink(now.value("effect", std::string()));
            emitter_places_[id] = s;
            ImVec2 corner = at;
            const bool box = now.contains("area") && now["area"].contains("box");
            if (box) {
                const auto& b = now["area"]["box"];
                const ImVec2 low(at.x + b[0].get<float>(), at.y + b[1].get<float>());
                corner = ImVec2(low.x + b[2].get<float>(), low.y + b[3].get<float>());
                d->AddRect(to_screen(low), to_screen(corner), picked ? colour::cream : ink, 0, 0,
                           px(picked ? 2.0f : 1.0f));
            } else if (now.contains("area")) {
                std::vector<ImVec2> points;
                for (const auto& p : now["area"]["poly"])
                    points.push_back(
                        to_screen({at.x + p[0].get<float>(), at.y + p[1].get<float>()}));
                d->AddPolyline(points.data(), static_cast<int>(points.size()),
                               picked ? colour::cream : ink, px(picked ? 2.0f : 1.0f),
                               ImDrawFlags_Closed);
            }
            if (now.contains("baseline") && picked) {
                const float line = now["baseline"].get<float>();
                d->AddLine(to_screen({at.x - space_.x / 12, line}),
                           to_screen({at.x + space_.x / 12, line}), colour::effect, px(1));
            }
            const ImVec2 way = now.contains("facing") ? point_of(now["facing"]) : ImVec2(0, -1);
            const float long_as = std::max(std::hypot(way.x, way.y), .001f);
            ImVec2 end(s.x + way.x / long_as * px(46), s.y + way.y / long_as * px(46));
            if (held && drag_ == drag::way)
                end = mouse;
            d->AddLine(s, end, picked ? colour::cream : faded(ink, .7f), px(picked ? 2.0f : 1.0f));
            const auto square = [&](ImVec2 p) {
                d->AddRectFilled(ImVec2(p.x - px(5), p.y - px(5)), ImVec2(p.x + px(5), p.y + px(5)),
                                 colour::cream);
            };
            const auto near_screen = [&](ImVec2 p) {
                return std::abs(p.x - mouse.x) <= hit(7) && std::abs(p.y - mouse.y) <= hit(7);
            };
            if (picked && editable) {
                emitter_ways_[id] = end;
                square(end);
                if (box)
                    square(to_screen(corner));
            }
            d->AddNgonFilled(s, px(8), ink, 4);
            d->AddNgon(s, px(8), picked ? colour::cream : colour::back, 4,
                       px(picked ? 2.5f : 1.5f));
            if (near_screen(s))
                under_emitter = id;
            if (picked || under_emitter == id)
                label(ImVec2(s.x + px(12), s.y - px(8)), id, colour::text);
            if (!pressed || !editable || adding_ || adding_emitter_ || drag_ != drag::none)
                continue;
            if (picked && near_screen(end))
                drag_ = drag::way;
            else if (picked && box && near_screen(to_screen(corner)))
                drag_ = drag::reach;
            else if (under_emitter == id)
                drag_ = drag::emitter;
            if (drag_ != drag::none) {
                chosen_.clear();
                chosen_entry_ = false;
                chosen_emitter_ = id;
                dragged_ = one;
                drag_from_ = here;
            }
        }
    if (let_go || (pressed && adding_emitter_)) {
        drag_ = drag::none;
        put_emitter(here, let_go ? let_go->name : std::string());
        ImGui::PopClipRect();
        ImGui::End();
        return;
    }

    // ---- the pointer ---------------------------------------------------------------------------
    if (pressed && drag_ == drag::none && editable && !adding_) {
        const auto grab = [&](const json& corners, drag what, std::size_t which) {
            for (std::size_t i = 0; i < corners.size(); ++i)
                if (near_point(point_of(corners[i]))) {
                    drag_ = what;
                    drag_ring_ = which;
                    drag_corner_ = i;
                    return true;
                }
            return false;
        };
        std::size_t n = 0;
        bool found = false;
        if (show_floor_)
            for (const auto& area : walkable) {
                found = found || grab(area["outline"], drag::floor, n++);
                for (const auto& hole : area.value("holes", json::array()))
                    found = found || grab(hole, drag::floor, n++);
            }
        if (show_hides_ && !found)
            for (std::size_t i = 0; i < behinds.size() && !found; ++i)
                found = grab(behinds[i]["poly"], drag::hides, i);
        if (drag_ == drag::floor)
            dragged_ = walkable;
        if (drag_ == drag::hides)
            dragged_ = behinds;
    }
    if (pressed && adding_) {
        drag_ = drag::new_box;
        drag_from_ = here;
    } else if (pressed && drag_ == drag::none) {
        chosen_ = under;
        chosen_entry_ = under_entry;
        chosen_emitter_ = under_emitter;
        if (!under_emitter.empty())
            chosen_.clear();
        steps_ = info_["clicks"].value(chosen_, json::array());
    }

    if (drag_ != drag::none) {
        drag_to_ = here;
        const bool keys = nudging_ > 0;
        const int dx = whole(keys ? nudged_.x : here.x - drag_from_.x),
                  dy = whole(keys ? nudged_.y : here.y - drag_from_.y);
        if (keys)
            nudging_ = std::max(0.0f, nudging_ - ImGui::GetIO().DeltaTime);
        const auto moved = [&](json point) {
            return json::array({point[0].get<int>() + dx, point[1].get<int>() + dy});
        };
        const auto placed = json::array({whole(here.x), whole(here.y)});
        const json* const given_off = emitter(chosen_emitter_);
        const json* was = chosen_entry_ ? entry(chosen_) : thing(chosen_);
        const json record = given_off       ? *given_off
                            : !was          ? json()
                            : chosen_entry_ ? *was
                                            : (*was)["record"];
        if (drag_ == drag::way) {
            const ImVec2 from = point_of(record["at"]);
            const json way = json::array({whole(here.x - from.x), whole(here.y - from.y)});
            if (way != json::array({0, 0}))
                dragged_["facing"] = way;
        } else if (drag_ == drag::stand)
            dragged_["walk_to"] = placed;
        else if (drag_ == drag::place || drag_ == drag::entry || drag_ == drag::emitter)
            dragged_["at"] = moved(record.value("at", json::array({0, 0})));
        else if (drag_ == drag::area) {
            if (record["area"].contains("box")) {
                auto box = record["area"]["box"];
                box[0] = box[0].get<int>() + dx;
                box[1] = box[1].get<int>() + dy;
                dragged_["area"]["box"] = box;
            } else {
                for (std::size_t i = 0; i < dragged_["area"]["poly"].size(); ++i)
                    dragged_["area"]["poly"][i] = moved(record["area"]["poly"][i]);
            }
        } else if (drag_ == drag::size || drag_ == drag::reach) {
            auto box = record["area"]["box"];
            box[2] = std::max(1, box[2].get<int>() + dx);
            box[3] = std::max(1, box[3].get<int>() + dy);
            dragged_["area"]["box"] = box;
        } else if (drag_ == drag::hides) {
            dragged_[drag_ring_]["poly"][drag_corner_] = placed;
        } else if (drag_ == drag::floor) {
            std::size_t n = 0;
            for (auto& area : dragged_) {
                if (n++ == drag_ring_)
                    area["outline"][drag_corner_] = placed;
                if (area.contains("holes"))
                    for (auto& hole : area["holes"])
                        if (n++ == drag_ring_)
                            hole[drag_corner_] = placed;
            }
        } else if (drag_ == drag::new_box) {
            d->AddRect(to_screen(drag_from_), mouse, colour::cream, 0.0f, 0, px(2));
        }
        if (keys) {
            if (nudging_ <= 0)
                put_dragged(dx, dy);
        } else if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            put_dragged(dx, dy);
        }
    }
    ImGui::PopClipRect();
    ImGui::End();
}

/// Makes what was dragged, or moved by the keys, by (`dx`, `dy`) a change.
void room_view::put_dragged(int dx, int dy) {
    const drag done = drag_;
    const json result = dragged_;
    drag_ = drag::none;
    nudging_ = 0;
    if (done == drag::new_box) {
        adding_ = false;
        const int left = whole(std::min(drag_from_.x, drag_to_.x)),
                  top = whole(std::min(drag_from_.y, drag_to_.y));
        const int w = std::abs(dx), h = std::abs(dy);
        if (w >= 4 && h >= 4) {
            std::string id;
            for (int i = 1; id.empty() || thing(id); ++i)
                id = "thing_" + std::to_string(i);
            json values{{"name", tr("rooms.new_name")},
                        {"area", {{"box", json::array({left, top, w, h})}}}};
            if (change("room.set_thing", {{"room", room_}, {"id", id}, {"values", values}}))
                select(id);
        }
        return;
    }
    if (dx == 0 && dy == 0)
        return;
    if (done == drag::floor) {
        change("room.set", {{"room", room_}, {"values", {{"walkable", result}}}});
    } else if (done == drag::hides) {
        change("room.set", {{"room", room_}, {"values", {{"walk_behinds", result}}}});
    } else if (emitter(chosen_emitter_)) {
        const char* const key = done == drag::way ? "facing" : done == drag::reach ? "area" : "at";
        if (result.contains(key))
            change("emitter.set",
                   {{"room", room_}, {"id", chosen_emitter_}, {"values", {{key, result[key]}}}});
    } else {
        const char* const key = done == drag::stand                        ? "walk_to"
                                : done == drag::area || done == drag::size ? "area"
                                                                           : "at";
        json args{{"room", room_}, {"id", chosen_}, {"values", {{key, result[key]}}}};
        if (done == drag::entry)
            args["entry"] = true;
        change("room.set_thing", args);
    }
}

void room_view::put_waiting() {
    if (nudging_ > 0 && drag_ != drag::none)
        put_dragged(whole(nudged_.x), whole(nudged_.y));
}

void room_view::take_out() {
    if (!chosen_emitter_.empty()) {
        change("emitter.remove", {{"room", room_}, {"id", chosen_emitter_}});
        return;
    }
    json args{{"room", room_}, {"id", chosen_}};
    if (chosen_entry_)
        args["entry"] = true;
    if (change("room.remove_thing", args))
        chosen_.clear();
}

void room_view::picture_keys() {
    const ImGuiIO& io = ImGui::GetIO();
    if (io.WantTextInput || io.KeyCtrl || io.KeyAlt)
        return;
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        if (drag_ == drag::none && !adding_ && !adding_emitter_) {
            chosen_.clear();
            chosen_emitter_.clear();
            chosen_entry_ = false;
            steps_ = json::array();
        }
        drag_ = drag::none;
        nudging_ = 0;
        adding_ = adding_emitter_ = false;
        return;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_Home, false))
        nearer_ = 1;
    const json* const given_off = emitter(chosen_emitter_);
    const json* const one = given_off ? given_off : chosen_entry_ ? entry(chosen_) : thing(chosen_);
    if (!one)
        return;
    const bool is_thing = !given_off && !chosen_entry_;
    const json& record = is_thing ? (*one)["record"] : *one;
    const bool own_area = is_thing && record.contains("area") && !record.contains("sprite") &&
                          !record.contains("costume");
    if (ImGui::IsKeyPressed(ImGuiKey_F, false)) {
        ImVec2 at = record.contains("at") ? point_of(record["at"]) : ImVec2(0, 0);
        if (own_area && record["area"].contains("box")) {
            const auto& box = record["area"]["box"];
            at.x += box[0].get<float>() + box[2].get<float>() / 2;
            at.y += box[1].get<float>() + box[3].get<float>() / 2;
        }
        nearer_ = std::max(nearer_, 2.0f);
        middle_ = at;
    }
    const bool can = is_thing ? movable(*one) : info_["made_by"].is_null();
    if (!can || (drag_ != drag::none && nudging_ <= 0))
        return;
    if (ImGui::IsKeyPressed(ImGuiKey_Delete, false)) {
        drag_ = drag::none;
        nudging_ = 0;
        take_out();
        return;
    }
    const auto way = [](ImGuiKey more, ImGuiKey less) {
        return static_cast<float>((ImGui::IsKeyPressed(more) ? 1 : 0) -
                                  (ImGui::IsKeyPressed(less) ? 1 : 0));
    };
    const float step = io.KeyShift ? 10 : 1;
    const ImVec2 by(way(ImGuiKey_RightArrow, ImGuiKey_LeftArrow) * step,
                    way(ImGuiKey_DownArrow, ImGuiKey_UpArrow) * step);
    if (by.x == 0 && by.y == 0)
        return;
    if (drag_ == drag::none) {
        nudged_ = {};
        dragged_ = record;
        drag_ = given_off       ? drag::emitter
                : chosen_entry_ ? drag::entry
                : own_area      ? drag::area
                                : drag::place;
    }
    nudged_ = ImVec2(nudged_.x + by.x, nudged_.y + by.y);
    nudging_ = .6f; // (keys pressed one after the other are one change)
}

const nlohmann::ordered_json& room_view::offers() {
    if (offers_.is_null()) {
        // (What keeps it from being told is said beside the step that asks.)
        const auto told = run_command(on_, "room.offers", {{"room", room_}});
        offers_ = told ? *told : json{{"trouble", told.error().message}};
    }
    return offers_;
}

bool room_view::words_fields(json& step, const std::vector<std::string>& speakers) {
    bool write = false;
    bool placed = step.contains("at");
    if (ImGui::Checkbox(tr("step.at_place").c_str(), &placed)) {
        if (placed) {
            step.erase("by");
            step["at"] = json::array({whole(space_.x / 2), whole(space_.y / 4)});
        } else {
            step.erase("at");
        }
        write = true;
    }
    if (placed) {
        write = place_field(tr("step.at"), step) || write;
    } else if (std::string by = step.value("by", std::string());
               combo(tr("step.by"), by, speakers)) {
        step["by"] = by;
        write = true;
    }
    if (step.value("do", std::string()) != "say")
        return write;
    // (A box of the pack's by its name, or one of the step's own, of which the width is edited
    // here and the rest is kept.)
    const bool own = step.contains("box") && step["box"].is_object();
    std::vector<std::string> boxes{"", "own"};
    for (const auto& one : info_["boxes"])
        boxes.push_back("=" + one.get<std::string>());
    const std::string now = own                    ? "own"
                            : step.contains("box") ? "=" + step["box"].get<std::string>()
                                                   : std::string();
    const auto shown = [](const std::string& one) {
        return one.starts_with('=') ? one.substr(1)
                                    : tr(one.empty() ? "step.box_rooms" : "step.box_own");
    };
    if (ImGui::BeginCombo(tr("step.box").c_str(), shown(now).c_str())) {
        for (const auto& one : boxes)
            if (ImGui::Selectable((shown(one) + "##" + one).c_str(), one == now) && one != now) {
                if (one.empty())
                    step.erase("box");
                else
                    step["box"] =
                        one == "own" ? json{{"w", whole(space_.x / 3)}} : json(one.substr(1));
                write = true;
            }
        ImGui::EndCombo();
    }
    if (step.contains("box") && step["box"].is_object())
        write = number_field(tr("step.box_width"), step["box"], "w") || write;
    return write;
}

bool room_view::answers_fields(json& step) {
    bool write = false;
    json& answers = step["answers"];
    std::size_t remove = answers.size();
    for (std::size_t i = 0; i < answers.size(); ++i) {
        ImGui::PushID(static_cast<int>(1000 + i));
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%d", static_cast<int>(i + 1));
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-px(40));
        std::string words = answers[i].get<std::string>();
        if (ImGui::InputText("##answer", &words))
            answers[i] = words;
        write = ImGui::IsItemDeactivatedAfterEdit() || write;
        ImGui::SameLine();
        ImGui::BeginDisabled(answers.size() < 2);
        if (ImGui::Button("x", ImVec2(-1, 0)))
            remove = i;
        ImGui::EndDisabled();
        ImGui::PopID();
    }
    if (remove < answers.size()) {
        answers.erase(remove);
        // (The answer chosen first is still the same one, or the first where it was taken out.)
        if (const int first = step.value("default", 1); first > static_cast<int>(remove))
            step["default"] = std::max(1, first - 1);
        write = true;
    }
    if (ImGui::Button(tr("step.add_answer").c_str())) {
        answers.push_back(tr("rooms.new_answer"));
        write = true;
    }
    return text_field(tr("step.answer_in"), step, "var") || write;
}

bool room_view::steps_editor(json& steps, const std::string& clicked) {
    bool write = false;
    const json set = info_["set"];
    std::vector<std::string> who{"pilot"};
    for (const auto& id : ids())
        who.push_back(id);
    std::vector<std::string> speakers = who;
    if (!clicked.empty())
        speakers.insert(speakers.begin(), "thing");
    std::size_t remove = steps.size();
    for (std::size_t i = 0; i < steps.size(); ++i) {
        json& step = steps[i];
        ImGui::PushID(static_cast<int>(i));
        ImGui::Separator();
        std::string kind = step.value("do", std::string("say"));
        ImGui::SetNextItemWidth(-px(40));
        if (combo("##do", kind, step_kinds, "step.")) {
            step = json{{"do", kind}};
            if (kind == "say" || kind == "choice" || kind == "caption")
                step["text"] = tr(kind == "choice" ? "rooms.new_question" : "rooms.new_words");
            if (kind == "choice") {
                step["answers"] = json::array({tr("rooms.new_yes"), tr("rooms.new_no")});
                step["var"] = "answer";
            }
            if (kind == "caption") {
                step["at"] = json::array({whole(space_.x / 2), whole(space_.y / 8)});
                step["align"] = "centre";
                step["ticks"] = 280;
            }
            // (With nobody to say them, the words stand at a place.)
            if ((kind == "say" || kind == "choice") && clicked.empty() &&
                std::ranges::none_of(set.value("actors", json::array()),
                                     [](const json& one) { return one.value("player", false); }))
                step["at"] = json::array({whole(space_.x / 2), whole(space_.y / 4)});
            if (kind == "face")
                step["facing"] = "s";
            if (kind == "walk")
                step["to"] = json::array({whole(space_.x / 2), whole(space_.y * 3 / 4)});
            if (kind == "state" || kind == "play" || kind == "show" || kind == "hide")
                step["of"] = clicked.empty() ? (who.size() > 1 ? who[1] : who[0]) : clicked;
            if (kind == "state")
                step["state"] = "";
            if (kind == "play")
                step["tag"] = "idle";
            if (kind == "sound")
                step["cue"] = "effect.ui.confirm";
            if (kind == "wait")
                step["ticks"] = 70;
            if (kind == "set")
                step["var"] = "used", step["to"] = 1;
            if (kind == "go" || kind == "visit")
                step["room"] = rooms_.front();
            if (kind == "action")
                step["action"] = "";
            if (kind == "talk") {
                step["with"] = clicked.empty() && who.size() > 1 ? who[1] : clicked;
                // (The first one that the room's own script lets it show, where that has a say.)
                const json talks = offers().value("talks", json::array());
                if (!offers().value("any_talk", true) && !talks.empty()) {
                    const auto& first = talks.front();
                    if (first.contains("by"))
                        step["with"] = first["by"];
                    const char* const whose = first.contains("talk") ? "talk" : "species";
                    step[whose] = first[whose];
                } else {
                    step["species"] = 2;
                }
            }
            write = kind != "state" && kind != "action";
        }
        ImGui::SameLine();
        if (ImGui::Button("x", ImVec2(-1, 0)))
            remove = i;
        const auto pick = [&](const char* key, const std::vector<std::string>& choices,
                              const std::string& label) {
            std::string value = step.value(key, std::string());
            if (combo(label, value, choices)) {
                step[key] = value;
                write = true;
            }
        };
        if (kind == "say" || kind == "choice") {
            write = text_field("##text", step, "text") || write;
            if (kind == "choice")
                write = answers_fields(step) || write;
            write = words_fields(step, speakers) || write;
        } else if (kind == "caption") {
            write = text_field("##text", step, "text") || write;
            write = place_field(tr("step.at"), step) || write;
            std::string align = step.value("align", std::string("left"));
            if (combo(tr("step.align"), align, {"left", "centre", "right"}, "step.align.")) {
                step["align"] = align;
                write = true;
            }
            write = number_field(tr("step.caption_ticks"), step, "ticks") || write;
        } else if (kind == "action") {
            if (offers().contains("trouble")) {
                warn(offers()["trouble"].get<std::string>());
            } else if (const json actions = offers().value("actions", json::array());
                       actions.empty()) {
                warn(tr("step.no_actions"));
            } else {
                // (What follows a ':' is given to the action.)
                const auto given = step.value("action", std::string());
                const auto colon = given.find(':');
                std::string name = given.substr(0, colon);
                std::string with = colon == std::string::npos ? "" : given.substr(colon + 1);
                const auto put = [&] { step["action"] = with.empty() ? name : name + ":" + with; };
                std::vector<std::string> names;
                for (const auto& one : actions)
                    names.push_back(one.get<std::string>());
                if (combo(tr("step.action_name"), name, names)) {
                    put();
                    write = true;
                }
                ImGui::BeginDisabled(name.empty());
                if (ImGui::InputText(tr("step.action_with").c_str(), &with))
                    put();
                write = ImGui::IsItemDeactivatedAfterEdit() || write;
                ImGui::EndDisabled();
            }
        } else if (kind == "face" || kind == "walk") {
            pick("who", who, tr("step.who"));
            if (kind == "face") {
                pick("facing", facings, tr("rooms.facing"));
            } else {
                int to[2]{step["to"][0].get<int>(), step["to"][1].get<int>()};
                if (ImGui::DragInt2(tr("step.to").c_str(), to))
                    step["to"] = json::array({to[0], to[1]});
                write = ImGui::IsItemDeactivatedAfterEdit() || write;
            }
        } else if (kind == "state" || kind == "play" || kind == "show" || kind == "hide") {
            pick("of", ids(), tr("step.of"));
            if (kind == "state") {
                std::vector<std::string> states;
                if (const json* of = thing(step.value("of", std::string()));
                    of && (*of)["record"].contains("states"))
                    for (const auto& [name, held] : (*of)["record"]["states"].items())
                        states.push_back(name);
                if (states.empty())
                    warn(tr("step.no_states"));
                else
                    pick("state", states, tr("step.state_name"));
            }
            if (kind == "play")
                write = text_field(tr("step.tag"), step, "tag") || write;
        } else if (kind == "sound") {
            write = text_field(tr("step.cue"), step, "cue") || write;
        } else if (kind == "wait") {
            write = number_field(tr("step.ticks"), step, "ticks") || write;
        } else if (kind == "set") {
            write = text_field(tr("step.var"), step, "var") || write;
            write = number_field(tr("step.value"), step, "to") || write;
        } else if (kind == "go" || kind == "visit") {
            pick("room", rooms_, tr("step.room"));
        } else if (kind == "talk") {
            pick("with", ids(), tr("step.with"));
            // (A room that a person's script registers shows the talks that script lets it.)
            if (!offers().value("any_talk", true)) {
                std::string has;
                for (const auto& one : offers()["talks"])
                    has +=
                        (has.empty() ? "" : ", ") +
                        (one.contains("talk") ? one["talk"].get<std::string>()
                                              : tr("step.species") + " " + one["species"].dump());
                dim(tr("step.talks_it_has", {has.empty() ? tr("rooms.nothing") : has}));
            }
            // (A conversation of a name has it in place of a species' number.)
            bool named = step.contains("talk");
            if (ImGui::Checkbox(tr("step.talk_named").c_str(), &named)) {
                if (named)
                    step.erase("species"), step["talk"] = step.value("with", std::string("clerk"));
                else
                    step.erase("talk"), step["species"] = 2;
                write = true;
            }
            if (named)
                write = text_field(tr("step.talk_name"), step, "talk") || write;
            else
                write = number_field(tr("step.species"), step, "species") || write;
        }
        // only when
        bool only = step.contains("if");
        if (ImGui::Checkbox(tr("step.only_when").c_str(), &only)) {
            if (only)
                // (Mostly asked of the answer that was just given.)
                if (const auto* const asked = choice_before(steps, i, nullptr))
                    step["if"] = {{"var", (*asked)["var"]}, {"is", 1}};
                else
                    step["if"] = {{"var", "used"}, {"is", 0}};
            else
                step.erase("if");
            write = true;
        }
        if (only) {
            json& when = step["if"];
            std::string op = "is";
            for (const char* one : {"is", "not", "at_least", "below"})
                if (when.contains(one))
                    op = one;
            write = text_field(tr("step.var"), when, "var") || write;
            std::string now = op;
            if (combo("##op", now, {"is", "not", "at_least", "below"}, "op.")) {
                when[now] = when[op];
                when.erase(op);
                op = now;
                write = true;
            }
            const std::string var = when.value("var", std::string());
            if (const auto* const asked = choice_before(steps, i, &var);
                asked && (op == "is" || op == "not")) {
                const json& answers = (*asked)["answers"];
                const int at = when.value(op, 0);
                const auto words = [&](int number) {
                    return std::to_string(number) +
                           (number >= 1 && number <= static_cast<int>(answers.size())
                                ? " " + answers[static_cast<std::size_t>(number - 1)]
                                            .get<std::string>()
                                : std::string());
                };
                if (ImGui::BeginCombo(tr("step.answer").c_str(), words(at).c_str())) {
                    for (int one = 1; one <= static_cast<int>(answers.size()); ++one)
                        if (ImGui::Selectable((words(one) + "##" + std::to_string(one)).c_str(),
                                              one == at) &&
                            one != at) {
                            when[op] = one;
                            write = true;
                        }
                    ImGui::EndCombo();
                }
            } else {
                write = number_field(tr("step.value"), when, op.c_str()) || write;
            }
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", tr("step.var_hint").c_str());
        }
        ImGui::PopID();
    }
    if (remove < steps.size()) {
        steps.erase(remove);
        write = true;
    }
    if (ImGui::Button(tr("step.add").c_str())) {
        steps.push_back({{"do", "say"}, {"text", tr("rooms.new_words")}});
        write = true;
    }
    return write;
}

/// What a thing that is a 3D model has beside what a sprite has.
void room_view::model_fields(const json& record, bool actor,
                             const std::function<void(const char*, const json&)>& put) {
    bool sized = record.contains("height");
    if (ImGui::Checkbox(tr("rooms.own_height").c_str(), &sized))
        put("height", sized ? json(std::max(8, whole(space_.y / 4))) : json());
    if (record.contains("height")) {
        json height = record["height"];
        if (whole_numbers(tr("rooms.height").c_str(), height, 1))
            put("height", height);
    }
    if (actor)
        return;
    json turn = record.value("turn", 0);
    if (whole_numbers(tr("rooms.turn").c_str(), turn, 1))
        put("turn", turn == 0 ? json() : turn);
}

/// How the room's 3D models are seen and lit, where it has any or says so.
void room_view::camera_fields(const json& set) {
    const auto of_model = [](const json& one) {
        for (const char* key : {"sprite", "costume"})
            if (one["record"].value(key, std::string()).find(':') != std::string::npos)
                return true;
        return false;
    };
    if (!set.contains("camera") && !set.contains("light") &&
        std::ranges::none_of(info_["things"], of_model))
        return;
    heading(tr("rooms.models_seen"));
    const auto numbers = [&](const char* of,
                             std::initializer_list<std::pair<const char*, int>> all) {
        for (const auto& [key, usual] : all) {
            json held = set.value(of, json::object());
            json value = held.value(key, usual);
            if (!whole_numbers(tr("rooms." + std::string(of) + "_" + key).c_str(), value, 1))
                continue;
            held[key] = value;
            change("room.set", {{"room", room_}, {"values", {{of, held}}}});
        }
    };
    // (`usual`: what it is where the set file has no such key.)
    const auto choice = [&](const char* key, const std::vector<std::string>& ways,
                            const std::string& usual = {}) {
        json held = set.value("camera", json::object());
        std::string now = held.value(key, usual);
        if (!combo(tr("rooms.camera." + std::string(key)), now, ways, "rooms.seen."))
            return;
        if (now == usual)
            held.erase(key);
        else
            held[key] = now;
        change("room.set", {{"room", room_}, {"values", {{"camera", held}}}});
    };
    const games::room::camera_record camera;
    const games::room::figure_light light;
    numbers("camera", {{"down", camera.down}, {"scale", camera.scale}, {"wide", camera.wide}});
    choice("pixels", {"", "room", "window"});
    choice("colours", {"", "palette", "full"});
    choice("walk", {"picture", "floor"}, "picture");
    numbers("light", {{"round", light.round},
                      {"up", light.up},
                      {"strength", light.strength},
                      {"everywhere", light.everywhere}});
}

void room_view::thing_inspector(const json& one) {
    const auto id = one["id"].get<std::string>();
    json record = one["record"];
    const bool actor = one["kind"] == "actor";
    const bool can = movable(one);
    ImGui::PushFont(owner_.font.bold, 17);
    ImGui::TextUnformatted(record.value("name", id).c_str());
    ImGui::PopFont();
    dim(tr(actor ? "rooms.actor_of" : "rooms.object_of", {id, room_}));
    if (one["in"] == "script")
        dim(tr("rooms.added_by_studio"));
    if (one.contains("warning"))
        warn(tr("rooms.does_nothing_long"));

    const auto put = [&](const char* key, const json& value) {
        change("room.set_thing", {{"room", room_}, {"id", id}, {"values", {{key, value}}}});
    };
    ImGui::BeginDisabled(!can);
    if (text_field(tr("rooms.name"), record, "name"))
        put("name", record["name"].get<std::string>().empty() ? json() : record["name"]);
    const char* place = actor || record.contains("sprite") ? "at" : "walk_to";
    for (const char* key : {place == std::string("at") ? "at" : "", "walk_to"}) {
        if (!*key || (actor && std::string(key) == "walk_to"))
            continue;
        if (!record.contains(key)) {
            if (ImGui::Button(tr("rooms.add_stand").c_str())) {
                const json area = record.value("area", json::object());
                json at = record.value("at", json::array({0, 0}));
                if (area.contains("box"))
                    at = json::array(
                        {at[0].get<int>() + area["box"][0].get<int>() +
                             area["box"][2].get<int>() / 2,
                         at[1].get<int>() + area["box"][1].get<int>() + area["box"][3].get<int>()});
                put("walk_to", at);
            }
            continue;
        }
        int at[2]{record[key][0].get<int>(), record[key][1].get<int>()};
        if (ImGui::DragInt2(tr(std::string("rooms.") + key).c_str(), at))
            record[key] = json::array({at[0], at[1]});
        if (ImGui::IsItemDeactivatedAfterEdit())
            put(key, record[key]);
    }
    std::string facing = record.value("facing", std::string());
    if (combo(tr("rooms.facing"), facing, facings, "facing."))
        put("facing", facing.empty() ? json() : json(facing));
    // (A sprite or a 3D model, which is named alike; what only a model has goes with it.)
    const char* const looks = actor ? "costume" : "sprite";
    std::string sprite = record.value(looks, std::string());
    std::vector<std::string> sprites;
    if (!actor)
        sprites.emplace_back();
    sprites.insert(sprites.end(), sprites_.begin(), sprites_.end());
    for (const auto& model : info_["models"])
        sprites.push_back(model.get<std::string>());
    if (combo(tr("rooms.sprite"), sprite, sprites)) {
        json values{{looks, sprite.empty() ? json() : json(sprite)}};
        if (sprite.find(':') == std::string::npos)
            for (const char* key : {"height", "origin", "turn", "held"})
                if (record.contains(key))
                    values[key] = json();
        change("room.set_thing", {{"room", room_}, {"id", id}, {"values", values}});
    }
    if (sprite.find(':') != std::string::npos)
        model_fields(record, actor, put);
    if (actor) {
        if (number_field(tr("rooms.speed"), record, "speed"))
            put("speed", record["speed"]);
    } else {
        std::string exit = !record.contains("exit") ? std::string()
                           : record["exit"].is_string()
                               ? "leave"
                               : record["exit"].value("room", std::string());
        std::vector<std::string> ways{"", "leave"};
        ways.insert(ways.end(), rooms_.begin(), rooms_.end());
        if (combo(tr("rooms.way_out"), exit, ways))
            put("exit", exit.empty()      ? json()
                        : exit == "leave" ? json("leave")
                                          : json{{"room", exit}});
        if (record.contains("states")) {
            std::vector<std::string> states;
            for (const auto& [name, held] : record["states"].items())
                states.push_back(name);
            std::string state = record.value("state", std::string("idle"));
            if (combo(tr("rooms.starts_as"), state, states))
                put("state", state);
        }
    }
    ImGui::EndDisabled();
    if (!can)
        dim(tr("rooms.made_elsewhere", {info_["made_by"].get<std::string>()}));

    heading(tr("rooms.when_clicked"));
    if (record.contains("exit")) {
        dim(tr("rooms.exit_takes_click"));
    } else {
        const auto& does = one["does"];
        if (std::find(does.begin(), does.end(), "script") != does.end())
            warn(tr("rooms.script_answers", {info_["script"]["hand"].get<std::string>()}));
        ImGui::PushID("click");
        if (steps_editor(steps_, id))
            change("room.click", {{"room", room_}, {"id", id}, {"steps", steps_}});
        ImGui::PopID();
    }
    ImGui::Dummy(px(0, 10));
    ImGui::BeginDisabled(!can);
    if (ImGui::Button(tr("rooms.remove").c_str()))
        take_out();
    ImGui::EndDisabled();
}

void room_view::entry_inspector(const json& one) {
    const auto id = one.value("id", std::string());
    json record = one;
    ImGui::PushFont(owner_.font.bold, 17);
    ImGui::TextUnformatted(id.c_str());
    ImGui::PopFont();
    dim(tr("rooms.entry_of", {room_}));
    const auto put = [&](const char* key, const json& value) {
        change("room.set_thing",
               {{"room", room_}, {"id", id}, {"entry", true}, {"values", {{key, value}}}});
    };
    ImGui::BeginDisabled(!info_["made_by"].is_null());
    int at[2]{record["at"][0].get<int>(), record["at"][1].get<int>()};
    if (ImGui::DragInt2(tr("rooms.at").c_str(), at))
        record["at"] = json::array({at[0], at[1]});
    if (ImGui::IsItemDeactivatedAfterEdit())
        put("at", record["at"]);
    std::string facing = record.value("facing", std::string());
    if (combo(tr("rooms.facing"), facing, facings, "facing."))
        put("facing", facing.empty() ? json() : json(facing));
    if (ImGui::Button(tr("rooms.remove").c_str()))
        take_out();
    ImGui::EndDisabled();
}

void room_view::emitter_inspector(const json& one) {
    const auto id = one.value("id", std::string());
    ImGui::PushFont(owner_.font.bold, 17);
    ImGui::TextUnformatted(id.c_str());
    ImGui::PopFont();
    dim(tr("particles.emitter_of", {id, room_}));
    json values = json::object();
    std::string effect = one.value("effect", std::string());
    const float room = ImGui::GetContentRegionAvail().x;
    owner_.particles().moving(effect, ImVec2(room, std::floor(room * .45f)));
    const bool can = info_["made_by"].is_null();
    ImGui::BeginDisabled(!can);
    if (owner_.particles().choice(tr("particles.effect").c_str(), effect))
        values["effect"] = effect;
    ImGui::EndDisabled();
    if (ImGui::Button(tr("particles.change").c_str()))
        owner_.resources().ask_for("particle:" + one.value("effect", std::string()));
    ImGui::BeginDisabled(!can);
    json at = one["at"];
    if (whole_numbers(tr("particles.at").c_str(), at, 2))
        values["at"] = at;
    json facing = one.value("facing", json::array({0, -1}));
    if (whole_numbers(tr("particles.facing").c_str(), facing, 2))
        values["facing"] = facing;
    const json area = one.value("area", json());
    if (area.is_object() && area.contains("poly")) {
        dim(tr("particles.area_poly", {std::to_string(area["poly"].size())}));
    } else {
        bool wide = area.is_object();
        if (ImGui::Checkbox(tr("particles.from_area").c_str(), &wide)) {
            const int side = std::max(8, whole(space_.x / 16));
            values["area"] =
                wide ? json{{"box", json::array({-side / 2, -side / 4, side, side / 2})}} : json();
        }
        if (area.is_object()) {
            json box = area["box"];
            if (whole_numbers(tr("particles.area").c_str(), box, 4))
                values["area"] = {{"box", box}};
        }
    }
    bool among = one.contains("baseline");
    if (ImGui::Checkbox(tr("particles.among").c_str(), &among))
        values["baseline"] = among ? one["at"][1] : json();
    if (one.contains("baseline")) {
        json line = one["baseline"];
        if (whole_numbers(tr("particles.baseline").c_str(), line, 1))
            values["baseline"] = line;
    }
    dim(tr("particles.baseline_note"));
    ImGui::Dummy(px(0, 6));
    const bool remove = ImGui::Button(tr("particles.remove").c_str());
    ImGui::EndDisabled();
    if (!can)
        dim(tr("particles.made_elsewhere", {info_["made_by"].get<std::string>()}));
    if (remove)
        change("emitter.remove", {{"room", room_}, {"id", id}});
    else if (!values.empty())
        change("emitter.set", {{"room", room_}, {"id", id}, {"values", values}});
}

void room_view::room_inspector() {
    const json set = info_["set"];
    ImGui::PushFont(owner_.font.bold, 17);
    ImGui::TextUnformatted(room_.c_str());
    ImGui::PopFont();
    dim(info_["file"].get<std::string>());
    const bool editable = info_["made_by"].is_null();
    if (!editable)
        warn(tr("rooms.made_elsewhere", {info_["made_by"].get<std::string>()}));
    if (info_["improved_from"].is_string()) {
        dim(tr("rooms.improved", {info_["improved_from"].get<std::string>()}));
        // (What changed is in the list of problems below.)
        if (const json merging = info_["merge"]; merging.is_object()) {
            const auto told = [&](const char* list, const char* words) {
                std::string names;
                for (const auto& one : merging[list])
                    names += (names.empty() ? "" : ", ") + one.get<std::string>();
                if (!names.empty())
                    dim(tr(words, {names}));
            };
            told("takes", "rooms.merge_changed");
            told("adds", "rooms.merge_added");
            told("takes_away", "rooms.merge_removed");
            told("conflicts", "rooms.merge_conflicts");
            if (merging["pictures"] == true)
                warn(tr("rooms.merge_pictures"));
            if (ImGui::Button(tr("rooms.merge").c_str()))
                change("room.merge", {{"room", room_}});
        }
        if (info_["generated_changed"] == true && ImGui::Button(tr("rooms.seen_new").c_str()))
            change("room.seen_new", {{"room", room_}});
    } else if (!editable || info_["changed_by_hand"] == true) {
        if (editable)
            dim(tr("rooms.changed_by_hand"));
        if (ImGui::Button(tr("rooms.improve").c_str()))
            change("room.take_over", {{"room", room_}});
        dim(tr("rooms.improve_note"));
    }
    const auto hand = info_["script"]["hand"].get<std::string>();
    dim(hand.empty() ? tr("rooms.studio_script", {info_["script"]["studio"].get<std::string>()})
                     : tr("rooms.hand_script", {hand}));
    ImGui::BeginDisabled(!editable);
    bool outline = set.value("outline", true);
    if (ImGui::Checkbox(tr("rooms.outline").c_str(), &outline))
        change("room.set",
               {{"room", room_}, {"values", {{"outline", outline ? json() : json(false)}}}});
    camera_fields(set);
    ImGui::EndDisabled();

    if (!info_["problems"].empty()) {
        heading(tr("rooms.to_look_at"));
        for (const auto& one : info_["problems"])
            warn(one.get<std::string>());
    }

    heading(tr("rooms.by_itself"));
    ImGui::PushID("triggers");
    bool write = false;
    std::size_t remove = triggers_.size();
    for (std::size_t i = 0; i < triggers_.size(); ++i) {
        json& one = triggers_[i];
        ImGui::PushID(static_cast<int>(i));
        const bool every = one.value("when", std::string()) == "every";
        ImGui::PushFont(owner_.font.bold, 0);
        ImGui::TextUnformatted(tr(every ? "rooms.every" : "rooms.on_entering").c_str());
        ImGui::PopFont();
        ImGui::SameLine();
        if (ImGui::SmallButton(tr("rooms.remove").c_str()))
            remove = i;
        if (every) {
            write = number_field(tr("step.ticks"), one, "ticks") || write;
        } else {
            std::vector<std::string> entries{""};
            for (const auto& held : set.value("entries", json::array()))
                entries.push_back(held.value("id", std::string()));
            std::string by = one.value("entry", std::string());
            if (combo(tr("rooms.by_entry"), by, entries)) {
                if (by.empty())
                    one.erase("entry");
                else
                    one["entry"] = by;
                write = true;
            }
            bool first = one.value("first", false);
            if (ImGui::Checkbox(tr("rooms.first_only").c_str(), &first)) {
                one["first"] = first;
                write = true;
            }
        }
        write = steps_editor(one["steps"], "") || write;
        ImGui::Separator();
        ImGui::PopID();
    }
    if (remove < triggers_.size()) {
        triggers_.erase(remove);
        write = true;
    }
    if (ImGui::Button(tr("rooms.add_on_entering").c_str())) {
        triggers_.push_back({{"when", "enter"}, {"steps", json::array()}});
        write = true;
    }
    same_line_if_fits(button_width(tr("rooms.add_every").c_str()));
    if (ImGui::Button(tr("rooms.add_every").c_str())) {
        triggers_.push_back({{"when", "every"}, {"ticks", 700}, {"steps", json::array()}});
        write = true;
    }
    if (write)
        change("room.triggers", {{"room", room_}, {"triggers", triggers_}});
    ImGui::PopID();

    heading(tr("rooms.copy"));
    ImGui::InputTextWithHint("##copy", tr("rooms.copy_hint").c_str(), &copy_name_);
    same_line_if_fits(button_width(tr("rooms.copy_button").c_str()));
    if (ImGui::Button(tr("rooms.copy_button").c_str()) &&
        change("room.copy", {{"room", room_}, {"to", copy_name_}})) {
        const auto name = copy_name_;
        copy_name_.clear();
        open(name);
    }
    dim(tr("rooms.copy_note"));
}

void room_view::inspector_panel() {
    ImGui::Begin(panel("room_inspector").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    if (owner_.resources().inspecting()) {
        owner_.resources().inspector();
        ImGui::End();
        return;
    }
    if (info_.is_object()) {
        item_width_beside(110);
        // (Copies: a change reads the room again while the panel is drawn.)
        if (const json* const gives = emitter(chosen_emitter_)) {
            const json held = *gives;
            ImGui::PushID("emitter");
            emitter_inspector(held);
            ImGui::PopID();
        } else if (const json* one = chosen_entry_ ? entry(chosen_) : thing(chosen_)) {
            const json held = *one;
            ImGui::PushID(chosen_.c_str());
            if (chosen_entry_)
                entry_inspector(held);
            else
                thing_inspector(held);
            ImGui::PopID();
        } else {
            room_inspector();
        }
        ImGui::PopItemWidth();
    }
    ImGui::End();
}

} // namespace starspeed::studio
