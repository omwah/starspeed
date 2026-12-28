#include "studio/window/item_view.h"

#include "games/common/trade/trade.h"
#include "studio/core/item_facts.h"
#include "studio/window/app.h"
#include "studio/window/fields.h"
#include "studio/window/form_parts.h"
#include "studio/window/resource_panel.h"
#include "studio/window/system_view.h"
#include "studio/window/value_field.h"

#include <algorithm>
#include <imgui_stdlib.h>
#include <utility>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

/// A line of words typed; true once it is left changed.
bool typed_line(const std::string& words, json& value) {
    return held_value(words.c_str(), value, [](json& v) {
        std::string typed = v.get<std::string>();
        if (!ImGui::InputText("##v", &typed))
            return false;
        v = typed;
        return true;
    });
}

/// A whole number from 0 to `most`, with buttons for one more and one less; likewise.
bool count_field(const std::string& words, json& value, int most) {
    return held_value(words.c_str(), value, [&](json& v) {
        int number = v.get<int>();
        if (!ImGui::InputInt("##v", &number))
            return false;
        v = std::clamp(number, 0, most);
        return true;
    });
}

} // namespace

std::string item_view::item() const {
    const auto* const one = shown();
    return one ? (*one)["item"].get<std::string>() : std::string();
}

std::string item_view::shown_name() const {
    const auto* const one = shown();
    return one ? (*one)["name"].get<std::string>() : std::string();
}

std::string item_view::name_of(const std::string& id) const {
    for (const auto& one : all_)
        if (one["item"] == id)
            return one["name"].get<std::string>();
    return plain_words(id);
}

std::optional<ImVec2> item_view::row_place(const std::string& item) const {
    const auto found = rows_.find(item);
    return found == rows_.end() ? std::nullopt : std::optional(found->second);
}

std::optional<ImVec2> item_view::field_place(const std::string& field) const {
    const auto found = places_.find(field);
    return found == places_.end() ? std::nullopt : std::optional(found->second);
}

// ---- which item --------------------------------------------------------------------------------

void item_view::open(const std::string& name) {
    ++opened_;
    // (After an undo too: what is told there is no more so.)
    told_ = json();
    mentions_ = json();
    question_.reset();
    owner_.resources().drop_pick();
    read();
    if (name.empty() || !game_)
        return;
    if (const auto item = item_called(*game_, name))
        choose(static_cast<std::size_t>(*item));
    else
        owner_.tell(item.error().message);
}

void item_view::choose(std::size_t at) {
    if (at >= all_.size() || at == at_)
        return;
    at_ = at;
    mentions_ = json();
    owner_.resources().drop_pick();
    read_item();
}

void item_view::read() {
    const auto was = item();
    ++reads_;
    pictures_.read_again();
    trouble_.clear();
    all_.clear();
    shown_ = json();
    game_.reset();
    at_ = 0;
    auto game = read_game(on_.pack);
    if (!game) {
        trouble_ = game.error().message;
        return;
    }
    auto items = items_listed(on_.pack, *game);
    if (!items) {
        trouble_ = items.error().message;
        return;
    }
    game_ = std::move(*game);
    if (auto page = trade_page_of(on_.pack, *game_)) {
        trade_ = std::move(*page);
    } else {
        trade_ = {};
        trade_.why_not = page.error().message;
    }
    outlines_ = plain_outlines_of(*game_);
    for (auto& one : (*items)["items"])
        all_.push_back(std::move(one));
    for (std::size_t i = 0; i < all_.size(); ++i)
        if (all_[i]["item"] == was)
            at_ = i;
    for (auto* const one : {&new_.like, &new_.picture})
        if (game_->data().items->find(*one) < 0)
            one->clear();
    read_item();
}

void item_view::read_item() {
    shown_ = json();
    if (!game_ || !shown())
        return;
    if (auto told = item_shown(on_.pack, *game_, static_cast<int>(at_)))
        shown_ = std::move(*told);
    else
        trouble_ = told.error().message;
}

