#include "studio/window/part_view.h"

#include "studio/window/app.h"
#include "studio/window/form_parts.h"
#include "studio/window/resource_panel.h"
#include "studio/window/resource_picture.h"
#include "studio/window/value_field.h"

#include <SDL3/SDL_render.h>
#include <algorithm>
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <iterator>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

part_view::~part_view() {
    SDL_DestroyTexture(sheet_);
}

std::string part_view::part() const {
    const auto* const one = shown();
    return one ? one->id : std::string();
}

std::string part_view::shown_name() const {
    const auto* const one = shown();
    return one ? one->name : std::string();
}

std::string part_view::name_of(const std::string& id) const {
    const auto found = std::ranges::find(all_, id, &entry::id);
    return found == all_.end() ? plain_words(id) : found->name;
}

std::optional<ImVec2> part_view::row_place(const std::string& part) const {
    const auto found = rows_.find(part);
    return found == rows_.end() ? std::nullopt : std::optional(found->second);
}

std::optional<ImVec2> part_view::field_place(const std::string& value) const {
    const auto found = places_.find(value);
    return found == places_.end() ? std::nullopt : std::optional(found->second);
}

// ---- which part --------------------------------------------------------------------------------

void part_view::open(const std::string& name) {
    ++opened_;
    // (After an undo too: what is told there is no more so.)
    told_ = json();
    mentions_ = json();
    question_.reset();
    owner_.resources().drop_pick();
    read();
    if (name.empty() || !game_)
        return;
    if (const auto item = part_called(*game_, name)) {
        const auto found = std::ranges::find(all_, part_id(*game_, *item), &entry::id);
        if (found != all_.end())
            choose(static_cast<std::size_t>(found - all_.begin()));
    } else {
        owner_.tell(item.error().message);
    }
}

void part_view::choose(std::size_t at) {
    if (at >= all_.size() || at == at_)
        return;
    at_ = at;
    mentions_ = json();
    owner_.resources().drop_pick();
    read_part();
}

void part_view::read() {
    const auto was = part();
    ++reads_;
    trouble_.clear();
    all_.clear();
    fields_.clear();
    shown_ = json();
    game_.reset();
    at_ = 0;
    auto game = read_game(on_.pack);
    if (!game) {
        trouble_ = game.error().message;
        return;
    }
    const auto parts = parts_listed(*game);
    if (!parts) {
        trouble_ = parts.error().message;
        return;
    }
    game_ = std::move(*game);
    if (auto page = trade_page_of(on_.pack, *game_)) {
        trade_ = std::move(*page);
    } else {
        trade_ = {};
        trade_.why_not = page.error().message;
    }
    // (Bay by bay, as the ship has them, and then what no socket takes.)
    std::vector<std::string> bays;
    for (const auto& bay : game_->data().ship.bays)
        bays.push_back(bay.name);
    std::vector<std::pair<std::size_t, entry>> sorted;
    for (const auto& one : (*parts)["parts"]) {
        std::string words;
        std::size_t place = bays.size();
        for (const auto& bay : one["bays"]) {
            const auto name = bay.get<std::string>();
            place = std::min(
                place, static_cast<std::size_t>(std::ranges::find(bays, name) - bays.begin()));
            words += (words.empty() ? "" : ", ") + plain_words(name);
        }
        sorted.push_back({place,
                          {one["part"].get<std::string>(), one["name"].get<std::string>(),
                           with_a_capital(std::move(words))}});
    }
    std::ranges::stable_sort(sorted, {}, &std::pair<std::size_t, entry>::first);
    for (auto& [place, one] : sorted)
        all_.push_back(std::move(one));
    if (const auto again = std::ranges::find(all_, was, &entry::id); again != all_.end())
        at_ = static_cast<std::size_t>(again - all_.begin());
    if (std::ranges::find(all_, new_like_, &entry::id) == all_.end())
        new_like_.clear();
    if (game_->data().items->find(new_picture_) < 0)
        new_picture_.clear();
    read_part();
}

