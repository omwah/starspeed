// The Systems workspace's goods: what each people charges and pays for each item, beside what is
// charged and paid at the system shown. A price chosen in the table is changed above it.

#include "studio/window/app.h"
#include "studio/window/fields.h"
#include "studio/window/strings.h"
#include "studio/window/system_view.h"

#include <algorithm>
#include <imgui.h>
#include <utility>

namespace starspeed::studio {

using json = nlohmann::ordered_json;

namespace {

constexpr const char* prices_file = "prices.json";

void dim(const std::string& words) {
    ImGui::PushStyleColor(ImGuiCol_Text, colour::dim);
    ImGui::TextWrapped("%s", words.c_str());
    ImGui::PopStyleColor();
}

int price_in(const games::trade::price_row& row, bool sells, int item) {
    const auto& side = sells ? row.sells : row.buys;
    const auto at = static_cast<std::size_t>(item);
    return at < side.size() ? side[at] : 0;
}

/// A whole number with buttons for one more and one less; true once it is left changed.
bool stepped(const char* words, json& value, int least, int most) {
    return held_value(words, value, [&](json& v) {
        int number = v.get<int>();
        if (!ImGui::InputInt("##v", &number))
            return false;
        v = std::clamp(number, least, most);
        return true;
    });
}

} // namespace

std::vector<int> system_view::traders() const {
    std::vector<int> out;
    for (const auto& one : game_->data().species_list)
        if (one.number > 1)
            out.push_back(one.number);
    return out;
}

std::optional<ImVec2> system_view::price_place(const std::string& people, const std::string& item,
                                               bool sells) const {
    if (!game_)
        return std::nullopt;
    const auto found = price_places_.find({people, game_->data().items->find(item), sells});
    return found == price_places_.end() ? std::nullopt : std::optional(found->second);
}

/// The price in a cell of the table; 0 is not traded.
int system_view::price_of(const cell& what) const {
    const auto& data = game_->data();
    const auto* const system = shown();
    const auto people =
        what.people.empty() && system ? game_->species_name(system->species) : what.people;
    const auto row = data.prices.find(people);
    if (row == data.prices.end())
        return 0;
    if (what.people.empty() && system)
        if (const auto own = data.system_prices.find(games::trade::system_key(system->key()));
            own != data.system_prices.end())
            return price_in(games::trade::at_system(row->second, own->second), what.sells,
                            what.item);
    return price_in(row->second, what.sells, what.item);
}

/// Whether the system shown has something of its own for the price.
bool system_view::own_price(const cell& what) const {
    const auto* const system = shown();
    if (!what.people.empty() || !system)
        return false;
    const auto& all = game_->data().system_prices;
    const auto own = all.find(games::trade::system_key(system->key()));
    if (own == all.end())
        return false;
    const auto& side = what.sells ? own->second.sells : own->second.buys;
    return side.change.contains(what.item) || side.price.contains(what.item);
}

void system_view::set_price(const cell& what, std::optional<int> price) {
    change("price.set", {{"people", what.people},
                         {"item", game_->data().items->at(what.item).id},
                         {what.sells ? "sells" : "buys", price ? json(*price) : json()}});
}

void system_view::adjust(const cell& what, const json& by, bool outright) {
    json args = naming(*place());
    args["item"] = game_->data().items->at(what.item).id;
    args[what.sells ? "sells" : "buys"] = by;
    if (outright)
        args["outright"] = true;
    change("price.adjust", args);
}

void system_view::goods_panel() {
    const bool open =
        ImGui::Begin(panel("goods").c_str(), nullptr, ImGuiWindowFlags_HorizontalScrollbar);
    price_places_.clear();
    if (!open || !game_) {
        ImGui::End();
        return;
    }
    if (from_program(*game_, prices_file)) {
        dim(copy_it_first(*game_, prices_file));
    } else if (const auto text = on_.pack.read(prices_file); !text || !*text) {
        dim(tr("goods.no_file"));
        ImGui::End();
        return;
    }
    goods_keys();
    ImGui::BeginDisabled(from_program(*game_, prices_file));
    price_editor();
    ImGui::EndDisabled();
    if (game_)
        goods_table();
    ImGui::End();
}

/// The arrow keys go from price to price, plus and minus change one, Enter types it and Delete
/// ends the trade (at a system: what is its own).
void system_view::goods_keys() {
    const auto& io = ImGui::GetIO();
    if (!ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) || io.WantTextInput || io.KeyCtrl ||
        io.KeyAlt)
        return;
    std::vector<std::string> columns;
    if (shown())
        columns.emplace_back();
    for (const int one : traders())
        columns.push_back(game_->species_name(one));
    if (columns.empty())
        return;
    const auto found = std::ranges::find(columns, cell_.people);
    int column = found == columns.end()
                     ? 0
                     : static_cast<int>(found - columns.begin()) * 2 + (cell_.sells ? 0 : 1);
    const int items = static_cast<int>(game_->data().items->size());
    const cell was = cell_;
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow))
        --column;
    if (ImGui::IsKeyPressed(ImGuiKey_RightArrow))
        ++column;
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow))
        --cell_.item;
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow))
        ++cell_.item;
    column = std::clamp(column, 0, static_cast<int>(columns.size()) * 2 - 1);
    cell_.item = std::clamp(cell_.item, 0, items - 1);
    cell_.people = columns[static_cast<std::size_t>(column / 2)];
    cell_.sells = column % 2 == 0;
    show_cell_ = show_cell_ || !(cell_ == was);
    if (from_program(*game_, prices_file))
        return;
    if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
        ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false))
        type_price_ = true;
    const int by = (ImGui::IsKeyPressed(ImGuiKey_KeypadAdd, false) ||
                            ImGui::IsKeyPressed(ImGuiKey_Equal, false)
                        ? 1
                        : 0) -
                   (ImGui::IsKeyPressed(ImGuiKey_KeypadSubtract, false) ||
                            ImGui::IsKeyPressed(ImGuiKey_Minus, false)
                        ? 1
                        : 0);
    const bool none = ImGui::IsKeyPressed(ImGuiKey_Delete, false);
    const int price = price_of(cell_);
    if (!cell_.people.empty()) {
        if (none && price != 0)
            set_price(cell_, std::nullopt);
        else if (by != 0 && price + by >= 1 && price + by <= games::trade::largest_price)
            set_price(cell_, price + by);
        return;
    }
    if (none && own_price(cell_)) {
        adjust(cell_, nullptr, false);
    } else if (by != 0 && price != 0) {
        const auto usual =
            price_of({game_->species_name(shown()->species), cell_.item, cell_.sells});
        const auto& all = game_->data().system_prices;
        const auto own = all.find(games::trade::system_key(shown()->key()));
        const bool outright =
            usual == 0 ||
            (own != all.end() &&
             (cell_.sells ? own->second.sells : own->second.buys).price.contains(cell_.item));
        if (price + by >= 1 && price + by <= games::trade::largest_price)
            // (By how much it then differs, so that it follows the people's price; one that is
            // the system's own stays so, and one the people do not trade becomes so.)
            adjust(cell_, outright ? price + by : price + by - usual, outright);
    }
}

