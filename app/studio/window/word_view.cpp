#include "studio/window/word_view.h"

#include "studio/core/data_edit.h"
#include "studio/window/app.h"
#include "studio/window/form_parts.h"
#include "studio/window/resource_panel.h"

#include <algorithm>
#include <cmath>
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <iterator>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

constexpr std::pair<word_view::which, const char*> kinds[] = {
    {word_view::which::all, "all_words.which.all"},
    {word_view::which::too_long, "all_words.which.too_long"},
    {word_view::which::days, "all_words.which.days"},
    {word_view::which::wrong_days, "all_words.which.wrong_days"},
    {word_view::which::differ, "all_words.which.differ"},
};

/// How many frames a row is brought into sight for: a panel has its size only from the second on.
constexpr int show_frames = 3;

bool says_wrong_day(const game_word& one) {
    return std::ranges::any_of(one.days,
                               [](const said_day& day) { return !day.agrees.value_or(true); });
}

bool too_long(const game_word& one) {
    return one.fit && !one.fit->fits;
}

ImVec2 middle_of_item() {
    return {(ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) / 2,
            (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) / 2};
}

std::string main_place(const game_word& one) {
    return told_place(one.at.front().place);
}

} // namespace

std::string word_view::place() const {
    const auto* const one = shown();
    return one ? main_place(*one) : std::string();
}

std::optional<ImVec2> word_view::row_place(const std::string& place) const {
    const auto found = row_places_.find(place);
    return found == row_places_.end() ? std::nullopt : std::optional(found->second);
}

std::optional<ImVec2> word_view::field_place(const std::string& name) const {
    const auto found = places_.find(name);
    return found == places_.end() ? std::nullopt : std::optional(found->second);
}

// ---- which words -------------------------------------------------------------------------------

void word_view::open(const std::string& name) {
    // (After an undo too: what is told there is no more so.)
    told_ = json();
    question_.reset();
    typed_for_.clear();
    typing_ = false;
    owner_.resources().drop_pick();
    read();
    if (name == "all")
        look_for({});
    else if (name.find('#') != std::string::npos)
        choose(name);
    else if (!name.empty())
        look_for(name);
}

void word_view::read() {
    const auto was = place();
    trouble_.clear();
    all_.clear();
    files_.clear();
    at_ = 0;
    const auto game = read_game(on_.pack);
    auto words = game ? words_of(on_.pack, *game)
                      : core::result<std::vector<game_word>>(std::unexpected(game.error()));
    if (!words)
        trouble_ = words.error().message;
    else
        all_ = std::move(*words);
    std::map<std::string, std::size_t> count;
    for (const auto& one : all_)
        ++count[one.at.front().place.file];
    files_.assign(count.begin(), count.end());
    std::ranges::stable_partition(
        files_, [](const auto& one) { return one.first.find('/') == std::string::npos; });
    if (!count.contains(file_))
        file_.clear();
    const auto again =
        std::ranges::find_if(all_, [&](const game_word& one) { return main_place(one) == was; });
    if (again != all_.end())
        at_ = static_cast<std::size_t>(again - all_.begin());
    list();
}

void word_view::list() {
    rows_.clear();
    const auto small = in_small_letters(find_);
    for (std::size_t i = 0; i < all_.size(); ++i) {
        const auto& one = all_[i];
        const bool kind = kind_ == which::all || (kind_ == which::too_long && too_long(one)) ||
                          (kind_ == which::days && !one.days.empty()) ||
                          (kind_ == which::wrong_days && says_wrong_day(one)) ||
                          (kind_ == which::differ && !one.alike());
        if (kind && (file_.empty() || one.at.front().place.file == file_) && one.matches(small))
            rows_.push_back(i);
    }
}

void word_view::look_for(const std::string& text, which kind, const std::string& file) {
    find_ = text;
    kind_ = kind;
    file_ = file;
    list();
    if (!rows_.empty() && std::ranges::find(rows_, at_) == rows_.end())
        at_ = rows_.front();
    show_row_ = show_frames;
}

