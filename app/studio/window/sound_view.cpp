#include "studio/window/sound_view.h"

#include "studio/window/app.h"
#include "studio/window/fields.h"
#include "studio/window/form_parts.h"
#include "studio/window/resource_panel.h"
#include "studio/window/resource_picture.h"

#include <algorithm>
#include <cmath>
#include <imgui_stdlib.h>
#include <tuple>
#include <utility>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

ImVec2 middle_of_item() {
    const ImVec2 from = ImGui::GetItemRectMin(), to = ImGui::GetItemRectMax();
    return {(from.x + to.x) / 2, (from.y + to.y) / 2};
}

std::string capital(std::string words) {
    if (!words.empty() && words.front() >= 'a' && words.front() <= 'z')
        words.front() = static_cast<char>(words.front() - 'a' + 'A');
    return words;
}

/// A sound's name as a list has it: the kind and the place as its group, and the rest as words.
std::pair<std::string, std::string> group_and_title(const std::string& name,
                                                    const std::string& kind) {
    const auto first = name.find('.');
    auto rest = first == std::string::npos ? name : name.substr(first + 1);
    std::string group = tr(kind == "music"      ? "sounds.group.music"
                           : kind == "ambience" ? "sounds.group.ambience"
                           : kind == "control"  ? "sounds.group.control"
                                                : "sounds.group.effect");
    if (const auto dot = rest.find('.'); kind == "effect" && dot != std::string::npos) {
        group = capital(plain_words(rest.substr(0, dot)));
        rest = rest.substr(dot + 1);
    }
    std::ranges::replace(rest, '.', ' ');
    return {group, capital(plain_words(rest))};
}

ImU32 colour_of(const std::string& state, bool optional) {
    return state == "plays"     ? colour::sound
           : state == "broken"  ? colour::bad
           : state == "unasked" ? colour::faint
           : optional           ? colour::dim
                                : colour::amber;
}

/// The width in sight, with room left for a scroll bar.
float width_in_sight() {
    const auto& style = ImGui::GetStyle();
    return std::max(ImGui::GetWindowWidth() - 2 * style.WindowPadding.x - style.ScrollbarSize,
                    px(80));
}

} // namespace

sound_view::sound_view(app& owner, studio_session& on)
    : owner_(owner), on_(on), player_(owner.resources().on_show()) {}

const sound_view::entry* sound_view::shown() const {
    const auto found = std::ranges::find(all_, chosen_, &entry::name);
    return found == all_.end() ? nullptr : &*found;
}

std::optional<ImVec2> sound_view::row_place(const std::string& name) const {
    const auto found = rows_.find(name);
    return found == rows_.end() ? std::nullopt : std::optional(found->second);
}

std::optional<ImVec2> sound_view::field_place(const std::string& value) const {
    const auto found = places_.find(value);
    return found == places_.end() ? std::nullopt : std::optional(found->second);
}

// ---- which sound -------------------------------------------------------------------------------

void sound_view::open(const std::string& name) {
    ++opened_;
    told_ = json(); // (after an undo too: what is told there is no more so)
    player_.forget();
    read();
    if (name.empty())
        return;
    if (std::ranges::find(all_, name, &entry::name) != all_.end()) {
        choose(name, false);
    } else if (std::ranges::find(files_, name, &sound_file_row::path) != files_.end()) {
        show(tab::files);
        find_file_.clear();
        listed_file_.clear();
        heard_ = name;
    } else {
        owner_.tell(tr("sounds.no_such", {name}));
    }
}