// ---- changing it -------------------------------------------------------------------------------

bool item_view::change(const std::string& command, const json& args) {
    const auto made = owner_.run(command, args);
    if (!made) {
        if (const auto lacks = saves_lost_by(owner_.hint())) {
            question_ = question{command, args, *lacks};
            owner_.say(tr("ships.saves_title"));
        }
        ++opened_; // (a field refused shows again what the pack has)
        return false;
    }
    told_ = *made;
    mentions_ = json(); // (what was found is of the pack as it was)
    show_changes_ = true;
    if ((*made)["changed"].empty()) {
        owner_.say(tr("systems.nothing_changed"));
        return false;
    }
    owner_.room_changed();
    read();
    // (A new item is the one shown, also where it was made after a yes.)
    if (command == "item.add") {
        const auto kind = new_.kind;
        new_ = {};
        new_.kind = kind;
        new_sockets_.forget();
        choose(all_.empty() ? 0 : all_.size() - 1);
    }
    return true;
}

bool item_view::set(const std::string& value, json now) {
    return change("item.set", {{"item", item()}, {"values", {{value, std::move(now)}}}});
}

bool item_view::add(const typed_item& one) {
    json args{{"name", one.name}, {"kind", one.kind}};
    for (const auto& [key, value] :
         {std::pair{"like", &one.like}, std::pair{"words", &one.words},
          std::pair{"picture", &one.picture}, std::pair{"outline", &one.outline}})
        if (!value->empty())
            args[key] = *value;
    if (!one.sockets.is_null())
        args["sockets"] = one.sockets;
    return change("item.add", args);
}

void item_view::type_new(typed_item one) {
    new_ = std::move(one);
    show_new_ = true;
}

void item_view::ask_removal() {
    if (!shown())
        return;
    mentions_checked_ = false;
    if (const auto found = owner_.run("item.mentions", {{"item", item()}})) {
        mentions_ = *found;
        show_mentions_ = true;
    }
}

bool item_view::remove(bool checked) {
    json args{{"item", item()}};
    if (checked)
        args["mentions_checked"] = true;
    return change("item.remove", args);
}