void word_view::choose(const std::string& place) {
    const auto* const found = word_called(all_, on_.pack, place);
    if (!found) {
        owner_.tell(tr("all_words.no_such_place", {place}));
        return;
    }
    at_ = static_cast<std::size_t>(found - all_.data());
    if (std::ranges::find(rows_, at_) == rows_.end())
        look_for({});
    show_row_ = show_frames;
}

// ---- changing them -----------------------------------------------------------------------------

bool word_view::change(const std::string& command, const json& args) {
    const auto made = owner_.run(command, args);
    typed_for_.clear();
    if (!made) {
        if (const auto lacks = saves_lost_by(owner_.hint())) {
            question_ = question{command, args, *lacks};
            owner_.say(tr("ships.saves_title"));
        }
        return false;
    }
    told_ = *made;
    show_changes_ = true;
    if ((*made)["changed"].empty()) {
        owner_.say(tr("systems.nothing_changed"));
        return false;
    }
    owner_.room_changed();
    read();
    // (Words that are no longer among those looked for stay chosen, and are listed again when the
    // list is asked for.)
    return true;
}

bool word_view::set(const std::string& text) {
    return shown() && change("words.set", {{"place", place()}, {"text", text}});
}

void word_view::answer(bool make_it) {
    if (!question_)
        return;
    auto asked = std::move(*question_);
    question_.reset();
    if (!make_it) {
        owner_.say(tr("parts.saves_kept"));
        return;
    }
    asked.args["breaks_saves"] = true;
    change(asked.command, asked.args);
}