void sound_view::read() {
    trouble_.clear();
    all_.clear();
    files_.clear();
    known_.clear();
    const auto game = read_game(on_.pack);
    if (!game) {
        trouble_ = game.error().message;
        shown_ = json();
        return;
    }
    known_ = sounds_of(on_, *game);
    std::map<std::string, std::vector<std::string>> plays;
    for (const auto& [name, one] : known_) {
        if (one.kind == "control")
            continue; // (nothing is heard of it)
        entry made;
        made.name = name;
        made.kind = one.kind;
        std::tie(made.group, made.title) = group_and_title(name, one.kind);
        made.state = one.state();
        made.optional = one.optional;
        if (const auto told = sound_listed(on_.pack, one); told.contains("files"))
            for (const auto& [key, file] : told["files"].items())
                plays[file.get<std::string>()].push_back(made.name);
        all_.push_back(std::move(made));
    }
    // (Music first, then the effects place by place, then the background sounds.)
    const auto rank = [](const entry& one) {
        return std::pair(one.kind == "music" ? 0 : one.kind == "effect" ? 1 : 2, one.group);
    };
    std::ranges::stable_sort(all_, {}, rank);
    for (const auto& path : on_.pack.files())
        if ((is_recording(path) || is_midi(path)) && !path.starts_with("tools/") &&
            !path.starts_with("tests/"))
            files_.push_back({path, plays[path]});
    if (!shown())
        chosen_ = all_.empty() ? std::string() : all_.front().name;
    read_sound();
}

void sound_view::read_sound() {
    shown_ = json();
    // (Without reading the game again: the arrow keys go from sound to sound.)
    if (const auto found = known_.find(chosen_); found != known_.end())
        shown_ = sound_shown(on_.pack, found->second);
    heard_ = file_heard();
}

void sound_view::choose(const std::string& name, bool play) {
    if (name != chosen_) {
        chosen_ = name;
        player_.stop();
        read_sound();
    }
    if (play && !heard_.empty())
        listen({});
}

json sound_view::value_of(const char* name) const {
    if (shown_.is_object() && shown_.contains("values"))
        for (const auto& one : shown_["values"])
            if (one["name"] == name)
                return one["value"];
    return nullptr;
}

/// (The first the game tries, which is what a player hears who has no MT-32.)
std::string sound_view::file_heard() const {
    if (shown_.is_object() && shown_.contains("files"))
        for (const auto& [key, file] : shown_["files"].items())
            if (key != "mt32")
                return file.get<std::string>();
    return {};
}

void sound_view::listen(const std::string& path) {
    heard_ = path.empty() ? file_heard() : path;
    if (heard_.empty())
        return;
    player_.play(heard_, [this] {
        return sound_player::maker(
            [pack = on_.pack, file = heard_] { return sound_of_file(pack, file); });
    });
}

/// Draws what plays the file: as the sound shown plays it, or as it is.
void sound_view::player(const std::string& path, bool as_the_sound, float height) {
    sound_player::manner how;
    if (as_the_sound) {
        if (const auto volume = value_of("volume"); volume.is_number())
            how.volume = volume.get<double>();
        how.loop = value_of("loop") == true;
        if (const auto start = value_of("loop_start_ms"); start.is_number())
            how.loop_start_ms = start.get<std::uint32_t>();
    }
    player_.draw(
        path,
        [this, &path] {
            return sound_player::maker(
                [pack = on_.pack, file = path] { return sound_of_file(pack, file); });
        },
        how, width_in_sight(), height, owner_.resources().draws_at_once());
}

// ---- changing it -------------------------------------------------------------------------------

bool sound_view::change(const json& args) {
    const auto made = owner_.run("sound.set", args);
    if (!made)
        return false;
    told_ = *made;
    show_changes_ = true;
    if ((*made)["changed"].empty()) {
        owner_.say(tr("systems.nothing_changed"));
        return false;
    }
    owner_.room_changed();
    read();
    return true;
}

bool sound_view::set(const json& values) {
    return change({{"name", chosen_}, {"values", values}});
}

bool sound_view::add(const std::string& name, const std::string& file) {
    if (!change({{"name", name}, {"values", {{"recording", file}}}, {"new", true}}))
        return false;
    new_name_.clear();
    choose(name, false);
    return true;
}

/// A sound of the Browser let go here: its recording is played.
void sound_view::take_file(const resource& one) {
    const auto found =
        std::ranges::find_if(one.files, [](const auto& f) { return is_recording(f); });
    if (found == one.files.end())
        owner_.tell(tr("sounds.no_recording_in", {one.name}));
    else
        set({{"recording", *found}});
}