void item_view::answer(bool make_it) {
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

// ---- the panels --------------------------------------------------------------------------------

void item_view::arrange(ImGuiID space, ImVec2 size) {
    ImGuiID middle = space;
    const ImGuiID left = ImGui::DockBuilderSplitNode(
        middle, ImGuiDir_Left, panel_px(250, size.x) / size.x, nullptr, &middle);
    const ImGuiID right = ImGui::DockBuilderSplitNode(
        middle, ImGuiDir_Right, panel_px(380, size.x) / (size.x - panel_px(250, size.x)), nullptr,
        &middle);
    const ImGuiID bottom =
        ImGui::DockBuilderSplitNode(middle, ImGuiDir_Down, .3f, nullptr, &middle);
    // (No resource of the Browser is an item, so the list has the whole side.)
    ImGui::DockBuilderDockWindow(panel("items").c_str(), left);
    ImGui::DockBuilderDockWindow(resource_panel::window_name(workspace::item).c_str(), left);
    ImGui::DockBuilderDockWindow(panel("item").c_str(), middle);
    for (const char* one : {"item_changes", "item_mentions"})
        ImGui::DockBuilderDockWindow(panel(one).c_str(), bottom);
    ImGui::DockBuilderDockWindow(panel("item_inspector").c_str(), right);
}

void item_view::frame() {
    places_.clear();
    // (The form first: a field being typed in is left by a click in another panel, and what was
    // typed is taken before that panel chooses another item.)
    form_panel();
    item_panel();
    list_panel();
    changes_panel();
    mentions_panel();
    if (const auto made =
            saves_asked("item_saves", question_ ? std::optional(question_->lacks) : std::nullopt))
        answer(*made);
    if (std::exchange(first_, false)) {
        in_front(panel("items"));
        show_changes_ = !show_mentions_;
        // (The arrow keys go from item to item from the start.)
        if (!ImGui::GetIO().WantTextInput)
            ImGui::SetWindowFocus(panel("items").c_str());
    }
    if (show_changes_ && in_front(panel("item_changes")))
        show_changes_ = false;
    if (show_mentions_ && in_front(panel("item_mentions")))
        show_mentions_ = false;
}

void item_view::list_panel() {
    ImGui::Begin(panel("items").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    rows_.clear();
    if (!game_) {
        coloured(colour::amber, trouble_);
        ImGui::End();
        return;
    }
    const float side = trade_.there ? px(26) : 0;
    std::vector<std::size_t> order;
    ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0, .5f));
    std::size_t next = at_;
    for (const char* const kind : {"fitted", "carried", "tank"}) {
        if (std::ranges::none_of(all_, [&](const json& one) { return one["kind"] == kind; }))
            continue;
        heading(tr(std::string("items.kind.") + kind));
        for (std::size_t i = 0; i < all_.size(); ++i) {
            const auto& one = all_[i];
            if (one["kind"] != kind)
                continue;
            order.push_back(i);
            const auto id = one["item"].get<std::string>();
            if (side > 0) {
                pictures_.draw(owner_, on_.pack, *game_, static_cast<int>(i), side);
                ImGui::SameLine();
            }
            const ImVec2 at = ImGui::GetCursorScreenPos();
            rows_[id] =
                ImVec2(at.x + px(20), at.y + std::max(side, ImGui::GetTextLineHeight()) / 2);
            if (ImGui::Selectable((one["name"].get<std::string>() + "##" + id).c_str(), i == at_, 0,
                                  ImVec2(row_size().x, side)))
                next = i;
            if (i == at_ && listed_ != id) {
                listed_ = id;
                if (!ImGui::IsItemVisible())
                    ImGui::SetScrollHereY();
            }
        }
    }
    ImGui::PopStyleVar();
    if (ImGui::IsWindowFocused() && !ImGui::GetIO().WantTextInput) {
        const auto here = std::ranges::find(order, at_);
        if (ImGui::IsKeyPressed(ImGuiKey_UpArrow) && here != order.begin() && here != order.end())
            next = *(here - 1);
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow) && here != order.end() &&
            here + 1 != order.end())
            next = *(here + 1);
    }
    choose(next);
    new_item();
    ImGui::End();
}

template <typename Of>
bool item_view::item_choice(const char* id, std::string& now, const std::string& none,
                            bool may_be_none, Of&& of, bool none_is_plain) {
    ImGui::SetNextItemWidth(-1);
    const auto was = now;
    if (ImGui::BeginCombo(id, now.empty() ? none.c_str() : name_of(now).c_str(),
                          ImGuiComboFlags_HeightLarge)) {
        ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0, .5f));
        const float side = trade_.there ? px(36) : 0;
        const bool plain = none_is_plain && trade_.plain;
        if (may_be_none && plain) {
            pictures_.draw_cut(owner_, on_.pack, *game_, *trade_.plain, side);
            ImGui::SameLine();
        }
        if (may_be_none &&
            ImGui::Selectable(none.c_str(), now.empty(), 0, ImVec2(0, plain ? side : 0)))
            now.clear();
        for (std::size_t i = 0; i < all_.size(); ++i) {
            if (!of(all_[i]))
                continue;
            const auto one = all_[i]["item"].get<std::string>();
            if (side > 0) {
                pictures_.draw(owner_, on_.pack, *game_, static_cast<int>(i), side);
                ImGui::SameLine();
            }
            if (ImGui::Selectable((all_[i]["name"].get<std::string>() + "##" + one).c_str(),
                                  one == now, 0, ImVec2(0, side)))
                now = one;
        }
        ImGui::PopStyleVar();
        ImGui::EndCombo();
    }
    return now != was;
}