void part_view::read_part() {
    fields_.clear();
    shown_ = json();
    const auto* const one = shown();
    if (!game_ || !one)
        return;
    const auto item = part_called(*game_, one->id);
    if (!item)
        return;
    if (auto told = part_shown(*game_, *item))
        shown_ = std::move(*told);
    for (const auto& value : part_values(*game_, *item)) {
        auto field = field_of(*game_, value.value);
        if (!field)
            continue;
        std::string why;
        if (from_program(*game_, value.value.file))
            why = copy_it_first(*game_, value.value.file);
        else if (!game_->texts->contains(value.value.file))
            why = tr("ships.no_file", {value.value.file});
        fields_.push_back(
            {value, std::move(*field), std::move(why), number_as_flown(*game_, value.value)});
    }
}

// ---- changing it -------------------------------------------------------------------------------

bool part_view::change(const std::string& command, const json& args) {
    const auto made = owner_.run(command, args);
    if (!made) {
        if (const auto lacks = saves_lost_by(owner_.hint())) {
            question_ = question{command, args, *lacks};
            owner_.say(tr("ships.saves_title"));
        }
        return false;
    }
    told_ = *made;
    mentions_ = json(); // (what was found is of the pack as it was)
    show_changes_ = true;
    // (A value put back to what it was changes nothing.)
    if ((*made)["changed"].empty()) {
        owner_.say(tr("systems.nothing_changed"));
        return false;
    }
    owner_.room_changed();
    read();
    // (A new part is the one shown, also where it was made after a yes.)
    if (command == "part.add") {
        new_name_.clear();
        new_words_.clear();
        new_picture_.clear();
        const auto found = std::ranges::find(all_, args["name"].get<std::string>(), &entry::name);
        if (found != all_.end())
            choose(static_cast<std::size_t>(found - all_.begin()));
    }
    return true;
}

bool part_view::set(const std::string& value, json now) {
    return change("part.set", {{"part", part()}, {"values", {{value, std::move(now)}}}});
}

bool part_view::sockets_as_shown() {
    if (!shown_.is_object())
        return false;
    if (const auto now = read_game(on_.pack))
        if (const auto item = part_called(*now, part()))
            if (const auto told = part_shown(*now, *item);
                told && (*told)["bays"] == shown_["bays"])
                return true;
    ++opened_; // (what is being typed was meant for what was shown)
    owner_.room_changed();
    read();
    owner_.tell(tr("ships.changed_elsewhere"));
    return false;
}

bool part_view::take(const std::string& bay, std::size_t socket, bool takes) {
    if (!sockets_as_shown())
        return false;
    json sockets = json::array();
    for (const auto& one : shown_["bays"])
        if (one["bay"] == bay)
            for (std::size_t s = 0; s < one["sockets"].size(); ++s)
                if (s == socket ? takes : one["sockets"][s]["takes_it"].get<bool>())
                    sockets.push_back(s + 1);
    return change("part.sockets",
                  {{"part", part()}, {"bay", bay}, {"sockets", std::move(sockets)}});
}

bool part_view::fit(const std::string& bay, std::size_t socket, json part) {
    if (!sockets_as_shown())
        return false;
    json parts = json::array();
    for (const auto& one : shown_["bays"])
        if (one["bay"] == bay)
            for (const auto& each : one["sockets"])
                parts.push_back(parts.size() == socket ? part : each["new_ship"]);
    return change("ship.fit", {{"bay", bay}, {"parts", std::move(parts)}});
}

bool part_view::add(const std::string& name, const std::string& like, const std::string& words,
                    const std::string& picture) {
    json args{{"name", name}};
    for (const auto& [key, value] :
         {std::pair{"like", &like}, std::pair{"words", &words}, std::pair{"picture", &picture}})
        if (!value->empty())
            args[key] = *value;
    return change("part.add", args);
}

void part_view::type_new(const std::string& name, const std::string& like, const std::string& words,
                         const std::string& picture) {
    new_name_ = name;
    new_like_ = like;
    new_words_ = words;
    new_picture_ = picture;
    show_new_ = true;
}