/// The price chosen, in words, with what changes it.
void system_view::price_editor() {
    const auto& data = game_->data();
    const auto* const system = shown();
    if (cell_.people.empty() && !system)
        return;
    const auto& item = data.items->at(cell_.item);
    const std::string item_name = item.name.empty() ? item.id : item.name;
    const bool here = cell_.people.empty();
    int number = here ? system->species : 0;
    if (!here)
        for (const int one : traders())
            if (game_->species_name(one) == cell_.people)
                number = one;
    const auto people = holder_words(number);
    const auto trades = data.prices.contains(game_->species_name(number));
    const bool typing = std::exchange(type_price_, false);
    const int price = price_of(cell_);
    ImGui::PushID((cell_.people + "/" + std::to_string(cell_.item) + (cell_.sells ? "s" : "b") +
                   (here ? system->key() : std::string()))
                      .c_str());
    // (As tall whatever is chosen, so that the table under it stays in its place.)
    const float tall =
        4 * ImGui::GetFrameHeightWithSpacing() + 2 * ImGui::GetTextLineHeightWithSpacing() + px(6);
    ImGui::BeginChild("##editor", ImVec2(0, tall), ImGuiChildFlags_None,
                      ImGuiWindowFlags_HorizontalScrollbar);
    ImGui::PushFont(owner_.font.bold, 0);
    ImGui::TextUnformatted(tr(here ? (cell_.sells ? "goods.sold_here" : "goods.bought_here")
                                   : (cell_.sells ? "goods.sold_by" : "goods.bought_by"),
                              {item_name, here ? system->name : people})
                               .c_str());
    ImGui::PopFont();
    if (!here) {
        std::string at;
        for (const auto& one : places_)
            if (one.in(*game_).species == number && !one.in(*game_).retired)
                at += (at.empty() ? "" : ", ") + one.in(*game_).name;
        dim(at.empty() ? tr("goods.holds_nowhere", {people}) : tr("goods.holds_at", {people, at}));
        bool traded = price != 0;
        if (ImGui::Checkbox(tr("goods.traded").c_str(), &traded)) {
            const int other = price_of({cell_.people, cell_.item, !cell_.sells});
            set_price(cell_, traded ? std::optional(std::max(other, 1)) : std::nullopt);
        } else {
            ImGui::BeginDisabled(price == 0);
            json value = price;
            if (typing)
                ImGui::SetKeyboardFocusHere();
            if (stepped(tr("goods.price").c_str(), value, 1, games::trade::largest_price))
                set_price(cell_, value.get<int>());
            ImGui::EndDisabled();
        }
    } else if (!trades) {
        dim(tr(system->species == 0 ? "goods.nobody_here" : "goods.no_prices_here",
               {system->name, people}));
    } else {
        const auto own = data.system_prices.find(games::trade::system_key(system->key()));
        const auto* const side = own == data.system_prices.end() ? nullptr
                                 : cell_.sells                   ? &own->second.sells
                                                                 : &own->second.buys;
        const int usual = price_of({game_->species_name(number), cell_.item, cell_.sells});
        const bool outright = side && side->price.contains(cell_.item);
        const bool changed = !outright && side && side->change.contains(cell_.item);
        const cell what = cell_;
        dim(usual == 0 ? tr("goods.usual_none", {people})
                       : tr(cell_.sells ? "goods.usual" : "goods.usual_buys",
                            {people, std::to_string(usual)}));
        if (ImGui::RadioButton(tr("goods.as_elsewhere").c_str(), !outright && !changed) &&
            (outright || changed)) {
            adjust(what, nullptr, false);
        } else {
            bool done = false;
            ImGui::BeginDisabled(usual == 0 && !changed);
            if (ImGui::RadioButton(tr("goods.changed_by").c_str(), changed) && !changed) {
                // (By what the price of its own differed, else by one.)
                const int by = outright && price != 0 && price != usual ? price - usual : 1;
                adjust(what, by, false);
                done = true;
            }
            ImGui::EndDisabled();
            if (!done && ImGui::RadioButton(tr("goods.of_its_own").c_str(), outright) &&
                !outright) {
                adjust(what, std::max(price, 1), true);
                done = true;
            }
            if (!done && (outright || changed)) {
                json value = (outright ? side->price : side->change).at(cell_.item);
                if (typing)
                    ImGui::SetKeyboardFocusHere();
                if (stepped(tr(outright ? "goods.price_or_none" : "goods.difference").c_str(),
                            value, outright ? 0 : -games::trade::largest_price,
                            games::trade::largest_price))
                    adjust(what, value, outright);
            }
        }
    }
    ImGui::EndChild();
    ImGui::PopID();
}