void word_view::saves_question() {
    const std::string title = tr("ships.saves_title") + "###word_saves";
    if (question_ && !ImGui::IsPopupOpen(title.c_str()))
        ImGui::OpenPopup(title.c_str());
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing,
                            ImVec2(.5f, .5f));
    if (!ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;
    if (question_) {
        ImGui::PushTextWrapPos(px(460));
        ImGui::TextUnformatted(tr("ships.saves_words").c_str());
        ImGui::PushStyleColor(ImGuiCol_Text, colour::dim);
        ImGui::TextUnformatted(question_->lacks.c_str());
        ImGui::PopStyleColor();
        ImGui::PopTextWrapPos();
        if (ImGui::Button(tr("ships.saves_no").c_str()) ||
            ImGui::IsKeyPressed(ImGuiKey_Escape, false))
            answer(false);
        same_line_if_fits(button_width(tr("ships.saves_yes").c_str()));
        if (ImGui::Button(tr("ships.saves_yes").c_str()))
            answer(true);
    }
    if (!question_)
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

// ---- the panels --------------------------------------------------------------------------------

void word_view::arrange(ImGuiID space, ImVec2 size) {
    ImGuiID middle = space;
    const ImGuiID left = ImGui::DockBuilderSplitNode(
        middle, ImGuiDir_Left, panel_px(232, size.x) / size.x, nullptr, &middle);
    const ImGuiID right = ImGui::DockBuilderSplitNode(
        middle, ImGuiDir_Right, panel_px(380, size.x) / (size.x - panel_px(232, size.x)), nullptr,
        &middle);
    const ImGuiID bottom =
        ImGui::DockBuilderSplitNode(middle, ImGuiDir_Down, .26f, nullptr, &middle);
    ImGui::DockBuilderDockWindow(panel("word_files").c_str(), left);
    ImGui::DockBuilderDockWindow(resource_panel::window_name(workspace::words).c_str(), left);
    ImGui::DockBuilderDockWindow(panel("all_words").c_str(), middle);
    ImGui::DockBuilderDockWindow(panel("word_changes").c_str(), bottom);
    ImGui::DockBuilderDockWindow(panel("word_inspector").c_str(), right);
}

void word_view::frame() {
    places_.clear();
    // (The inspector first: a field being typed in is left by a click in another panel, and what
    // was typed is taken before that panel chooses other words.)
    inspector_panel();
    files_panel();
    list_panel();
    changes_panel();
    saves_question();
    if (const auto place = std::exchange(go_to_, {}); !place.empty())
        choose(place);
    if (std::exchange(first_, false)) {
        in_front(panel("word_files"));
        if (!ImGui::GetIO().WantTextInput)
            ImGui::SetWindowFocus(panel("all_words").c_str());
    }
    if (show_changes_ && in_front(panel("word_changes")))
        show_changes_ = false;
}

/// The files, each with how many words it has: a press lists those of one.
void word_view::files_panel() {
    ImGui::Begin(panel("word_files").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    std::optional<std::string> asked;
    const auto row = [&](const std::string& words, const std::string& file, std::size_t count) {
        if (ImGui::Selectable((words + "##" + file).c_str(), file_ == file, 0, row_size()))
            asked = file;
        // (Told beside it where there is room.)
        const auto number = std::to_string(count);
        const float right = ImGui::GetItemRectMax().x - ImGui::CalcTextSize(number.c_str()).x;
        if (ImGui::GetItemRectMin().x + ImGui::CalcTextSize(words.c_str()).x + px(8) < right)
            ImGui::GetWindowDrawList()->AddText(ImVec2(right, ImGui::GetItemRectMin().y),
                                                colour::faint, number.c_str());
    };
    row(tr("all_words.every_file"), {}, all_.size());
    std::string under;
    for (const auto& [file, count] : files_) {
        const auto slash = file.rfind('/');
        const auto folder = slash == std::string::npos ? std::string() : file.substr(0, slash);
        if (folder != under) {
            under = folder;
            heading(folder + "/");
        }
        row(slash == std::string::npos ? file : file.substr(slash + 1), file, count);
    }
    if (asked)
        look_for(find_, kind_, *asked);
    ImGui::End();
}

void word_view::list_panel() {
    ImGui::Begin(panel("all_words").c_str());
    if (!trouble_.empty()) {
        coloured(colour::amber, trouble_);
        ImGui::End();
        return;
    }
    const auto& hint = tr("all_words.find");
    std::string kind_words;
    float widest = 0;
    for (const auto& [kind, words] : kinds) {
        widest = std::max(widest, ImGui::CalcTextSize(tr(words).c_str()).x);
        if (kind == kind_)
            kind_words = tr(words);
    }
    const float combo = widest + ImGui::GetFrameHeight() + 2 * ImGui::GetStyle().FramePadding.x;
    const float wide = ImGui::GetContentRegionAvail().x;
    const bool beside = wide > combo + px(200);
    ImGui::SetNextItemWidth(beside ? wide - combo - ImGui::GetStyle().ItemSpacing.x : -1);
    bool changed = ImGui::InputTextWithHint("##find", hint.c_str(), &find_);
    places_["find"] = middle_of_item();
    if (beside)
        ImGui::SameLine();
    ImGui::SetNextItemWidth(beside ? combo : -1);
    if (ImGui::BeginCombo("##which", kind_words.c_str())) {
        for (const auto& [kind, words] : kinds)
            if (ImGui::Selectable(tr(words).c_str(), kind == kind_)) {
                kind_ = kind;
                changed = true;
            }
        ImGui::EndCombo();
    }
    if (changed)
        look_for(std::string(find_), kind_, std::string(file_));
    dim(tr("all_words.found", {std::to_string(rows_.size()), std::to_string(all_.size())}));
    if (rows_.empty())
        wrapped(tr("all_words.none"));
    else
        table();
    ImGui::End();
}

void word_view::table() {
    if (!ImGui::BeginTable("words", 4,
                           ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
                               ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable |
                               ImGuiTableFlags_NoSavedSettings))
        return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn(tr("all_words.column.words").c_str(),
                            ImGuiTableColumnFlags_WidthStretch, 3);
    ImGui::TableSetupColumn(tr("all_words.column.shows").c_str(),
                            ImGuiTableColumnFlags_WidthStretch, 3);
    for (const char* const one : {"all_words.column.fits", "all_words.column.places"}) {
        float room = ImGui::CalcTextSize(tr(one).c_str()).x;
        if (std::string_view(one).ends_with("fits"))
            room = std::max(room, ImGui::CalcTextSize(tr("all_words.fits.unknown").c_str()).x);
        ImGui::TableSetupColumn(tr(one).c_str(),
                                ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize,
                                room);
    }
    ImGui::TableHeadersRow();
    row_places_.clear();
    std::size_t next = at_;
    const auto chosen = std::ranges::find(rows_, at_);
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(rows_.size()));
    if (show_row_ > 0 && chosen != rows_.end())
        clipper.IncludeItemByIndex(static_cast<int>(chosen - rows_.begin()));
    while (clipper.Step())
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            const auto i = rows_[static_cast<std::size_t>(row)];
            const auto& one = all_[i];
            const auto name = main_place(one);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (!one.why_not.empty())
                ImGui::PushStyleColor(ImGuiCol_Text, colour::dim);
            const auto at = ImGui::GetCursorScreenPos();
            if (ImGui::Selectable((one.words + "##" + name).c_str(), i == at_,
                                  ImGuiSelectableFlags_SpanAllColumns))
                next = i;
            row_places_[name] = {at.x + px(12), at.y + ImGui::GetTextLineHeight() / 2};
            if (i == at_ && show_row_ > 0) {
                const auto* const clip = ImGui::GetCurrentWindow();
                if (at.y < clip->InnerClipRect.Min.y + 2 * ImGui::GetTextLineHeightWithSpacing() ||
                    at.y + ImGui::GetTextLineHeight() > clip->InnerClipRect.Max.y)
                    ImGui::SetScrollHereY();
            }
            if (!one.why_not.empty())
                ImGui::PopStyleColor();
            ImGui::TableNextColumn();
            ImGui::PushStyleColor(ImGuiCol_Text, colour::dim);
            ImGui::TextUnformatted(one.shows.c_str());
            ImGui::PopStyleColor();
            ImGui::TableNextColumn();
            const bool known = one.fit || one.captions;
            ImGui::PushStyleColor(ImGuiCol_Text, too_long(one) ? colour::amber
                                                 : known       ? colour::sound
                                                               : colour::faint);
            ImGui::TextUnformatted(tr(too_long(one) ? "all_words.fits.no"
                                      : known       ? "all_words.fits.yes"
                                                    : "all_words.fits.unknown")
                                       .c_str());
            ImGui::PopStyleColor();
            ImGui::TableNextColumn();
            ImGui::PushStyleColor(ImGuiCol_Text, one.alike() ? colour::dim : colour::amber);
            ImGui::TextUnformatted(std::to_string(one.at.size()).c_str());
            ImGui::PopStyleColor();
        }
    show_row_ = std::max(show_row_ - 1, 0);
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) &&
        !ImGui::GetIO().WantTextInput) {
        const auto row = chosen == rows_.end() ? std::ptrdiff_t{-1} : chosen - rows_.begin();
        std::ptrdiff_t to = row;
        if (ImGui::IsKeyPressed(ImGuiKey_UpArrow))
            to = std::max<std::ptrdiff_t>(row - 1, 0);
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow))
            to = std::min<std::ptrdiff_t>(row + 1, std::ssize(rows_) - 1);
        if (to != row) {
            next = rows_[static_cast<std::size_t>(to)];
            show_row_ = show_frames;
        }
    }
    ImGui::EndTable();
    if (next != at_) {
        at_ = next;
        owner_.resources().drop_pick();
    }
}