void part_view::ask_removal() {
    if (!shown())
        return;
    mentions_checked_ = false;
    if (const auto found = owner_.run("part.mentions", {{"part", part()}})) {
        mentions_ = *found;
        show_mentions_ = true;
    }
}

bool part_view::remove(bool checked) {
    json args{{"part", part()}};
    if (checked)
        args["mentions_checked"] = true;
    return change("part.remove", args);
}

void part_view::answer(bool make_it) {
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

void part_view::saves_question() {
    const std::string title = tr("ships.saves_title") + "###part_saves";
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

void part_view::arrange(ImGuiID space, ImVec2 size) {
    ImGuiID middle = space;
    const ImGuiID left = ImGui::DockBuilderSplitNode(
        middle, ImGuiDir_Left, panel_px(232, size.x) / size.x, nullptr, &middle);
    const ImGuiID right = ImGui::DockBuilderSplitNode(
        middle, ImGuiDir_Right, panel_px(380, size.x) / (size.x - panel_px(232, size.x)), nullptr,
        &middle);
    const ImGuiID bottom =
        ImGui::DockBuilderSplitNode(middle, ImGuiDir_Down, .3f, nullptr, &middle);
    // (No resource of the Browser is a part, so the list has the whole side.)
    ImGui::DockBuilderDockWindow(panel("parts").c_str(), left);
    ImGui::DockBuilderDockWindow(resource_panel::window_name(workspace::part).c_str(), left);
    for (const char* one : {"part_does", "part_sockets"})
        ImGui::DockBuilderDockWindow(panel(one).c_str(), middle);
    for (const char* one : {"part_changes", "part_mentions"})
        ImGui::DockBuilderDockWindow(panel(one).c_str(), bottom);
    ImGui::DockBuilderDockWindow(panel("part_inspector").c_str(), right);
}

void part_view::frame() {
    places_.clear();
    // (The form first: a field being typed in is left by a click in another panel, and what was
    // typed is taken before that panel chooses another part.)
    form_panel();
    list_panel();
    does_panel();
    sockets_panel();
    changes_panel();
    mentions_panel();
    saves_question();
    if (std::exchange(first_, false)) {
        in_front(panel("parts"));
        show_changes_ = !show_mentions_;
        if (!show_next_)
            show_next_ = tab::does;
        // (The arrow keys go from part to part from the start.)
        if (!ImGui::GetIO().WantTextInput)
            ImGui::SetWindowFocus(panel("parts").c_str());
    }
    if (show_next_ && in_front(panel(*show_next_ == tab::does ? "part_does" : "part_sockets")))
        show_next_.reset();
    if (show_changes_ && in_front(panel("part_changes")))
        show_changes_ = false;
    if (show_mentions_ && in_front(panel("part_mentions")))
        show_mentions_ = false;
}

void part_view::list_panel() {
    ImGui::Begin(panel("parts").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    rows_.clear();
    if (!game_) {
        coloured(colour::amber, trouble_);
        ImGui::End();
        return;
    }
    std::size_t next = at_;
    std::string under = "-";
    for (std::size_t i = 0; i < all_.size(); ++i) {
        const auto& one = all_[i];
        if (one.bays != under) {
            under = one.bays;
            heading(under.empty() ? tr("parts.in_no_socket") : under);
        }
        const ImVec2 at = ImGui::GetCursorScreenPos();
        rows_[one.id] = ImVec2(at.x + px(30), at.y + ImGui::GetTextLineHeight() / 2);
        if (ImGui::Selectable(("      " + one.name + "##" + one.id).c_str(), i == at_, 0,
                              row_size()))
            next = i;
        // (Chosen by a key or from elsewhere, it is brought into sight.)
        if (i == at_ && listed_ != one.id) {
            listed_ = one.id;
            if (!ImGui::IsItemVisible())
                ImGui::SetScrollHereY();
        }
        const ImVec2 mark(at.x + px(10), at.y + ImGui::GetTextLineHeight() / 2);
        if (one.bays.empty())
            ImGui::GetWindowDrawList()->AddCircle(mark, px(4), colour::craft);
        else
            ImGui::GetWindowDrawList()->AddCircleFilled(mark, px(4), colour::ship);
    }
    if (ImGui::IsWindowFocused() && !ImGui::GetIO().WantTextInput) {
        if (ImGui::IsKeyPressed(ImGuiKey_UpArrow) && at_ > 0)
            next = at_ - 1;
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow) && at_ + 1 < all_.size())
            next = at_ + 1;
    }
    choose(next);
    new_part();
    ImGui::End();
}

void part_view::new_part() {
    heading(tr("parts.new"));
    ImGui::SetNextItemWidth(-1);
    bool make = ImGui::InputTextWithHint("##new", tr("parts.new_name").c_str(), &new_name_,
                                         ImGuiInputTextFlags_EnterReturnsTrue);
    dim(tr("parts.like"));
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##like", new_like_.empty() ? tr("parts.like_none").c_str()
                                                      : name_of(new_like_).c_str())) {
        if (ImGui::Selectable(tr("parts.like_none").c_str(), new_like_.empty()))
            new_like_.clear();
        for (const auto& one : all_)
            if (ImGui::Selectable((one.name + "##" + one.id).c_str(), one.id == new_like_))
                new_like_ = one.id;
        ImGui::EndCombo();
    }
    new_on_trade_page();
    const auto picture = new_picture_.empty() ? new_like_ : new_picture_;
    const bool ready = !new_name_.empty() && trade_.why_not.empty() &&
                       (!trade_.has_lines || !new_words_.empty()) &&
                       (!trade_.there || !picture.empty());
    ImGui::BeginDisabled(!ready);
    make = ImGui::Button(tr("parts.add").c_str(), ImVec2(-1, 0)) || make;
    ImGui::EndDisabled();
    places_["new_add"] = {(ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) / 2,
                          (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) / 2};
    if (std::exchange(show_new_, false))
        ImGui::SetScrollHereY(1);
    if (make && ready) {
        // (Copies: the pack is read again.)
        const auto name = new_name_, like = new_like_,
                   words = trade_.has_lines ? new_words_ : std::string(),
                   shown = trade_.there ? picture : std::string();
        add(name, like, words, shown);
    }
}

