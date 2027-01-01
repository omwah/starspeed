// The Talk workspace's panels other than the graph.

#include "studio/window/talk_view.h"

#include "studio/core/strings.h"
#include "studio/window/resource_panel.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <system_error>
#include <tuple>

namespace starspeed::studio {

namespace fs = std::filesystem;

namespace {

std::string utf8(const fs::path& path) {
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

ImVec4 ink(ImU32 colour) {
    return ImGui::ColorConvertU32ToFloat4(colour);
}

void dim(const std::string& words) {
    ImGui::PushStyleColor(ImGuiCol_Text, colour::dim);
    ImGui::TextWrapped("%s", words.c_str());
    ImGui::PopStyleColor();
}

void heading(const fonts& font, const std::string& words) {
    ImGui::Dummy(px(0, 4));
    ImGui::PushFont(font.bold, 0);
    ImGui::TextUnformatted(words.c_str());
    ImGui::PopFont();
    ImGui::Separator();
}

bool contains(const std::string& in, const std::string& find) {
    return find.empty() ||
           std::search(in.begin(), in.end(), find.begin(), find.end(), [](char a, char b) {
               return std::tolower(static_cast<unsigned char>(a)) ==
                      std::tolower(static_cast<unsigned char>(b));
           }) != in.end();
}

/// Names with commas between, as a list of texts (null: none).
json names_of(const std::string& typed) {
    json out = json::array();
    std::string one;
    for (const char c : typed + ",")
        if (c == ',') {
            if (!one.empty())
                out.push_back(one);
            one.clear();
        } else if (c != ' ') {
            one += c;
        }
    return out.empty() ? json() : out;
}

std::string with_commas(const json& names) {
    std::string out;
    for (const auto& one : names)
        if (one.is_string())
            out += (out.empty() ? "" : ", ") + one.get<std::string>();
    return out;
}

/// What is typed as a list of rules (empty: none). No value where it is not a JSON list.
std::optional<json> list_of(const std::string& typed) {
    if (typed.find_first_not_of(" \n\t") == std::string::npos)
        return json();
    json value = json::parse(typed, nullptr, false);
    if (!value.is_array())
        return std::nullopt;
    return value;
}

/// A target as the window names it.
std::string shown_target(const std::string& target) {
    if (target.empty() || target == "$end")
        return tr("talk.ends");
    if (target == "$previous")
        return tr("talk.back");
    return target;
}

} // namespace

talk_view::~talk_view() {
    SDL_DestroyTexture(picture_.held);
}

json talk_view::values() const {
    json out = json::object();
    for (const auto& [name, typed] : values_) {
        if (typed.empty())
            continue;
        char* end = nullptr;
        const long long number = std::strtoll(typed.c_str(), &end, 10);
        if (*end == '\0')
            out[name] = number;
        else
            out[name] = typed;
    }
    return out;
}

const json* talk_view::state(const std::string& name) const {
    if (shown_.contains("states"))
        for (const auto& one : shown_["states"])
            if (one.value("name", std::string()) == name)
                return &one;
    return nullptr;
}

void talk_view::reload() {
    read_ = true;
    const auto listed = [this] {
        return std::ranges::any_of(
            talks_, [this](const json& one) { return one.value("talk", std::string()) == name_; });
    };
    const bool was_listed = listed();
    talks_ = json::array();
    if (const auto found = app_.run("talk.list", json::object(), false))
        talks_ = found->value("talks", json::array());
    // (One made and then undone is there no more.)
    if (was_listed && !listed())
        name_.clear(), state_.clear();
    if (name_.empty() && !talks_.empty())
        name_ = talks_[0].value("talk", std::string());
    talk_.reset();
    trouble_.clear();
    shown_ = json::object();
    warnings_ = json::array();
    captions_.clear();
    boxes_.clear();
    stage_.reset();
    stage_trouble_.clear();
    unplayable_.clear();
    judged_.reset();
    picture_stale_ = true;
    graph_time_.reset();
    words_time_.reset();
    if (name_.empty())
        return;
    auto loaded = talk::load(app_.on_.pack, name_);
    if (!loaded) {
        trouble_ = loaded.error().message;
        app_.tell(trouble_);
        return;
    }
    talk_ = std::move(*loaded);
    shown_ = talk::describe(*talk_);
    shown_["entries"] = talk::entries_of(app_.on_.pack, name_);
    warnings_ = talk::warnings(app_.on_.pack, *talk_);
    for (const auto& one : shown_["states"])
        if (one.contains("text"))
            captions_[one.value("name", std::string())] =
                talk::captions_of(app_.on_.pack, *talk_, one.value("text", std::string()));
    if (at_opening_ || !state(state_))
        to_opening();
    std::error_code error;
    if (const auto at = fs::last_write_time(app_.on_.pack.dir() / talk_->at.graph_file, error);
        !error)
        graph_time_ = at;
    if (const auto at = fs::last_write_time(app_.on_.pack.dir() / talk_->at.words_file, error);
        !error)
        words_time_ = at;
    play();
}

void talk_view::to_opening() {
    state_.clear();
    at_opening_ = true;
    const auto played = talk::play(*talk_, {{}, values(), {}});
    if (played && !(*played)["steps"].empty())
        state_ = (*played)["steps"][0].value("state", std::string());
    caption_ = -1;
}

void talk_view::watch_files() {
    const auto now = std::chrono::steady_clock::now();
    if (!talk_ || now - watched_ < std::chrono::milliseconds(700))
        return;
    watched_ = now;
    std::error_code graph_error, words_error;
    const auto graph_at =
        fs::last_write_time(app_.on_.pack.dir() / talk_->at.graph_file, graph_error);
    const auto words_at =
        fs::last_write_time(app_.on_.pack.dir() / talk_->at.words_file, words_error);
    if ((!graph_error && graph_time_ && graph_at != *graph_time_) ||
        (!words_error && words_time_ && words_at != *words_time_)) {
        reload();
        app_.hint_ = tr("talk.hint.changed_outside");
        app_.hint_bad_ = false;
    }
}

void talk_view::open(const std::string& name, const std::string& state) {
    if (name != name_) {
        name_ = name;
        values_.clear();
        scroll_ = {24, 24};
    }
    state_ = state;
    at_opening_ = false; // (a state named is kept; with none, the opening is found)
    caption_ = -1;
    frame_state_ = !state.empty();
    reload();
}

void talk_view::select(const std::string& name) {
    if (!state(name))
        return;
    state_ = name;
    at_opening_ = false;
    caption_ = -1;
    picture_stale_ = true;
    play();
}

void talk_view::play() {
    played_ = json::object();
    if (!talk_ || state_.empty())
        return;
    const auto done = talk::play(*talk_, {state_, values(), {}});
    if (done)
        played_ = *done;
    else
        app_.tell(done.error().message);
}

void talk_view::take(int pick) {
    if (!talk_)
        return;
    const auto done = talk::play(*talk_, {state_, values(), {pick}});
    if (!done) {
        app_.tell(done.error().message);
        return;
    }
    // (What taking it did to the values is kept, so that the talk goes on as it would.)
    for (const auto& [name, value] : (*done)["values"].items()) {
        const std::string now = value.is_string() ? value.get<std::string>() : value.dump();
        if (values_.contains(name) || (now != "0" && !now.empty()))
            values_[name] = now;
    }
    const auto& steps = (*done)["steps"];
    if (steps.size() > 1 && steps[1].contains("state")) {
        select(steps[1]["state"].get<std::string>());
        frame_state_ = true;
    } else {
        app_.hint_ = tr("talk.hint.ended");
        app_.hint_bad_ = false;
        play();
        picture_stale_ = true;
    }
}

bool talk_view::change(const std::string& command, json args) {
    args["talk"] = name_;
    if (!app_.run(command, args))
        return false;
    const auto typed = app_.last_command_;
    reload();
    app_.last_command_ = typed;
    app_.can_undo_ = true;
    app_.scene_stale_ = true;
    app_.hint_ = tr("hint.changed");
    app_.hint_bad_ = false;
    return true;
}

bool talk_view::field(const char* id, std::string& text, bool many_lines) {
    const std::string key = name_ + "/" + state_ + "/" + std::to_string(ImGui::GetID(id));
    std::string held = editing_id_ == key ? editing_ : text;
    ImGui::SetNextItemWidth(-1);
    if (many_lines)
        ImGui::InputTextMultiline(id, &held, ImVec2(-1, ImGui::GetTextLineHeight() * 6),
                                  ImGuiInputTextFlags_WordWrap);
    else
        ImGui::InputText(id, &held);
    if (ImGui::IsItemActive()) {
        editing_id_ = key;
        editing_ = held;
    }
    const bool done = ImGui::IsItemDeactivatedAfterEdit();
    if (ImGui::IsItemDeactivated() && editing_id_ == key)
        editing_id_.clear();
    if (done && held != text) {
        text = held;
        return true;
    }
    return false;
}

void talk_view::frame() {
    if (!read_)
        reload();
    watch_files();
    // (The inspector first: a field being typed in is left by a click in another panel, and what
    // was typed is taken before that panel chooses another state.)
    inspector();
    browser();
    graph();
    lines();
    preview();
}

void talk_view::arrange(ImGuiID space, ImVec2 size) {
    ImGuiID middle = space;
    const ImGuiID left = ImGui::DockBuilderSplitNode(
        middle, ImGuiDir_Left, panel_px(270, size.x) / size.x, nullptr, &middle);
    ImGuiID right = ImGui::DockBuilderSplitNode(
        middle, ImGuiDir_Right, panel_px(460, size.x) / (size.x - panel_px(270, size.x)), nullptr,
        &middle);
    const ImGuiID bottom =
        ImGui::DockBuilderSplitNode(middle, ImGuiDir_Down, .32f, nullptr, &middle);
    const ImGuiID under =
        ImGui::DockBuilderSplitNode(right, ImGuiDir_Down, .58f, nullptr, &right);
    resource_panel::dock(left, workspace::talk, "talks");
    ImGui::DockBuilderDockWindow(panel("graph").c_str(), middle);
    ImGui::DockBuilderDockWindow(panel("words").c_str(), bottom);
    ImGui::DockBuilderDockWindow(panel("call").c_str(), right);
    ImGui::DockBuilderDockWindow(panel("line").c_str(), under);
}

void talk_view::new_talk() {
    if (ImGui::Button(tr("talk.new_talk").c_str())) {
        new_name_.clear();
        new_words_.clear();
        new_speaker_.clear();
        ImGui::OpenPopup("new_talk");
    }
    bool add = false;
    if (ImGui::BeginPopup("new_talk")) {
        for (const auto& [id, hint, text] : {std::tuple{"##name", "talk.new_talk_name", &new_name_},
                                             {"##speaker", "talk.new_speaker", &new_speaker_},
                                             {"##words", "talk.new_words", &new_words_}}) {
            ImGui::SetNextItemWidth(px(320));
            ImGui::InputTextWithHint(id, tr(hint).c_str(), text);
        }
        if (ImGui::Button(tr("talk.add").c_str())) {
            add = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (!add)
        return;
    json args{{"talk", new_name_}, {"text", new_words_}};
    if (!new_speaker_.empty())
        args["speaker"] = new_speaker_;
    if (!app_.run("talk.create", args))
        return;
    const auto typed = app_.last_command_;
    open(new_name_);
    reload();
    app_.last_command_ = typed;
    app_.can_undo_ = true;
    app_.hint_ = tr("talk.hint.made");
    app_.hint_bad_ = false;
}

json talk_view::look_fields() {
    const json look = shown_.value("look", json::object());
    const json keys = look.value("keys", json::object());
    const std::string sprite = keys.value("sprite", std::string());
    if (sprite.empty() && look.value("sprites", json::array()).empty() &&
        look.value("models", json::array()).empty())
        return {};
    json out;
    heading(app_.font, tr("talk.look.title"));
    dim(tr("talk.look.sprite"));
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##sprite",
                          sprite.empty() ? tr("talk.look.none").c_str() : sprite.c_str())) {
        for (const char* list : {"sprites", "models"})
            for (const auto& name : look.value(list, json::array()))
                if (const auto one = name.get<std::string>();
                    ImGui::Selectable(one.c_str(), one == sprite) && one != sprite) {
                    out = {{"sprite", one}};
                    // (What the old one played and how it looked may be nothing of the new one's.)
                    for (const char* key : {"idle", "talk", "expression"})
                        if (keys.contains(key))
                            out[key] = json();
                }
        ImGui::EndCombo();
    }
    if (sprite.find(':') == std::string::npos)
        return out;
    dim(tr("talk.look.expression"));
    if (const auto picked = look_combo("##face", keys.value("expression", std::string())))
        out = {{"expression", picked->empty() ? json() : json(*picked)}};
    const auto number = [&](const char* of, const char* key) {
        json held = *of ? keys.value(of, json::object()) : keys;
        std::string text = held.contains(key) ? held.at(key).dump() : std::string();
        const std::string named = (*of ? std::string(of) + "." : std::string()) + key;
        dim(tr("talk.look." + named));
        if (!field(("##" + named).c_str(), text))
            return;
        const auto typed = json::parse(text.empty() ? "null" : text, nullptr, false);
        if (!typed.is_null() && !typed.is_number_integer()) {
            app_.tell(tr("talk.look.not_a_number"));
            return;
        }
        if (!*of) {
            out = {{key, typed}};
            // (One with a height has a place: in the middle of its foot, to begin with.)
            if (std::string_view(key) == "height" && !typed.is_null() && !keys.contains("at")) {
                const json space = keys.value("space", json::array({320, 200}));
                out["space"] = space;
                out["at"] = {space[0].get<int>() / 2, space[1]};
            }
            return;
        }
        held.erase(key);
        if (!typed.is_null())
            held[key] = typed;
        out = {{of, held.empty() ? json() : held}};
    };
    number("", "height");
    number("", "turn");
    if (!keys.contains("height"))
        number("camera", "zoom");
    for (const char* key : {"down", "wide"})
        number("camera", key);
    json camera = keys.value("camera", json::object());
    bool sharp = camera.value("pixels", std::string()) == "window";
    if (ImGui::Checkbox(tr("talk.look.camera.pixels").c_str(), &sharp)) {
        camera.erase("pixels");
        if (sharp)
            camera["pixels"] = "window";
        out = {{"camera", camera.empty() ? json() : camera}};
    }
    for (const char* key : {"round", "up", "strength", "everywhere"})
        number("light", key);
    return out;
}

std::optional<std::string> talk_view::look_combo(const char* id, const std::string& now) const {
    std::optional<std::string> picked;
    const auto own = tr("talk.expression.none");
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo(id, now.empty() ? own.c_str() : now.c_str())) {
        if (ImGui::Selectable(own.c_str(), now.empty()) && !now.empty())
            picked = "";
        for (const auto& look :
             shown_.value("look", json::object()).value("expressions", json::array()))
            if (const auto name = look.get<std::string>();
                ImGui::Selectable(name.c_str(), name == now) && name != now)
                picked = name;
        ImGui::EndCombo();
    }
    return picked;
}

void talk_view::entry_fields() {
    heading(app_.font, tr("talk.entry"));
    // At most one change a frame: it is made after the fields are drawn.
    std::string command;
    json args = json::object();
    std::string speaker = talk_->speaker;
    dim(tr("talk.entry.speaker"));
    if (field("##speaker", speaker))
        command = "talk.set_speaker", args = {{"text", speaker}};
    for (const auto& one : shown_.value("entries", json::array())) {
        const auto place = one.value("entry", 0);
        const json held = one.value("values", json::object());
        ImGui::PushID(place);
        if (ImGui::TreeNodeEx("##entry", ImGuiTreeNodeFlags_None, "%s",
                              tr("talk.entry.of", {std::to_string(place)}).c_str())) {
            for (const char* key : {"name", "species", "cluster", "pan", "terrain",
                                    "terrain_number", "ship_terrain", "font"}) {
                const bool whole = talk::entry_key_is_number(key);
                std::string text;
                if (held.contains(key))
                    text = held.at(key).is_string() ? held.at(key).get<std::string>()
                                                    : held.at(key).dump();
                dim(tr(std::string("talk.entry.") + key));
                if (!field((std::string("##") + key).c_str(), text))
                    continue;
                json value;
                if (!text.empty()) {
                    value = text;
                    if (const auto typed = json::parse(text, nullptr, false);
                        whole && typed.is_number_integer())
                        value = typed;
                }
                json values{{key, value}};
                // (A name and a species stand in place of each other. A species' entry may have a
                // name too, which is a note: it stays.)
                if (!text.empty() && std::string_view(key) == "name" && held.contains("species"))
                    values["species"] = json();
                if (!text.empty() && std::string_view(key) == "species" &&
                    !held.contains("species"))
                    values["name"] = json();
                command = "talk.set_entry", args = {{"entry", place}, {"values", values}};
            }
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
    ImGui::PushID("look");
    if (const auto look = look_fields(); !look.is_null())
        command = "talk.set_look", args = {{"values", look}};
    ImGui::PopID();
    if (!command.empty())
        change(command, args);
}

void talk_view::browser() {
    ImGui::Begin(panel("talks").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##find", tr("talk.find").c_str(), &find_);
    heading(app_.font, tr("talk.conversations"));
    new_talk();
    std::string open_it;
    for (const auto& one : talks_) {
        const auto name = one.value("talk", std::string());
        const auto speaker = one.value("speaker", name);
        if (!contains(name, find_) && !contains(speaker, find_))
            continue;
        ImGui::PushStyleColor(ImGuiCol_Text, name == name_ ? colour::cream : colour::text);
        if (ImGui::Selectable((speaker + "##" + name).c_str(), name == name_) && name != name_)
            open_it = name;
        ImGui::PopStyleColor();
    }
    if (!open_it.empty()) {
        open(open_it);
        ImGui::End();
        return;
    }
    if (!talk_) {
        dim(talks_.empty() ? tr("talk.none") : trouble_);
        ImGui::End();
        return;
    }

    entry_fields();
    if (!talk_) { // (the change left it so)
        ImGui::End();
        return;
    }

    heading(app_.font, tr("talk.try"));
    dim(tr("talk.try_words"));
    bool changed = false;
    for (const auto& variable : shown_["variables"]) {
        const auto name = variable.get<std::string>();
        ImGui::PushID(name.c_str());
        ImGui::SetNextItemWidth(px(52));
        std::string typed = values_.contains(name) ? values_[name] : std::string();
        if (ImGui::InputTextWithHint("##v", "0", &typed)) {
            values_[name] = typed;
            changed = true;
        }
        ImGui::SameLine();
        ImGui::TextUnformatted(name.c_str());
        ImGui::PopID();
    }
    if (ImGui::Button(tr("talk.reset_values").c_str())) {
        values_.clear();
        changed = true;
    }
    if (changed) {
        if (at_opening_)
            to_opening();
        play();
        picture_stale_ = true;
    }

    heading(app_.font, tr("talk.checks"));
    if (warnings_.empty())
        ImGui::TextColored(ink(colour::sound), "%s", tr("talk.checks_good").c_str());
    int at = 0;
    for (const auto& one : warnings_) {
        const auto in = one.value("state", std::string());
        const auto words = tr("talk.warn." + one.value("kind", std::string()),
                              {in, one.value("detail", std::string())});
        ImGui::PushID(at++);
        ImGui::PushStyleColor(ImGuiCol_Text, colour::amber);
        ImGui::Bullet();
        ImGui::PushTextWrapPos(0);
        ImGui::TextWrapped("%s", words.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        if (ImGui::IsItemClicked() && !in.empty()) {
            select(in);
            frame_state_ = true;
        }
        ImGui::PopID();
    }
    ImGui::End();
}

/// The states as running text, with a mark where one caption ends and the next begins.
void talk_view::lines() {
    ImGui::Begin(panel("words").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    dim(tr("talk.words_hint"));
    if (talk_)
        for (const auto& one : shown_["states"]) {
            if (!one.contains("text"))
                continue;
            const auto name = one.value("name", std::string());
            const auto text = one.value("text", std::string());
            if (!contains(name, find_) && !contains(text, find_))
                continue;
            std::string marked = text;
            const auto found = captions_.find(name);
            std::size_t captions = 0;
            if (found != captions_.end() && !found->second.empty()) {
                marked.clear();
                const auto& broken = found->second;
                captions = (broken.size() + 1) / 2;
                for (std::size_t i = 0; i < broken.size(); ++i)
                    marked += broken[i] + (i + 1 == broken.size() ? "" : i % 2 == 1 ? "  |  " : " ");
            }
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const float wide = ImGui::GetContentRegionAvail().x;
            const float names = std::min(px(150), wide * .35f),
                        counts = std::min(px(90), wide * .25f);
            const float room = std::max(wide - names - counts, px(60));
            const float high = ImGui::CalcTextSize(marked.c_str(), nullptr, false, room).y + px(8);
            ImGui::PushID(name.c_str());
            if (ImGui::Selectable("##line", name == state_, 0, ImVec2(wide, high))) {
                select(name);
                frame_state_ = true;
            }
            ImGui::PopID();
            ImDrawList* const d = ImGui::GetWindowDrawList();
            d->AddRectFilled(ImVec2(at.x, at.y), ImVec2(at.x + px(3), at.y + high - px(4)),
                             colour::words);
            const ImVec4 of_name(at.x, at.y, at.x + names - px(6), at.y + high);
            d->AddText(nullptr, 0, ImVec2(at.x + px(10), at.y + px(2)), colour::dim, name.c_str(),
                       nullptr, 0, &of_name);
            d->AddText(nullptr, 0, ImVec2(at.x + names, at.y + px(2)), colour::text, marked.c_str(),
                       nullptr, room);
            if (captions > 0)
                d->AddText(ImVec2(at.x + wide - counts, at.y + px(2)),
                           captions > 3 ? colour::amber : colour::faint,
                           tr(captions == 1 ? "talk.caption_one" : "talk.caption_many",
                              {std::to_string(captions)})
                               .c_str());
        }
    ImGui::End();
}

bool talk_view::judge() {
    if (!stage_) {
        auto made = stage::open(app_.on_.pack, app_.gpu_);
        if (!made) {
            stage_trouble_ = unplayable_ = made.error().message;
            judged_ = given();
            return false;
        }
        stage_ = std::move(*made);
        judged_.reset();
    }
    if (const auto set = given(); judged_ != set) {
        judged_ = set;
        unplayable_.clear();
        if (const auto opened = try_talk(*stage_, name_, set); !opened)
            unplayable_ = opened.error().message;
        picture_stale_ = true; // (the stage has shown the talk's opening)
    }
    return true;
}

void talk_view::refresh_picture() {
    if (!talk_ || !picture_stale_)
        return;
    // (Typing a value would draw at every key: it is drawn once the key is let go. A conversation
    // just shown is judged at once.)
    if (ImGui::GetIO().WantTextInput && judged_)
        return;
    stage_trouble_.clear();
    const bool loaded = judge();
    picture_stale_ = false;
    if (!loaded)
        return;
    if (state_.empty()) { // (nothing is said: there is no picture, and why is told in its place)
        showing_ = {};
        stage_trouble_ = unplayable_.empty() ? tr("talk.no_state") : unplayable_;
        return;
    }
    const auto done = show_talk(*stage_, app_.on_.pack, {talk_->at, state_, values(), caption_});
    if (!done) {
        stage_trouble_ = done.error().message;
        return;
    }
    showing_ = *done;
    if (const auto* const picture = stage_->picture())
        app_.upload(picture_, *picture);
}

std::string talk_view::given() const {
    const json set = values();
    return set.empty() ? std::string() : set.dump(-1, ' ', true, json::error_handler_t::replace);
}

const std::string& talk_view::why_not_played() const {
    if (!talk_)
        return talks_.empty() ? tr("talk.none") : trouble_;
    return unplayable_;
}

void talk_view::play_in_game() {
    // (A value typed as the button is pressed may not have been judged yet.)
    if (talk_)
        judge();
    if (!why_not_played().empty()) {
        app_.tell(why_not_played());
        return;
    }
    const auto data = utf8(app_.on_.pack.dir());
    const auto game = utf8(app_.on_.game);
    const auto set = given();
    std::vector<const char*> args{game.c_str(), "--data", data.c_str(), "--talk", name_.c_str()};
    if (!set.empty())
        args.insert(args.end(), {"--args", set.c_str()});
    args.push_back(nullptr);
    if (SDL_Process* const run_it = SDL_CreateProcess(args.data(), false)) {
        SDL_DestroyProcess(run_it); // (it goes on by itself)
        app_.say(tr("talk.game_started", {talk_->speaker}));
    } else {
        app_.tell(tr("hint.game_not_started", {SDL_GetError()}));
    }
}

void talk_view::preview() {
    ImGui::Begin(panel("call").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    refresh_picture();
    if (!talk_) {
        ImGui::End();
        return;
    }
    if (showing_.captions > 0) {
        ImGui::BeginDisabled(showing_.caption <= 0);
        if (ImGui::ArrowButton("##back", ImGuiDir_Left)) {
            caption_ = showing_.caption - 1;
            picture_stale_ = true;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(showing_.caption + 1 >= showing_.captions);
        if (ImGui::ArrowButton("##on", ImGuiDir_Right)) {
            caption_ = showing_.caption + 1;
            picture_stale_ = true;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        dim(tr("talk.caption_of", {std::to_string(showing_.caption + 1),
                                   std::to_string(showing_.captions)}));
    }
    ImVec2 room = ImGui::GetContentRegionAvail();
    room.y = std::max(room.y, px(200));
    if (!stage_trouble_.empty()) {
        dim(stage_trouble_);
    } else if (picture_.held && room.x > 0) {
        const float scale = std::min(room.x / static_cast<float>(picture_.width),
                                     room.y * 0.75f / static_cast<float>(picture_.height));
        if (scale > 0)
            ImGui::Image(reinterpret_cast<ImTextureID>(picture_.held),
                         ImVec2(static_cast<float>(picture_.width) * scale,
                                static_cast<float>(picture_.height) * scale));
    }
    // the answers, to go on by
    int picked = -1;
    if (played_.contains("steps") && !played_["steps"].empty()) {
        const auto& step = played_["steps"][0];
        heading(app_.font, tr("talk.offered", {state_}));
        for (const auto& offer : step.value("offers", json::array())) {
            const int pick = offer.value("pick", 0);
            const auto label = offer.value("text", std::string()) + "  >  " +
                               shown_target(offer.value("target", std::string())) + "##" +
                               std::to_string(pick);
            if (ImGui::Button(label.c_str()))
                picked = pick;
        }
        for (const auto& left : step.value("left_out", json::array()))
            dim(tr("talk.left_out", {left.value("text", std::string()),
                                     left.value("why", std::string())}));
    }
    ImGui::End();
    if (picked >= 0)
        take(picked);
}

void talk_view::inspector() {
    ImGui::Begin(panel("line").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    if (app_.resources().inspecting()) {
        app_.resources().inspector();
        ImGui::End();
        return;
    }
    const json* const found = state(state_);
    if (!talk_ || !found) {
        dim(tr("talk.no_state"));
        ImGui::End();
        return;
    }
    const json one = *found; // (a change reads the conversation again)
    // At most one change a frame: it is made after the panel is drawn.
    std::string command;
    json args = json::object();
    const auto ask = [&](const std::string& name, json with) {
        command = name;
        args = std::move(with);
    };
    std::vector<std::string> targets{"$end", "$previous"};
    for (const auto& s : shown_["states"])
        targets.push_back(s.value("name", std::string()));
    const auto target = [&](const char* id, const std::string& now) -> std::optional<std::string> {
        std::optional<std::string> picked;
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo(id, shown_target(now).c_str())) {
            for (const auto& name : targets)
                if (ImGui::Selectable(shown_target(name).c_str(), name == now) && name != now)
                    picked = name;
            ImGui::EndCombo();
        }
        return picked;
    };

    ImGui::PushFont(app_.font.bold, 17);
    std::string name = state_;
    if (field("##name", name))
        ask("talk.rename_state", {{"state", state_}, {"to", name}});
    ImGui::PopFont();

    if (one.contains("text")) {
        heading(app_.font, tr("talk.says"));
        std::string text = one.value("lines", std::string());
        // (Lines broken by the file are shown as one where the captions break them anyway.)
        if (talk_->caption_width > 0)
            text = one.value("text", std::string());
        if (field("##text", text, true))
            ask("talk.set_words", {{"state", state_}, {"text", text}});
    }

    bool remember = one.value("remember", false);
    if (ImGui::Checkbox(tr("talk.remember").c_str(), &remember))
        ask("talk.set_state", {{"state", state_},
                               {"values", {{"remember", remember ? json(true) : json()}}}});
    if (one.contains("continue")) {
        dim(tr("talk.goes_on"));
        if (const auto to = target("##continue", one.value("continue", std::string())))
            ask("talk.set_state", {{"state", state_}, {"values", {{"continue", *to}}}});
        const json on = one.value("goes_on", json(false));
        bool by_itself = on.is_number() || on == true;
        if (ImGui::Checkbox(tr("talk.by_itself").c_str(), &by_itself))
            ask("talk.set_state",
                {{"state", state_}, {"values", {{"goes_on", by_itself ? json(true) : json()}}}});
        if (by_itself) {
            std::string ticks = on.is_number() ? on.dump() : std::string();
            dim(tr("talk.by_itself_after"));
            if (field("##ticks", ticks)) {
                const auto typed = json::parse(ticks.empty() ? "true" : ticks, nullptr, false);
                if (typed.is_number_integer() || typed == true)
                    ask("talk.set_state", {{"state", state_}, {"values", {{"goes_on", typed}}}});
                else
                    app_.tell(tr("talk.error.not_ticks"));
            }
        }
    }
    if (one.contains("text")) {
        std::string by = one.value("speaker", std::string());
        dim(tr("talk.said_by"));
        if (field("##by", by))
            ask("talk.set_state",
                {{"state", state_}, {"values", {{"speaker", by.empty() ? json() : json(by)}}}});
        // (By the names the model has, where it is one; else one in a room may have it.)
        std::string face = one.value("expression", std::string());
        const auto set_face = [&](const std::string& to) {
            ask("talk.set_state",
                {{"state", state_}, {"values", {{"expression", to.empty() ? json() : json(to)}}}});
        };
        dim(tr("talk.expression"));
        if (by.empty() &&
            !shown_.value("look", json::object()).value("expressions", json::array()).empty()) {
            if (const auto picked = look_combo("##expression", face))
                set_face(*picked);
        } else if (field("##expression", face)) {
            set_face(face);
        }
    }
    if (one.contains("text")) {
        std::string first = one.contains("entry") ? one.at("entry").dump() : std::string();
        dim(tr("talk.lit_first"));
        if (field("##first", first)) {
            const auto typed = json::parse(first.empty() ? "null" : first, nullptr, false);
            if (typed.is_null() || (typed.is_number_integer() && typed >= 0))
                ask("talk.set_state", {{"state", state_}, {"values", {{"entry", typed}}}});
            else
                app_.tell(tr("talk.error.not_a_place"));
        }
    }
    std::string does = with_commas(one.value("actions", json::array()));
    dim(tr("talk.on_entering"));
    if (field("##enter", does))
        ask("talk.set_state", {{"state", state_}, {"values", {{"actions", names_of(does)}}}});
    for (const char* key : {"on_enter", "switch"})
        if (one.contains(key)) {
            std::string typed = one.at(key).dump();
            dim(tr(std::string("talk.") + key));
            if (field(key, typed)) {
                if (const auto rules = list_of(typed))
                    ask("talk.set_state", {{"state", state_}, {"values", {{key, *rules}}}});
                else
                    app_.tell(tr("talk.error.not_a_list"));
            }
        }

    const json answers = one.value("answers", json::array());
    heading(app_.font, tr("talk.answers", {std::to_string(answers.size())}));
    for (std::size_t i = 0; i < answers.size(); ++i) {
        const auto& answer = answers[i];
        const bool line = answer.value("kind", std::string()) == "line";
        ImGui::PushID(static_cast<int>(i));
        ImGui::TextColored(ink(colour::dim), "%s",
                           tr(line ? "talk.kind_line" : "talk.kind_button").c_str());
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - px(24));
        if (ImGui::SmallButton("x"))
            ask("talk.remove_answer", {{"state", state_}, {"answer", i}});
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", tr("talk.remove_answer").c_str());
        const auto set = [&](const char* key, json value) {
            ask("talk.set_answer",
                {{"state", state_}, {"answer", i}, {"values", {{key, std::move(value)}}}});
        };
        // (A line a script fills shows the script's function in place of words.)
        const bool scripted = answer.contains("from");
        const char* const says = scripted ? "from" : "text";
        std::string text = answer.value(says, std::string());
        if (scripted)
            dim(tr("talk.from_script"));
        if (field("##answer", text))
            set(says, text);
        if (const auto to = target("##target", answer.value("target", std::string())))
            set("target", *to);
        if (ImGui::TreeNode(tr("talk.more").c_str())) {
            std::string actions = with_commas(answer.value("actions", json::array()));
            dim(tr("talk.does"));
            if (field("##does", actions))
                set("actions", names_of(actions));
            for (const char* key : {"when", "effects"}) {
                if (!line && std::string_view(key) == "when")
                    continue;
                std::string typed = answer.contains(key) ? answer.at(key).dump() : std::string();
                dim(tr(std::string("talk.") + key));
                if (field(key, typed)) {
                    if (const auto rules = list_of(typed))
                        set(key, *rules);
                    else
                        app_.tell(tr("talk.error.not_a_list"));
                }
            }
            ImGui::TreePop();
        }
        ImGui::Separator();
        ImGui::PopID();
    }
    if (one.contains("text")) {
        const auto add = [&](const char* kind) {
            ask("talk.add_answer",
                {{"state", state_},
                 {"kind", kind},
                 {"values", {{"text", tr("talk.new_answer")}, {"target", "$end"}}}});
        };
        if (ImGui::Button(tr("talk.add_line").c_str()))
            add("line");
        same_line_if_fits(button_width(tr("talk.add_button").c_str()));
        if (ImGui::Button(tr("talk.add_button").c_str()))
            add("button");
        same_line_if_fits(button_width(tr("talk.add_script").c_str()));
        if (ImGui::Button(tr("talk.add_script").c_str()))
            ask("talk.add_answer",
                {{"state", state_},
                 {"kind", "line"},
                 {"values", {{"from", "mod.my-pack.answers"}, {"target", "$end"}}}});
    }
    ImGui::Dummy(px(0, 8));
    if (ImGui::Button(tr("talk.remove_state").c_str()))
        ask("talk.remove_state", {{"state", state_}});
    ImGui::End();

    if (command.empty())
        return;
    const std::string renamed =
        command == "talk.rename_state" ? args.value("to", std::string()) : std::string();
    const std::string was = state_;
    if (!renamed.empty())
        state_ = renamed;
    if (!change(command, args) && !renamed.empty())
        state_ = was, play();
}

} // namespace starspeed::studio