void item_view::new_item() {
    heading(tr("items.new"));
    if (!trade_.why_not.empty()) {
        coloured(colour::amber, tr("items.trade_page_not", {trade_.why_not}));
        return;
    }
    ImGui::SetNextItemWidth(-1);
    bool make = ImGui::InputTextWithHint("##new", tr("parts.new_name").c_str(), &new_.name,
                                         ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##kind", tr("items.new_kind." + new_.kind).c_str())) {
        // (A pack has one item for its tank.)
        for (const char* const kind : {"carried", "fitted", "tank"})
            if ((std::string_view(kind) != "tank" || game_->data().items->tank_item() < 0) &&
                ImGui::Selectable(tr(std::string("items.new_kind.") + kind).c_str(),
                                  new_.kind == kind) &&
                new_.kind != kind) {
                new_.kind = kind;
                new_.like.clear();
            }
        ImGui::EndCombo();
    }
    dim(tr(new_.kind == "fitted" ? "parts.like" : "items.like"));
    item_choice("##like", new_.like, tr("items.like_none"), true,
                [&](const json& one) { return one["kind"] == new_.kind; });
    const bool a_part = new_.kind == "fitted" && game_->data().ship_layout;
    if (a_part) {
        new_sockets_.start_as(*game_, new_.like);
        new_sockets_.draw(*game_, places_);
    }
    if (trade_.has_lines) {
        dim(tr("parts.new_words"));
        ImGui::SetNextItemWidth(-1);
        ImGui::InputText("##words", &new_.words);
        const int of = std::max(game_->data().items->find(new_.like), 0);
        if (const auto line = trade_line(*game_, of); !line.empty())
            dim(tr("parts.new_words_example", {line}));
    }
    if (trade_.there) {
        dim(tr("parts.new_picture"));
        // (Without a choice it has the plain picture, where the page has one.)
        const bool plain = trade_.plain.has_value();
        auto shown = new_.picture.empty() && !plain ? new_.like : new_.picture;
        if (item_choice(
                "##picture", shown,
                tr(plain ? "parts.new_picture_plain" : "parts.new_picture_none"), plain,
                [](const json&) { return true; }, true))
            new_.picture = shown;
        places_["new_picture"] = middle_of_last();
    }
    // (Of the plain picture, which the game shows where the item has none of its own.)
    std::string outline = new_.outline;
    if (!outlines_.all.empty()) {
        if (outline.empty())
            outline = outline_for(outlines_, a_part ? new_sockets_.ticked() : socket_choice{});
        if (const auto one = outline_choice(owner_, on_.pack, *game_, pictures_, outlines_, outline,
                                            "new outline ", places_))
            new_.outline = *one;
        dim(tr(a_part ? "parts.new_outline_words" : "items.outline_words"));
    }
    const bool ready =
        !new_.name.empty() && (!trade_.has_lines || !new_.words.empty()) &&
        (!trade_.there || trade_.plain || !new_.picture.empty() || !new_.like.empty());
    ImGui::BeginDisabled(!ready);
    make = ImGui::Button(tr("items.add").c_str(), ImVec2(-1, 0)) || make;
    ImGui::EndDisabled();
    places_["new_add"] = middle_of_last();
    if (std::exchange(show_new_, false))
        ImGui::SetScrollHereY(1);
    if (make && ready) {
        // (A copy: the pack is read again.)
        auto one = new_;
        one.outline = outline;
        if (!trade_.has_lines)
            one.words.clear();
        if (!trade_.there)
            one.picture.clear();
        if (a_part)
            one.sockets = new_sockets_.chosen(*game_);
        add(one);
    }
}