/// What the trade page has for each item, asked for a new one: its line of words and its picture.
void part_view::new_on_trade_page() {
    if (!trade_.why_not.empty()) {
        coloured(colour::amber, tr("parts.trade_page_not", {trade_.why_not}));
        return;
    }
    if (!trade_.there)
        return;
    const auto& items = *game_->data().items;
    const int like = items.find(new_like_);
    if (trade_.has_lines) {
        dim(tr("parts.new_words"));
        ImGui::SetNextItemWidth(-1);
        ImGui::InputText("##words", &new_words_);
        const auto& page = game_->content->trading().page;
        const auto of = static_cast<std::size_t>(like < 0 ? 0 : like);
        if (page && of < page->page.item_about.size())
            dim(tr("parts.new_words_example", {page->page.item_about[of]}));
    }
    dim(tr("parts.new_picture"));
    const auto name = [&](int item) {
        const auto& one = items.at(item);
        return one.name.empty() ? one.id : one.name;
    };
    const int shown = new_picture_.empty() ? like : items.find(new_picture_);
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##picture",
                          shown < 0 ? tr("parts.new_picture_none").c_str() : name(shown).c_str(),
                          ImGuiComboFlags_HeightLarge)) {
        ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0, .5f));
        for (int item = 0; item < static_cast<int>(items.size()); ++item) {
            const float side = px(36);
            item_picture(item, side);
            ImGui::SameLine();
            if (ImGui::Selectable((name(item) + "##" + items.at(item).id).c_str(), item == shown, 0,
                                  ImVec2(0, side)))
                new_picture_ = items.at(item).id;
        }
        ImGui::PopStyleVar();
        ImGui::EndCombo();
    }
    places_["new_picture"] = {(ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) / 2,
                              (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) / 2};
    if (shown >= 0)
        item_picture(shown, px(72));
}