// ---- the panels --------------------------------------------------------------------------------

void sound_view::arrange(ImGuiID space, ImVec2 size) {
    ImGuiID middle = space;
    const ImGuiID left = ImGui::DockBuilderSplitNode(
        middle, ImGuiDir_Left, panel_px(270, size.x) / size.x, nullptr, &middle);
    const ImGuiID right = ImGui::DockBuilderSplitNode(
        middle, ImGuiDir_Right, panel_px(380, size.x) / (size.x - panel_px(270, size.x)), nullptr,
        &middle);
    const ImGuiID bottom =
        ImGui::DockBuilderSplitNode(middle, ImGuiDir_Down, .28f, nullptr, &middle);
    ImGui::DockBuilderDockWindow(panel("sounds").c_str(), left);
    ImGui::DockBuilderDockWindow(resource_panel::window_name(workspace::sound).c_str(), left);
    for (const char* one : {"sound_heard", "sound_files"})
        ImGui::DockBuilderDockWindow(panel(one).c_str(), middle);
    ImGui::DockBuilderDockWindow(panel("sound_changes").c_str(), bottom);
    ImGui::DockBuilderDockWindow(panel("sound_inspector").c_str(), right);
}

void sound_view::frame() {
    places_.clear();
    if (owner_.resources().inspecting())
        player_.stop();
    // (The form first: see `part_view::frame`.)
    form_panel();
    list_panel();
    heard_panel();
    files_panel();
    changes_panel();
    if (std::exchange(first_, false)) {
        in_front(panel("sounds"));
        if (!show_next_)
            show_next_ = tab::heard;
        if (!ImGui::GetIO().WantTextInput)
            ImGui::SetWindowFocus(panel("sounds").c_str());
    }
    if (show_next_ && in_front(panel(*show_next_ == tab::heard ? "sound_heard" : "sound_files")))
        show_next_.reset();
    if (show_changes_ && in_front(panel("sound_changes")))
        show_changes_ = false;
}

void sound_view::list_panel() {
    ImGui::Begin(panel("sounds").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    rows_.clear();
    if (all_.empty()) {
        coloured(colour::amber, trouble_.empty() ? tr("sounds.none") : trouble_);
        ImGui::End();
        return;
    }
    const auto lacks = [](const entry& one) {
        return one.state == "missing" || one.state == "broken";
    };
    const auto missing = std::ranges::count_if(all_, lacks);
    ImGui::Checkbox((tr("sounds.only_missing", {std::to_string(missing)}) + "###missing").c_str(),
                    &only_missing_);
    places_["only_missing"] = middle_of_item();
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##find", tr("sounds.find").c_str(), &find_);
    std::string next, before, after, under = "-";
    bool passed = false;
    for (const auto& one : all_) {
        if ((only_missing_ && !lacks(one)) ||
            !(matches(one.name, find_) || matches(one.title, find_)))
            continue;
        if (one.group != under) {
            under = one.group;
            heading(under);
        }
        const bool here = one.name == chosen_;
        if (here)
            passed = true;
        else if (!passed)
            before = one.name;
        else if (after.empty())
            after = one.name;
        const ImVec2 at = ImGui::GetCursorScreenPos();
        rows_[one.name] = ImVec2(at.x + px(40), at.y + ImGui::GetTextLineHeight() / 2);
        if (ImGui::Selectable(("      " + one.title + "##" + one.name).c_str(), here, 0,
                              row_size()))
            next = one.name;
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s\n%s", one.name.c_str(),
                              tr("sounds.state." + one.state +
                                 (one.state == "missing" && one.optional ? ".optional" : ""))
                                  .c_str());
        if (here && listed_ != one.name) {
            listed_ = one.name;
            if (!ImGui::IsItemVisible())
                ImGui::SetScrollHereY();
        }
        const ImVec2 mark(at.x + px(10), at.y + ImGui::GetTextLineHeight() / 2);
        const ImU32 ink = colour_of(one.state, one.optional);
        if (one.state == "missing")
            ImGui::GetWindowDrawList()->AddCircle(mark, px(4), ink, 16, px(1.6f));
        else
            ImGui::GetWindowDrawList()->AddCircleFilled(mark, px(4), ink);
    }
    if (under == "-")
        dim(tr("sounds.none_found"));
    if (ImGui::IsWindowFocused() && !ImGui::GetIO().WantTextInput) {
        if (ImGui::IsKeyPressed(ImGuiKey_UpArrow) && !before.empty())
            next = before;
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow) && !after.empty())
            next = after;
    }
    if (!next.empty())
        choose(next, true);
    new_sound();
    ImGui::End();
}