/// The item as the trade page has it, what is left to do for it, and its prices.
void item_view::item_panel() {
    if (!ImGui::Begin(panel("item").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar) ||
        !shown_.is_object()) {
        ImGui::End();
        return;
    }
    ImGui::PushID((std::to_string(opened_) + "/" + item()).c_str());
    if (trade_.there) {
        pictures_.draw(owner_, on_.pack, *game_, static_cast<int>(at_), px(72));
        ImGui::SameLine();
    }
    ImGui::BeginGroup();
    ImGui::PushFont(owner_.font.bold, 17);
    ImGui::TextUnformatted(shown_name().c_str());
    ImGui::PopFont();
    if (shown_.contains("trade_page") && shown_["trade_page"].contains("words"))
        wrapped(shown_["trade_page"]["words"].get<std::string>());
    dim(tr("items.kind_words." + shown_["kind"].get<std::string>()));
    ImGui::EndGroup();
    heading(tr("items.left"));
    if (shown_["left"].empty())
        coloured(colour::sound, tr("items.nothing_left"));
    for (const auto& one : shown_["left"]) {
        ImGui::Bullet();
        ImGui::SameLine();
        coloured(colour::amber, one.get<std::string>());
    }
    prices();
    ImGui::PopID();
    ImGui::End();
}