void part_view::item_picture(int item, float side) {
    const auto& page = game_->content->trading().page;
    if (page && std::exchange(sheet_of_, reads_) != reads_) {
        texture held{sheet_, sheet_w_, sheet_h_};
        const auto from = picture_in(on_.pack, "pictures/" + page->page.layout.sheet + ".png");
        if (from)
            owner_.upload(held, *from);
        sheet_ = held.held, sheet_w_ = held.width, sheet_h_ = held.height;
        sheet_there_ = from.has_value();
    }
    const auto at = static_cast<std::size_t>(item);
    if (!page || !sheet_ || !sheet_there_ || at >= page->page.layout.item_picture.size()) {
        ImGui::Dummy(ImVec2(side, side));
        return;
    }
    const auto& layout = page->page.layout;
    const auto cut = layout.item_cuts[static_cast<std::size_t>(layout.item_picture[at])];
    const float w = static_cast<float>(sheet_w_), h = static_cast<float>(sheet_h_);
    ImGui::Image(
        reinterpret_cast<ImTextureID>(sheet_), ImVec2(side, side),
        ImVec2(static_cast<float>(cut.x) / w, static_cast<float>(cut.y) / h),
        ImVec2(static_cast<float>(cut.x + cut.w) / w, static_cast<float>(cut.y + cut.h) / h));
}

/// What the last change did, in the command's own sentences.
void part_view::changes_panel() {
    ImGui::Begin(panel("part_changes").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    if (told_.is_object())
        tell_changes(told_);
    else
        dim(tr("systems.no_change_yet"));
    ImGui::End();
}

/// Where the pack mentions the part, and what removes it.
void part_view::mentions_panel() {
    ImGui::Begin(panel("part_mentions").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    if (!shown() || !mentions_.is_object()) {
        dim(tr("parts.mentions_not_asked"));
        ImGui::End();
        return;
    }
    const std::string name = shown()->name;
    const bool free = mentions_["can_be_removed"].get<bool>();
    const bool to_check = mentions_["needs_mentions_checked"].get<bool>();
    if (free || to_check) {
        if (free) {
            coloured(colour::sound, tr("parts.nothing_mentions", {name}));
        } else {
            coloured(colour::amber, tr("parts.still_mentioned", {name}));
            ImGui::Checkbox(tr("parts.mentions_checked", {name}).c_str(), &mentions_checked_);
        }
        ImGui::BeginDisabled(!free && !mentions_checked_);
        const bool take = ImGui::Button(tr("parts.remove_it", {name}).c_str());
        ImGui::EndDisabled();
        if (take) {
            remove(to_check);
            ImGui::End();
            return;
        }
    }
    // (Why it cannot be removed at all is the first of them.)
    bool first = !free && !to_check;
    for (const auto& one : mentions_["says"]) {
        coloured(first ? colour::amber : colour::dim, one.get<std::string>());
        first = false;
    }
    const auto lines = [&](const char* list, const char* words, ImU32 ink) {
        const json& all = mentions_[list];
        if (all.empty())
            return;
        heading(tr(words, {std::to_string(all.size())}));
        ImGui::PushStyleColor(ImGuiCol_Text, ink);
        for (const auto& one : all)
            wrapped(tr("systems.mention", {one["file"].get<std::string>(), one["line"].dump(),
                                           one["text"].get<std::string>()}));
        ImGui::PopStyleColor();
    };
    lines("found_by", "parts.found_by", colour::text);
    lines("said_in_words", "systems.said_in_words", colour::text);
    lines("written_by_tools", "systems.written_by_tools", colour::dim);
    lines("goes_with_it", "parts.goes_with_it", colour::dim);
    ImGui::End();
}

} // namespace starspeed::studio
