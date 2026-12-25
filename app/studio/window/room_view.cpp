#include "studio/window/room_view.h"

#include "studio/window/app.h"
#include "studio/window/strings.h"
#include "wide/formats/png_read.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <iterator>
#include <system_error>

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

/// A window's name: its words, and an id that stays the same in every language.
std::string titled(const char* which) {
    return tr(std::string("panel.") + which) + "###" + which;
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
    ImGui::Dummy(ImVec2(0, 4));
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
const std::vector<std::string> step_kinds{"say",   "face", "walk", "state", "play",  "show", "hide",
                                          "sound", "wait", "set",  "go",    "leave", "talk"};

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
        chosen_entry_ = false;
        SDL_DestroyTexture(picture_);
        picture_ = nullptr;
    }
    read();
}

void room_view::select(const std::string& id) {
    chosen_ = id;
    chosen_entry_ = !thing(id) && entry(id);
    steps_ = info_.is_object() ? info_["clicks"].value(id, json::array()) : json::array();
}

void room_view::read() {
    info_ = json();
    trouble_.clear();
    stale_ = true;
    clicked_picture_ = false;
    drag_ = drag::none;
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
}

bool room_view::load_picture(const std::string& path) {
    std::ifstream in(path_of(path), std::ios::binary);
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(in),
                                          std::istreambuf_iterator<char>()};
    const auto read = formats::decode_png(bytes);
    if (!read || read->format != content::pixel_format::rgba8)
        return false;
    SDL_DestroyTexture(picture_);
    picture_w_ = read->width;
    picture_h_ = read->height;
    picture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC,
                                 picture_w_, picture_h_);
    if (!picture_)
        return false;
    SDL_UpdateTexture(picture_, nullptr, read->pixels.data(), picture_w_ * 4);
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
    const auto made = owner_.run("room.try", args, false);
    if (made)
        load_picture(utf8(out));
    else
        trouble_ = owner_.hint();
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

void room_view::frame(const ImVec2& at, const ImVec2& size, bool reset) {
    ImGui::SetNextWindowPos(at);
    ImGui::SetNextWindowSize(size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4, 2));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, colour::back);
    ImGui::Begin("##roomhost", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
    const ImGuiID space = ImGui::GetID("roomdock");
    if (reset || !ImGui::DockBuilderGetNode(space)) {
        ImGui::DockBuilderRemoveNode(space);
        ImGui::DockBuilderAddNode(space, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(space, size);
        ImGuiID middle = space;
        const ImGuiID left =
            ImGui::DockBuilderSplitNode(middle, ImGuiDir_Left, 250 / size.x, nullptr, &middle);
        const ImGuiID right = ImGui::DockBuilderSplitNode(middle, ImGuiDir_Right,
                                                          372 / (size.x - 250), nullptr, &middle);
        ImGui::DockBuilderDockWindow(titled("things").c_str(), left);
        ImGui::DockBuilderDockWindow(titled("room").c_str(), middle);
        ImGui::DockBuilderDockWindow(titled("room_inspector").c_str(), right);
        ImGui::DockBuilderFinish(space);
    }
    ImGui::DockSpace(space, ImVec2(0, 0), ImGuiDockNodeFlags_NoWindowMenuButton);
    ImGui::End();
    things_panel();
    inspector_panel();
    picture_panel();
}

void room_view::things_panel() {
    ImGui::Begin(titled("things").c_str());
    ImGui::SetNextItemWidth(-1);
    std::string room = room_;
    if (combo("##room", room, rooms_) && room != room_)
        open(room);
    if (info_.is_object()) {
        heading(tr("rooms.things"));
        for (const auto& one : info_["things"]) {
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
                ImGui::SameLine(
                    std::max(ImGui::CalcTextSize(name.c_str()).x + 16,
                             ImGui::GetWindowWidth() - ImGui::CalcTextSize(note.c_str()).x - 14));
                ImGui::TextUnformatted(note.c_str());
            }
            if (one.contains("warning"))
                ImGui::PopStyleColor();
        }
        heading(tr("rooms.entries"));
        for (const auto& one : info_["set"].value("entries", json::array())) {
            const auto id = one.value("id", std::string());
            if (ImGui::Selectable((id + "##entry").c_str(), chosen_entry_ && chosen_ == id)) {
                chosen_ = id;
                chosen_entry_ = true;
            }
        }
        ImGui::Dummy(ImVec2(0, 8));
        if (ImGui::Button(tr("rooms.add_thing").c_str(), ImVec2(-1, 0)))
            adding_ = true;
        if (ImGui::Button(tr("rooms.the_room").c_str(), ImVec2(-1, 0))) {
            chosen_.clear();
            chosen_entry_ = false;
        }
    }
    ImGui::End();
}