void item_view::prices() {
    heading(tr("parts.prices"));
    if (shown_.contains("prices_note")) {
        coloured(colour::amber, shown_["prices_note"].get<std::string>());
    } else if (!game_->texts->contains("prices.json")) {
        dim(tr("goods.no_file"));
        return;
    }
    dim(tr("items.prices_words"));
    ImGui::BeginDisabled(shown_.contains("prices_note"));
    std::optional<json> now;
    if (ImGui::BeginTable("prices", 3,
                          ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
                              ImGuiTableFlags_SizingFixedFit)) {
        ImGui::TableSetupColumn(tr("items.column.people").c_str());
        for (const char* const side : {"items.column.sells", "items.column.buys"})
            ImGui::TableSetupColumn(tr(side).c_str(), ImGuiTableColumnFlags_WidthFixed, px(140));
        ImGui::TableHeadersRow();
        for (const auto& one : shown_["prices"]) {
            const auto people = one["people"].get<std::string>();
            ImGui::PushID(people.c_str());
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(one["called"].get<std::string>().c_str());
            for (const char* const side : {"sells", "buys"}) {
                ImGui::TableNextColumn();
                ImGui::PushID(side);
                json price = one[side].is_null() ? json(0) : one[side];
                if (count_field("", price, games::trade::largest_price))
                    now = json{{people, {{side, price == 0 ? json() : price}}}};
                places_[std::string(side) + " " + people] = middle_of_last();
                ImGui::PopID();
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::EndDisabled();
    if (now) {
        set("prices", *now);
        return;
    }
    for (const auto& one : shown_["own_prices_at"])
        wrapped(tr("items.own_price_at", {with_a_capital(one.get<std::string>())}));
    for (const auto& one : shown_["conversation_tables"])
        wrapped(tr("items.in_table", {one["table"].get<std::string>()}));
    for (const auto& one : shown_["mined_from"])
        wrapped(tr("items.mined_from", {plain_words(one.get<std::string>())}));
    if (ImGui::Button(tr("items.open_goods").c_str())) {
        owner_.open_system({});
        owner_.systems()->show(system_view::tab::goods);
    }
}

void item_view::form_panel() {
    ImGui::Begin(panel("item_inspector").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    if (owner_.resources().inspecting()) {
        owner_.resources().inspector();
        ImGui::End();
        return;
    }
    if (!shown_.is_object()) {
        ImGui::End();
        return;
    }
    const auto id = item();
    // (What is chosen is set once the form is drawn: the pack is read again then.)
    std::optional<std::pair<std::string, json>> now;
    ImGui::PushID((std::to_string(opened_) + "/" + id).c_str());
    ImGui::PushFont(owner_.font.bold, 17);
    ImGui::TextUnformatted(shown_name().c_str());
    ImGui::PopFont();
    dim(tr("systems.id", {id}));
    json name = shown_["name"];
    if (typed_line(tr("systems.name"), name))
        now = {"name", name};
    places_["name"] = middle_of_last();
    if (!trade_.why_not.empty()) {
        coloured(colour::amber, tr("items.trade_page_kept", {trade_.why_not}));
    } else if (trade_.there) {
        heading(tr("items.trade_page"));
        if (trade_.has_lines) {
            dim(tr("items.words"));
            json words = shown_["trade_page"].value("words", std::string());
            ImGui::PushID("words");
            if (typed_line("", words))
                now = {"words", words};
            ImGui::PopID();
            places_["words"] = middle_of_last();
        }
        // (Empty: the plain picture.)
        const auto& by = shown_["trade_page"]["picture_of"];
        const auto of = by.is_null() ? std::string() : by.get<std::string>();
        const bool may_be_plain =
            trade_.plain && of != id && game_->data().items->at(static_cast<int>(at_)).added_later;
        dim(tr("items.picture"));
        auto picture = of;
        if (item_choice(
                "##picture", picture, tr("parts.new_picture_plain"), may_be_plain,
                [&](const json& one) { return one["item"] != id || of == id; }, true) &&
            picture != id)
            now = {"picture", picture.empty() ? json() : json(picture)};
        places_["picture"] = middle_of_last();
        dim(of == id     ? tr("items.own_picture")
            : of.empty() ? tr("items.plain_picture")
                         : tr("items.lent_picture", {name_of(of)}));
    }
    if (shown_.contains("outline")) {
        const auto chosen =
            outline_choice(owner_, on_.pack, *game_, pictures_, outlines_,
                           shown_["outline"].get<std::string>(), "outline ", places_);
        dim(tr("items.outline_words"));
        if (chosen && shown_["outline"] != *chosen)
            now = {"outline", *chosen};
    }
    std::vector<std::pair<json, std::string>> families;
    for (const auto& one : game_->data().items->families())
        families.emplace_back(one, with_a_capital(plain_words(one)));
    json family = shown_["family"];
    if (choice(tr("items.family"), family, families))
        now = {"family", family};
    dim(tr("items.family_words"));
    if (shown_["kind"] != "tank") {
        heading(tr("items.in_the_game"));
        json count = shown_["in_new_game"];
        if (count_field(tr("items.in_new_game"), count, 100000))
            now = {"in_new_game", count};
        places_["in_new_game"] = middle_of_last();
        dim(tr("parts.new_games_only"));
        bool money = shown_["currency"].get<bool>();
        if (ImGui::Checkbox(tr("items.currency").c_str(), &money))
            now = {"currency", money};
        places_["currency"] = middle_of_last();
    }
    bool to_parts = false;
    if (shown_.contains("part")) {
        heading(tr("items.a_part"));
        wrapped(tr("items.a_part_words"));
        to_parts = ImGui::Button(tr("items.open_part").c_str(), ImVec2(-1, 0));
    }
    heading(tr("parts.remove"));
    const bool look = ImGui::Button(tr("systems.look_for_mentions").c_str(), ImVec2(-1, 0));
    dim(tr("parts.remove_words"));
    ImGui::PopID();
    ImGui::End();
    if (now)
        set(now->first, now->second);
    else if (to_parts)
        owner_.open_parts(id);
    else if (look)
        ask_removal();
}

/// What the last change did, in the command's own sentences.
void item_view::changes_panel() {
    ImGui::Begin(panel("item_changes").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    if (told_.is_object())
        tell_changes(told_);
    else
        dim(tr("systems.no_change_yet"));
    ImGui::End();
}

/// Where the pack mentions the item, and what removes it.
void item_view::mentions_panel() {
    ImGui::Begin(panel("item_mentions").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    if (!shown() || !mentions_.is_object())
        dim(tr("items.mentions_not_asked"));
    else if (const auto checked = mentions_shown(mentions_, shown_name(), mentions_checked_))
        remove(*checked);
    ImGui::End();
}

} // namespace starspeed::studio