void word_view::inspector_panel() {
    ImGui::Begin(panel("word_inspector").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    if (owner_.resources().inspecting()) {
        owner_.resources().inspector();
    } else if (!shown()) {
        dim(tr("all_words.choose"));
    } else {
        field();
        about();
    }
    ImGui::End();
}

/// The words, to be typed in: Enter, or a press elsewhere, changes them.
void word_view::field() {
    const auto one = *shown(); // (a change reads all of them again)
    const auto name = main_place(one);
    wrapped(one.shows);
    if (!one.why_not.empty()) {
        heading(tr("all_words.the_words"));
        coloured(colour::words, one.words);
        coloured(colour::amber, one.why_not);
        return;
    }
    heading(tr("all_words.the_words"));
    if (typed_for_ != name || !typing_) {
        typed_ = one.words;
        typed_for_ = name;
    }
    ImGui::PushID(name.c_str());
    const float high = ImGui::GetTextLineHeight() * (one.words.size() > 120 ? 8.0f : 4.0f) +
                       2 * ImGui::GetStyle().FramePadding.y;
    const bool entered = ImGui::InputTextMultiline("##words", &typed_, ImVec2(-1, high),
                                                   ImGuiInputTextFlags_WordWrap |
                                                       ImGuiInputTextFlags_CtrlEnterForNewLine |
                                                       ImGuiInputTextFlags_EnterReturnsTrue);
    places_["words"] = middle_of_item();
    typing_ = ImGui::IsItemActive();
    const bool left = ImGui::IsItemDeactivatedAfterEdit();
    ImGui::PopID();
    if ((entered || left) && typed_ != one.words) {
        set(typed_);
        return;
    }
    if (typed_ != one.words) {
        // (About as many as fit of the words there are now: letters are not all as wide.)
        const auto count = std::to_string(typed_.size());
        dim(one.fit ? tr("all_words.typed", {count, std::to_string(one.fit->letters)})
                    : tr("all_words.typed_alone", {count}));
        dim(tr("all_words.enter"));
    } else {
        coloured(too_long(one) ? colour::amber : colour::dim, room_words(one));
    }
}

void word_view::link(const std::string& place, const std::string& words) {
    ImGui::PushStyleColor(ImGuiCol_Text, colour::teal);
    wrapped(words);
    ImGui::PopStyleColor();
    if (ImGui::IsItemHovered())
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (ImGui::IsItemClicked())
        go_to_ = place;
}

void word_view::about() {
    const auto* const one = shown();
    if (!one)
        return;
    heading(tr("all_words.place"));
    dim(main_place(*one));
    if (one->at.size() > 1) {
        heading(tr("all_words.copies"));
        for (const auto& copy : std::span(one->at).subspan(1)) {
            const auto place = told_place(copy.place);
            if (copy.words != one->words)
                coloured(colour::amber, tr("all_words.copy_differs", {place, copy.words}));
            else
                dim(copy.made_by.empty() ? place : tr("all_words.copy_made", {place}));
        }
    }
    if (std::ranges::any_of(one->days,
                            [](const said_day& day) { return day.agrees.has_value(); })) {
        heading(tr("all_words.days"));
        for (const auto& day : one->days)
            if (day.agrees)
                coloured(*day.agrees ? colour::sound : colour::amber,
                         *day.agrees
                             ? tr("all_words.day_agrees", {std::to_string(day.day), day.system})
                             : tr("all_words.day_wrong",
                                  {std::to_string(day.day), day.system, std::to_string(day.now)}));
    }
    if (!one->also.empty()) {
        heading(tr("all_words.also"));
        for (const auto& other : one->also)
            link(told_place(other), told_place(other));
    }
}

void word_view::changes_panel() {
    ImGui::Begin(panel("word_changes").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    if (told_.is_object())
        tell_changes(told_);
    else
        dim(tr("systems.no_change_yet"));
    ImGui::End();
}

} // namespace starspeed::studio