void sound_view::new_sound() {
    heading(tr("sounds.new"));
    dim(tr("sounds.new_words"));
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##new", tr("sounds.new_name").c_str(), &new_name_);
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##new_file",
                          new_file_.empty() ? tr("sounds.new_file").c_str() : new_file_.c_str())) {
        for (const auto& one : files_)
            if (is_recording(one.path) &&
                ImGui::Selectable(one.path.c_str(), one.path == new_file_))
                new_file_ = one.path;
        ImGui::EndCombo();
    }
    ImGui::BeginDisabled(new_name_.empty() || new_file_.empty());
    const bool make = ImGui::Button(tr("sounds.add").c_str(), ImVec2(-1, 0));
    ImGui::EndDisabled();
    if (make)
        add(std::string(new_name_), std::string(new_file_)); // (copies: the pack is read again)
}

/// The sound shown: when it is heard, and what is heard.
void sound_view::heard_panel() {
    const bool in_sight =
        ImGui::Begin(panel("sound_heard").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    const auto* const one = shown();
    // (Behind another tab it makes no sound ready: the player holds one.)
    if (!in_sight || !one || !shown_.is_object()) {
        ImGui::End();
        return;
    }
    const auto state = shown_["state"].get<std::string>();
    const bool optional = shown_.value("optional", false);
    if (state != "plays")
        coloured(colour_of(state, optional),
                 tr("sounds.state." + state + (state == "missing" && optional ? ".optional" : "")));
    if (shown_.contains("troubles"))
        for (const auto& trouble : shown_["troubles"])
            coloured(colour::bad, trouble.get<std::string>());
    if (const auto file = file_heard(); !file.empty()) {
        // (Beside the files, the one listened to there goes first.)
        if (heard_ == file)
            player(file, true, px(110));
        dim(tr("sounds.heard_file", {file}));
        if (value_of("loop") == true)
            dim(tr("sounds.loop_line"));
    } else if (value_of("mt32").is_string()) {
        dim(tr("sounds.mt32_only"));
    } else if (state == "missing") {
        if (ImGui::Button(tr("sounds.choose_file").c_str()))
            show(tab::files);
        places_["choose_file"] = middle_of_item();
    }
    heading(tr("sounds.when"));
    for (const auto& when : shown_["heard"])
        wrapped(when.get<std::string>());
    if (shown_["heard"].empty())
        dim(tr(shown_["named_by"].empty() ? "sounds.never" : "sounds.only_named"));
    if (!shown_["named_by"].empty()) {
        heading(tr("sounds.named_by"));
        for (const auto& user : shown_["named_by"]) {
            const auto id = user.get<std::string>();
            const auto* const known = owner_.resources().find(id);
            if (!known) {
                wrapped(id);
            } else if (ImGui::Selectable(
                           (tr("assets.one." + known->kind) + ": " + known->title + "##" + id)
                               .c_str(),
                           false, 0, row_size())) {
                owner_.resources().ask_for(id);
            }
        }
    }
    ImGui::End();
}

/// Every sound file of the pack, to be listened to and given to the sound shown.
void sound_view::files_panel() {
    const bool was =
        std::exchange(files_in_sight_, ImGui::Begin(panel("sound_files").c_str(), nullptr,
                                                    ImGuiWindowFlags_HorizontalScrollbar));
    if (!files_in_sight_) {
        // (Another tab is in front now, where the sound itself is heard.)
        if (was)
            heard_ = file_heard();
        ImGui::End();
        return;
    }
    if (files_.empty()) {
        wrapped(tr("sounds.no_files"));
        ImGui::End();
        return;
    }
    const auto* const one = shown();
    dim(one ? tr("sounds.files_words", {one->title}) : tr("sounds.files_words_none"));
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##find", tr("sounds.find_file").c_str(), &find_file_);
    // (Of one height whatever it holds, so that the rows stay where they are.)
    const float tall = px(56);
    ImGui::BeginChild(
        "##heard", ImVec2(0, tall + ImGui::GetFrameHeight() + 2 * ImGui::GetStyle().ItemSpacing.y));
    if (heard_.empty() || (heard_ == file_heard() && !player_.playing()))
        dim(tr("sounds.press_play"));
    else
        player(heard_, false, tall);
    ImGui::EndChild();
    std::string use;
    bool recorded = true;
    if (ImGui::BeginTable("files", 4,
                          ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH |
                              ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("##listen", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn(tr("sounds.column.file").c_str(), 0, 2);
        ImGui::TableSetupColumn(tr("sounds.column.plays").c_str(), 0, 2);
        ImGui::TableSetupColumn("##use", ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableHeadersRow();
        for (const auto& file : files_) {
            if (!matches(file.path, find_file_))
                continue;
            const bool midi = is_midi(file.path);
            ImGui::PushID(file.path.c_str());
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            const bool playing = player_.playing() && heard_ == file.path;
            if (ImGui::Button(tr(playing ? "assets.stop" : "assets.play").c_str())) {
                if (playing)
                    player_.stop();
                else
                    listen(file.path);
            }
            places_["listen " + file.path] = middle_of_item();
            if (heard_ == file.path && heard_ != listed_file_) {
                listed_file_ = heard_;
                if (!ImGui::IsItemVisible())
                    ImGui::SetScrollHereY();
            }
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            if (heard_ == file.path)
                ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::sound), "%s",
                                   file.path.c_str());
            else
                ImGui::TextUnformatted(file.path.c_str());
            ImGui::TableNextColumn();
            std::string plays;
            for (const auto& name : file.plays)
                plays += (plays.empty() ? "" : ", ") + name;
            ImGui::AlignTextToFramePadding();
            ImGui::PushStyleColor(ImGuiCol_Text, colour::dim);
            ImGui::TextUnformatted(plays.empty() ? tr("sounds.plays_nothing").c_str()
                                                 : plays.c_str());
            ImGui::PopStyleColor();
            ImGui::TableNextColumn();
            // (An MT-32's file is as any other by its look: it is chosen in the Inspector.)
            const bool fits = one && (!midi || one->kind != "ambience");
            const bool has = one && std::ranges::find(file.plays, one->name) != file.plays.end();
            ImGui::BeginDisabled(!fits || has);
            if (ImGui::Button(tr("sounds.use").c_str())) {
                use = file.path;
                recorded = !midi;
            }
            ImGui::EndDisabled();
            places_["use " + file.path] = middle_of_item();
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::End();
    if (!use.empty())
        set({{recorded ? "recording" : "midi", use}});
}

/// The field that chooses a file for `key`.
void sound_view::file_choice(const char* key, bool midi) {
    const json now = value_of(key);
    label(tr(std::string("sounds.value.") + key));
    std::optional<json> taken;
    if (ImGui::BeginCombo((std::string("##") + key).c_str(),
                          now.is_string() ? now.get<std::string>().c_str()
                                          : tr("sounds.no_file").c_str(),
                          ImGuiComboFlags_HeightLarge)) {
        // (A sound must have something to play: see `sound.set`.)
        const auto count =
            std::ranges::count_if(std::initializer_list<const char*>{"recording", "mt32", "midi"},
                                  [&](const char* one) { return value_of(one).is_string(); });
        if (now.is_string() && count > 1 && ImGui::Selectable(tr("sounds.no_file").c_str()))
            taken = json(nullptr);
        for (const auto& one : files_)
            if (is_midi(one.path) == midi && ImGui::Selectable(one.path.c_str(), now == one.path) &&
                now != one.path)
                taken = json(one.path);
        ImGui::EndCombo();
    }
    places_[key] = middle_of_item();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", tr(std::string("sounds.about.") + key).c_str());
    if (std::string_view(key) == "recording")
        for (const char* const kind : {"sound", "music"})
            if (const auto let_go = owner_.resources().dropped_here(kind)) {
                take_file(*let_go);
                return;
            }
    if (taken)
        set({{key, *taken}});
}

void sound_view::form_panel() {
    ImGui::Begin(panel("sound_inspector").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    if (owner_.resources().inspecting()) {
        owner_.resources().inspector();
        ImGui::End();
        return;
    }
    const auto* const now_shown = shown();
    if (!now_shown || !shown_.is_object() || !shown_.contains("values")) {
        ImGui::End();
        return;
    }
    const auto title = now_shown->title;
    const auto kind = shown_["kind"].get<std::string>();
    const bool there = shown_["state"] != "missing";
    ImGui::PushID((chosen_ + std::to_string(opened_)).c_str());
    ImGui::PushFont(owner_.font.bold, 17);
    ImGui::TextUnformatted(title.c_str());
    ImGui::PopFont();
    dim(tr("sounds.id", {chosen_}));
    // (Each change reads the sound again: no more is drawn of it in this frame then.)
    const auto name = chosen_;
    const json before = shown_;
    const auto same = [&] { return chosen_ == name && shown_ == before; };

    heading(tr("sounds.plays"));
    file_choice("recording", false);
    if (same() && kind == "music")
        file_choice("mt32", true);
    if (same() && kind != "ambience")
        file_choice("midi", true);
    if (same() && !there)
        dim(tr("sounds.give_file_first"));
    if (same() && there) {
        const auto tip = [&](const char* key) {
            places_[key] = middle_of_item();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("%s", tr(std::string("sounds.about.") + key).c_str());
        };
        json change_to = json::object();
        heading(tr("sounds.how"));
        json volume = value_of("volume");
        json percent = static_cast<int>(std::lround(volume.get<double>() * 100));
        if (slider(tr("sounds.value.volume").c_str(), percent, 0, 100))
            change_to["volume"] = percent.get<int>() / 100.0;
        tip("volume");
        if (kind == "effect") {
            json priority = value_of("priority");
            // (Most games keep to the first ten; one that goes higher has the whole way.)
            if (slider(tr("sounds.value.priority").c_str(), priority, 0,
                       priority.get<int>() > 10 ? 100 : 10))
                change_to["priority"] = priority;
            tip("priority");
        }
        bool loop = value_of("loop") == true;
        label(tr("sounds.value.loop"));
        ImGui::BeginDisabled(kind == "ambience");
        if (ImGui::Checkbox("##loop", &loop))
            change_to["loop"] = loop;
        ImGui::EndDisabled();
        tip("loop");
        if (value_of("loop") == true && value_of("recording").is_string()) {
            const double long_ms =
                shown_.contains("seconds") ? shown_["seconds"].value("recording", 0.0) * 1000 : 0;
            if (long_ms > 1) {
                json start = value_of("loop_start_ms");
                start = start.get<double>() / 1000;
                if (number_slider(tr("sounds.value.loop_start_ms").c_str(), start, 1, 0,
                                  static_cast<float>((long_ms - 1) / 1000), false))
                    change_to["loop_start_ms"] =
                        std::clamp<long long>(std::llround(start.get<double>() * 1000), 0,
                                              static_cast<long long>(long_ms) - 1);
                tip("loop_start_ms");
            }
        }
        if (!change_to.empty())
            set(change_to);
    }
    ImGui::PopID();
    ImGui::End();
}

void sound_view::changes_panel() {
    ImGui::Begin(panel("sound_changes").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    if (told_.is_object())
        tell_changes(told_);
    else
        dim(tr("systems.no_change_yet"));
    ImGui::End();
}

} // namespace starspeed::studio