void room_view::picture_panel() {
    ImGui::Begin(titled("room").c_str(), nullptr, ImGuiWindowFlags_NoScrollbar);
    if (info_.is_null()) {
        dim(room_.empty() ? tr("rooms.none") : trouble_);
        ImGui::End();
        return;
    }
    ImGui::Checkbox(tr("rooms.show_floor").c_str(), &show_floor_);
    ImGui::SameLine();
    ImGui::Checkbox(tr("rooms.show_things").c_str(), &show_things_);
    ImGui::SameLine();
    ImGui::Checkbox(tr("rooms.show_hides").c_str(), &show_hides_);
    ImGui::SameLine(0, 20);
    ImGui::BeginDisabled(chosen_.empty() || chosen_entry_);
    if (ImGui::Button(tr("rooms.show_click").c_str())) {
        clicked_picture_ = true;
        stale_ = true;
    }
    ImGui::EndDisabled();
    if (clicked_picture_) {
        ImGui::SameLine();
        if (ImGui::Button(tr("rooms.show_room").c_str())) {
            clicked_picture_ = false;
            stale_ = true;
        }
    }
    if (adding_)
        warn(tr("rooms.draw_box"));
    if (!trouble_.empty())
        warn(trouble_);
    refresh_picture();

    const ImVec2 room = ImGui::GetContentRegionAvail();
    const float scale = std::max(0.01f, std::min(room.x / space_.x, room.y / space_.y));
    const ImVec2 shown(space_.x * scale, space_.y * scale);
    const ImVec2 cursor = ImGui::GetCursorScreenPos();
    const ImVec2 origin(std::floor(cursor.x + (room.x - shown.x) / 2), std::floor(cursor.y));
    const auto to_screen = [&](ImVec2 p) {
        return ImVec2(origin.x + p.x * scale, origin.y + p.y * scale);
    };
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const ImVec2 here((mouse.x - origin.x) / scale, (mouse.y - origin.y) / scale);
    ImDrawList* const d = ImGui::GetWindowDrawList();
    if (picture_)
        d->AddImage(reinterpret_cast<ImTextureID>(picture_), origin,
                    ImVec2(origin.x + shown.x, origin.y + shown.y));
    ImGui::SetCursorScreenPos(origin);
    ImGui::InvisibleButton("##picture", ImVec2(std::max(shown.x, 1.f), std::max(shown.y, 1.f)));
    const bool pressed = ImGui::IsItemClicked();
    const json set = info_["set"];
    const bool editable = info_["made_by"].is_null();
    // (A floor drawn in Tiled, or made by a generator, is changed there.)
    const auto near_point = [&](ImVec2 p) {
        const ImVec2 s = to_screen(p);
        return std::abs(s.x - mouse.x) <= 7 && std::abs(s.y - mouse.y) <= 7;
    };

    // ---- the floor and what hides ------------------------------------------------------------
    const auto ring = [&](const json& corners, ImU32 ink) {
        std::vector<ImVec2> points;
        for (const auto& one : corners)
            points.push_back(to_screen(point_of(one)));
        d->AddPolyline(points.data(), static_cast<int>(points.size()), ink, 2.0f,
                       ImDrawFlags_Closed);
        if (editable)
            for (const auto& p : points)
                d->AddRectFilled(ImVec2(p.x - 3, p.y - 3), ImVec2(p.x + 3, p.y + 3), ink);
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
        d->AddRectFilled(at, ImVec2(at.x + size.x + 8, at.y + size.y + 2), faded(colour::back, .8f),
                         3);
        d->AddText(ImVec2(at.x + 4, at.y + 1), ink, words.c_str());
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
            d->AddRect(to_screen(low), to_screen(high), ink, 3.0f, 0, picked ? 2.0f : 1.0f);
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
                d->AddRectFilled(ImVec2(corner.x - 5, corner.y - 5),
                                 ImVec2(corner.x + 5, corner.y + 5), colour::cream);
            }
            if (record.contains("walk_to")) {
                const ImVec2 stand = to_screen(point_of(record["walk_to"]));
                d->AddEllipse(stand, ImVec2(14, 6), colour::teal, 0, 0, 2);
                d->AddCircleFilled(stand, 3, colour::teal);
                label(ImVec2(stand.x + 16, stand.y - 8), tr("rooms.stands"), colour::teal);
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
        d->AddTriangleFilled(ImVec2(s.x, s.y), ImVec2(s.x - 7, s.y - 12), ImVec2(s.x + 7, s.y - 12),
                             picked ? colour::cream : colour::sound);
        if (picked || near_point(at))
            label(ImVec2(s.x + 8, s.y - 16), id, colour::sound);
        if (near_point(at))
            under = id, under_entry = true;
        if (picked && pressed && editable && near_point(at) && !adding_) {
            drag_ = drag::entry;
            dragged_ = one;
            drag_from_ = here;
        }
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
        steps_ = info_["clicks"].value(chosen_, json::array());
    }

    if (drag_ != drag::none) {
        drag_to_ = here;
        const int dx = whole(here.x - drag_from_.x), dy = whole(here.y - drag_from_.y);
        const auto moved = [&](json point) {
            return json::array({point[0].get<int>() + dx, point[1].get<int>() + dy});
        };
        const auto placed = json::array({whole(here.x), whole(here.y)});
        const json* was = chosen_entry_ ? entry(chosen_) : thing(chosen_);
        const json record = !was ? json() : chosen_entry_ ? *was : (*was)["record"];
        if (drag_ == drag::stand)
            dragged_["walk_to"] = placed;
        else if (drag_ == drag::place || drag_ == drag::entry)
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
        } else if (drag_ == drag::size) {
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
            d->AddRect(to_screen(drag_from_), mouse, colour::cream, 0.0f, 0, 2.0f);
        }
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            const drag done = drag_;
            const json result = dragged_;
            drag_ = drag::none;
            const bool moved_at_all = dx != 0 || dy != 0;
            if (done == drag::new_box) {
                adding_ = false;
                const int left = whole(std::min(drag_from_.x, here.x)),
                          top = whole(std::min(drag_from_.y, here.y));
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
            } else if (moved_at_all && done == drag::floor) {
                change("room.set", {{"room", room_}, {"values", {{"walkable", result}}}});
            } else if (moved_at_all && done == drag::hides) {
                change("room.set", {{"room", room_}, {"values", {{"walk_behinds", result}}}});
            } else if (moved_at_all) {
                const char* key = done == drag::stand                        ? "walk_to"
                                  : done == drag::area || done == drag::size ? "area"
                                                                             : "at";
                json args{{"room", room_}, {"id", chosen_}, {"values", {{key, result[key]}}}};
                if (done == drag::entry)
                    args["entry"] = true;
                change("room.set_thing", args);
            }
        }
    }
    ImGui::End();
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
        ImGui::SetNextItemWidth(-40);
        if (combo("##do", kind, step_kinds, "step.")) {
            step = json{{"do", kind}};
            if (kind == "say")
                step["text"] = tr("rooms.new_words");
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
            if (kind == "go")
                step["room"] = rooms_.front();
            if (kind == "talk")
                step["with"] = clicked, step["species"] = 2;
            write = kind != "state";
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
        if (kind == "say") {
            pick("by", speakers, tr("step.by"));
            write = text_field("##text", step, "text") || write;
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
        } else if (kind == "go") {
            pick("room", rooms_, tr("step.room"));
        } else if (kind == "talk") {
            pick("with", ids(), tr("step.with"));
            write = number_field(tr("step.species"), step, "species") || write;
        }
        // only when
        bool only = step.contains("if");
        if (ImGui::Checkbox(tr("step.only_when").c_str(), &only)) {
            if (only)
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
            write = number_field(tr("step.value"), when, op.c_str()) || write;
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
    if (actor) {
        if (number_field(tr("rooms.speed"), record, "speed"))
            put("speed", record["speed"]);
    } else {
        std::string sprite = record.value("sprite", std::string());
        std::vector<std::string> sprites{""};
        sprites.insert(sprites.end(), sprites_.begin(), sprites_.end());
        if (combo(tr("rooms.sprite"), sprite, sprites))
            put("sprite", sprite.empty() ? json() : json(sprite));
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
    ImGui::Dummy(ImVec2(0, 10));
    ImGui::BeginDisabled(!can);
    if (ImGui::Button(tr("rooms.remove").c_str()) &&
        change("room.remove_thing", {{"room", room_}, {"id", id}}))
        chosen_.clear();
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
    if (ImGui::Button(tr("rooms.remove").c_str()) &&
        change("room.remove_thing", {{"room", room_}, {"id", id}, {"entry", true}}))
        chosen_.clear();
    ImGui::EndDisabled();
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
    ImGui::SameLine();
    if (ImGui::Button(tr("rooms.add_every").c_str())) {
        triggers_.push_back({{"when", "every"}, {"ticks", 700}, {"steps", json::array()}});
        write = true;
    }
    if (write)
        change("room.triggers", {{"room", room_}, {"triggers", triggers_}});
    ImGui::PopID();

    heading(tr("rooms.copy"));
    ImGui::InputTextWithHint("##copy", tr("rooms.copy_hint").c_str(), &copy_name_);
    ImGui::SameLine();
    if (ImGui::Button(tr("rooms.copy_button").c_str()) &&
        change("room.copy", {{"room", room_}, {"to", copy_name_}})) {
        const auto name = copy_name_;
        copy_name_.clear();
        open(name);
    }
    dim(tr("rooms.copy_note"));
}

void room_view::inspector_panel() {
    ImGui::Begin(titled("room_inspector").c_str());
    if (info_.is_object()) {
        ImGui::PushItemWidth(-110);
        // (Copies: a change reads the room again while the panel is drawn.)
        if (const json* one = chosen_entry_ ? entry(chosen_) : thing(chosen_)) {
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