void system_view::goods_table() {
    const auto* const system = shown();
    const auto peoples = traders();
    const auto& items = *game_->data().items;
    const int columns = 1 + (system ? 2 : 0) + static_cast<int>(peoples.size()) * 2;
    usage_hint(tr("goods.hint").c_str());
    // (A table that scrolls by itself, under its headings.)
    if (!ImGui::BeginTable("##goods", columns,
                           ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY |
                               ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
                               ImGuiTableFlags_SizingFixedFit,
                           ImVec2(0, std::max(ImGui::GetContentRegionAvail().y, px(140)))))
        return;
    ImGui::TableSetupScrollFreeze(1, 1);
    ImGui::TableSetupColumn("##item", ImGuiTableColumnFlags_WidthFixed, px(130));
    std::vector<std::pair<std::string, std::string>> heads;
    if (system)
        heads.emplace_back(std::string(), tr("goods.at", {system->name}));
    for (const int one : peoples)
        heads.emplace_back(game_->species_name(one), holder_words(one));
    for (const auto& [key, name] : heads)
        for (const bool sells : {true, false})
            ImGui::TableSetupColumn((name + (sells ? "s" : "b")).c_str(),
                                    ImGuiTableColumnFlags_WidthFixed,
                                    std::max(px(66), ImGui::CalcTextSize(name.c_str()).x + px(6)));
    ImGui::PushStyleColor(ImGuiCol_TableHeaderBg, colour::raised);
    ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(tr("goods.item").c_str());
    for (const auto& [key, name] : heads)
        for (const bool sells : {true, false}) {
            ImGui::TableNextColumn();
            ImGui::PushStyleColor(ImGuiCol_Text, key.empty() ? colour::cream : colour::text);
            ImGui::TextUnformatted(name.c_str());
            ImGui::PopStyleColor();
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(colour::dim), "%s",
                               tr(sells ? "goods.charges" : "goods.pays").c_str());
        }
    for (int i = 0; i < static_cast<int>(items.size()); ++i) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        const auto& item = items.at(i);
        ImGui::TextUnformatted((item.name.empty() ? item.id : item.name).c_str());
        for (const auto& [key, name] : heads)
            for (const bool sells : {true, false}) {
                ImGui::TableNextColumn();
                const cell one{key, i, sells};
                const int price = price_of(one);
                const bool own = own_price(one);
                std::string words = price == 0 ? "-" : std::to_string(price);
                // (Not by colour alone.)
                if (own)
                    words += " *";
                ImGui::PushStyleColor(ImGuiCol_Text, own          ? colour::amber
                                                     : price == 0 ? colour::faint
                                                                  : colour::text);
                const ImVec2 at = ImGui::GetCursorScreenPos();
                if (ImGui::Selectable(
                        (words + "##" + key + std::to_string(i) + (sells ? "s" : "b")).c_str(),
                        one == cell_, ImGuiSelectableFlags_AllowDoubleClick)) {
                    cell_ = one;
                    if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                        type_price_ = true;
                }
                ImGui::PopStyleColor();
                if (one == cell_) {
                    ImGui::GetWindowDrawList()->AddRect(
                        ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), colour::teal, px(3));
                    if (std::exchange(show_cell_, false)) {
                        ImGui::SetScrollHereY();
                        ImGui::SetScrollHereX();
                    }
                }
                if (ImGui::IsItemVisible())
                    price_places_[{key, i, sells}] =
                        ImVec2(at.x + px(10), at.y + ImGui::GetTextLineHeight() / 2);
            }
    }
    ImGui::PopStyleColor();
    ImGui::EndTable();
}

} // namespace starspeed::studio
